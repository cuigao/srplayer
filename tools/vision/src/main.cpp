// srvision_player: C++ visual auto-player / timing probe for Symphonic Rain.
//
// The detector, tracker, trigger policy and driver-level key injection are a
// cleaned-up port of the experimental srpn-cpp player. All heavy dependencies
// (LibTorch/CUDA, the TorchScript model, interception.dll) are external and fed
// by CLI/environment arguments; nothing here is linked into srplayer.

#include "capture_dxgi.h"
#include "detector.h"
#include "injector.h"
#include "profile.h"
#include "score.h"
#include "tracker.h"
#include "window_target.h"

#include "core/json.h"

#include <windows.h>
#include <bcrypt.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace {

using srvision::Detection;
using srvision::Detector;
using srvision::DxgiCapture;
using srvision::FrameView;
using srvision::Injector;
using srvision::NoteTracker;
using srvision::NoteTrack;
using srvision::Profile;
using srvision::RectI;
using srvision::TargetWindow;
using srvision::TriggerResult;

std::atomic<bool> gStopRequested{false};
LARGE_INTEGER gQpcFreq{};

BOOL WINAPI consoleCtrlHandler(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT ||
        type == CTRL_SHUTDOWN_EVENT) {
        gStopRequested.store(true);
        return TRUE;
    }
    return FALSE;
}

long long qpcNow() {
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return counter.QuadPart;
}

double qpcToMs(long long delta) {
    return static_cast<double>(delta) * 1000.0 / static_cast<double>(gQpcFreq.QuadPart);
}

long long msToQpc(double ms) {
    return static_cast<long long>(std::llround(ms * 0.001 * static_cast<double>(gQpcFreq.QuadPart)));
}

std::string jsonString(const std::string& text) {
    return sr::json::Value::makeString(text).dump(0);
}

std::string keyString(int ikey) {
    std::string value;
    value.push_back(Injector::keyChar(ikey));
    return value;
}

void appendNumber(std::string& out, double value, int precision = 4) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", precision, value);
    out += buf;
}

void appendInt(std::string& out, long long value) {
    out += std::to_string(value);
}

std::string sha256File(const std::string& path, std::uint64_t& sizeOut) {
    sizeOut = 0;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::string hex;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) {
        return hex;
    }
    DWORD hashLen = 0;
    DWORD cbData = 0;
    if (BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLen), sizeof(hashLen),
                          &cbData, 0) < 0) {
        BCryptCloseAlgorithmProvider(alg, 0);
        return hex;
    }
    std::vector<UCHAR> digest(hashLen);
    std::ifstream in(path, std::ios::binary);
    if (!in || BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) < 0) {
        BCryptCloseAlgorithmProvider(alg, 0);
        return hex;
    }
    std::vector<UCHAR> buffer(64 * 1024);
    while (in) {
        in.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize n = in.gcount();
        if (n > 0) {
            BCryptHashData(hash, buffer.data(), static_cast<ULONG>(n), 0);
            sizeOut += static_cast<std::uint64_t>(n);
        }
    }
    if (BCryptFinishHash(hash, digest.data(), hashLen, 0) >= 0) {
        static constexpr char kHex[] = "0123456789abcdef";
        hex.resize(hashLen * 2);
        for (DWORD i = 0; i < hashLen; ++i) {
            hex[i * 2] = kHex[digest[i] >> 4];
            hex[i * 2 + 1] = kHex[digest[i] & 0x0f];
        }
    }
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    return hex;
}

struct Options {
    std::string model;
    std::string profilePath;
    std::string logPath;
    std::string device = "cuda";
    std::string interceptionDll;
    std::string title;
    std::string detectRawPath;
    std::string clientRoi;
    DWORD pid = 0;
    std::uint64_t hwnd = 0;
    bool hwndGiven = false;
    int inputDevice = 0;
    bool dryRun = false;
    bool focus = false;
    bool allowAnyClientSize = false;
    bool noScore = false;
    int warmupOverride = -1;
    int maxFrames = 0;
    double maxSeconds = 0.0;
    int rawW = 128;
    int rawH = 224;
};

void printHelp() {
    std::cout
        << "srvision_player - C++ visual auto-player / timing probe (test tool)\n"
        << "Usage:\n"
        << "  srvision_player --model <exported.pt> (--pid <pid> | --title <substr> | --hwnd <hwnd>)\n"
        << "      [--profile <profile.json>] [--log <events.jsonl>] [--device cuda|cpu]\n"
        << "      [--interception-dll <interception.dll>] [--input-device N] [--dry-run]\n"
        << "      [--max-seconds S] [--max-frames N] [--warmup N] [--focus]\n"
        << "      [--client-roi x,y,w,h] [--no-score] [--allow-any-client-size]\n"
        << "  srvision_player --model <exported.pt> --detect-raw <bgra.raw> [--raw-size WxH]\n"
        << "      [--profile <profile.json>] [--device cuda|cpu]\n"
        << "Environment fallbacks: SR_SRPLAYNET_MODEL, INTERCEPTION_DLL.\n";
}

std::string requireValue(int argc, char** argv, int& i, const std::string& arg) {
    if (i + 1 >= argc) {
        throw std::runtime_error("missing value for " + arg);
    }
    return argv[++i];
}

Options parseOptions(int argc, char** argv) {
    Options options;
    const char* envModel = std::getenv("SR_SRPLAYNET_MODEL");
    if (envModel != nullptr) {
        options.model = envModel;
    }
    const char* envInterception = std::getenv("INTERCEPTION_DLL");
    if (envInterception != nullptr) {
        options.interceptionDll = envInterception;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printHelp();
            std::exit(0);
        } else if (arg == "--model") {
            options.model = requireValue(argc, argv, i, arg);
        } else if (arg == "--profile") {
            options.profilePath = requireValue(argc, argv, i, arg);
        } else if (arg == "--log") {
            options.logPath = requireValue(argc, argv, i, arg);
        } else if (arg == "--device") {
            options.device = requireValue(argc, argv, i, arg);
        } else if (arg == "--interception-dll") {
            options.interceptionDll = requireValue(argc, argv, i, arg);
        } else if (arg == "--title") {
            options.title = requireValue(argc, argv, i, arg);
        } else if (arg == "--pid") {
            options.pid = static_cast<DWORD>(std::stoul(requireValue(argc, argv, i, arg)));
        } else if (arg == "--hwnd") {
            options.hwnd = std::stoull(requireValue(argc, argv, i, arg), nullptr, 0);
            options.hwndGiven = true;
        } else if (arg == "--input-device") {
            options.inputDevice = std::stoi(requireValue(argc, argv, i, arg));
        } else if (arg == "--dry-run") {
            options.dryRun = true;
        } else if (arg == "--focus") {
            options.focus = true;
        } else if (arg == "--allow-any-client-size") {
            options.allowAnyClientSize = true;
        } else if (arg == "--no-score") {
            options.noScore = true;
        } else if (arg == "--warmup") {
            options.warmupOverride = std::stoi(requireValue(argc, argv, i, arg));
        } else if (arg == "--max-frames") {
            options.maxFrames = std::stoi(requireValue(argc, argv, i, arg));
        } else if (arg == "--max-seconds") {
            options.maxSeconds = std::stod(requireValue(argc, argv, i, arg));
        } else if (arg == "--client-roi") {
            options.clientRoi = requireValue(argc, argv, i, arg);
        } else if (arg == "--detect-raw") {
            options.detectRawPath = requireValue(argc, argv, i, arg);
        } else if (arg == "--raw-size") {
            const std::string value = requireValue(argc, argv, i, arg);
            const auto pos = value.find('x');
            if (pos == std::string::npos) {
                throw std::runtime_error("--raw-size expects WxH");
            }
            options.rawW = std::stoi(value.substr(0, pos));
            options.rawH = std::stoi(value.substr(pos + 1));
        } else {
            throw std::runtime_error("unknown argument: " + arg);
        }
    }
    if (options.model.empty()) {
        throw std::runtime_error("--model is required (or set SR_SRPLAYNET_MODEL)");
    }
    return options;
}

void applyClientRoi(Profile& profile, const std::string& text) {
    if (text.empty()) {
        return;
    }
    int values[4] = {0, 0, 0, 0};
    std::stringstream ss(text);
    for (int i = 0; i < 4; ++i) {
        std::string part;
        if (!std::getline(ss, part, ',')) {
            throw std::runtime_error("--client-roi expects x,y,w,h");
        }
        values[i] = std::stoi(part);
    }
    profile.capture.roiX = values[0];
    profile.capture.roiY = values[1];
    profile.capture.roiW = values[2];
    profile.capture.roiH = values[3];
    if (profile.capture.roiW <= 0 || profile.capture.roiH <= 0) {
        throw std::runtime_error("--client-roi width/height must be positive");
    }
}

class EventLog {
public:
    bool open(const std::string& path, std::string& error) {
        if (path.empty()) {
            return true;
        }
        out_.open(path, std::ios::binary | std::ios::trunc);
        if (!out_) {
            error = "cannot open log file: " + path;
            return false;
        }
        out_.imbue(std::locale::classic());
        return true;
    }

    void line(const std::string& text) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (out_) {
            out_ << text << '\n';
        }
    }

    void flush() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (out_) {
            out_.flush();
        }
    }

private:
    std::mutex mutex_;
    std::ofstream out_;
};

struct PlayerStats {
    int frames = 0;
    int triggers = 0;
    int lateCommits = 0;
    std::atomic<int> keyDowns{0};
    std::atomic<int> keyUps{0};
    int scoreEvents = 0;
    int errors = 0;
    long long firstQpc = 0;
    long long lastQpc = 0;
    double loadMs = 0.0;
    double warmupMs = 0.0;
    std::vector<double> inferMs;
    std::vector<double> frameMs;
};

double percentile(std::vector<double> values, double p) {
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const double pos = p * static_cast<double>(values.size() - 1);
    const std::size_t idx = static_cast<std::size_t>(std::max(0.0, std::floor(pos + 0.5)));
    return values[std::min(idx, values.size() - 1)];
}

double meanOf(const std::vector<double>& values) {
    if (values.empty()) {
        return 0.0;
    }
    double sum = 0.0;
    for (double v : values) {
        sum += v;
    }
    return sum / static_cast<double>(values.size());
}

sr::json::Value latencySummary(const std::vector<double>& values) {
    using sr::json::Value;
    Value obj = Value::makeObject();
    obj["n"] = Value::makeNumber(static_cast<double>(values.size()));
    obj["avg_ms"] = Value::makeNumber(meanOf(values));
    obj["min_ms"] = Value::makeNumber(values.empty() ? 0.0 : *std::min_element(values.begin(), values.end()));
    obj["p50_ms"] = Value::makeNumber(percentile(values, 0.50));
    obj["p95_ms"] = Value::makeNumber(percentile(values, 0.95));
    obj["max_ms"] = Value::makeNumber(values.empty() ? 0.0 : *std::max_element(values.begin(), values.end()));
    return obj;
}

class Player {
public:
    Player(const Options& options, const Profile& profile, const TargetWindow& window, Detector& detector,
           Injector& injector, EventLog& log, long long qpcStart)
        : options_(options),
          profile_(profile),
          window_(window),
          detector_(detector),
          injector_(injector),
          log_(log),
          qpcStart_(qpcStart),
          tracker_(profile.tracker, profile.lifecycle) {}

    ~Player() {
        stopScheduler();
        injector_.releaseAll();
    }

    bool init(std::string& error) {
        if (profile_.capture.roiW != 128 || profile_.capture.roiH != 224) {
            error = "model ROI must be 128x224 (got " + std::to_string(profile_.capture.roiW) + "x" +
                std::to_string(profile_.capture.roiH) + "); preprocessing is fixed to the srplaynet input";
            return false;
        }
        if (!options_.allowAnyClientSize && (window_.client.w != 1280 || window_.client.h != 720)) {
            error = "target client area is " + std::to_string(window_.client.w) + "x" +
                std::to_string(window_.client.h) + "; expected 1280x720 (1:1)";
            return false;
        }
        modelAbs_.x = window_.client.x + profile_.capture.roiX;
        modelAbs_.y = window_.client.y + profile_.capture.roiY;
        modelAbs_.w = profile_.capture.roiW;
        modelAbs_.h = profile_.capture.roiH;
        if (!window_.client.contains(modelAbs_.x, modelAbs_.y) ||
            !window_.client.contains(modelAbs_.x + modelAbs_.w - 1, modelAbs_.y + modelAbs_.h - 1)) {
            error = "model ROI (client " + std::to_string(profile_.capture.roiX) + "," +
                std::to_string(profile_.capture.roiY) + " " + std::to_string(profile_.capture.roiW) + "x" +
                std::to_string(profile_.capture.roiH) + ") does not fit inside the client area";
            return false;
        }
        scoreEnabled_ = profile_.score.enabled && !options_.noScore;
        if (scoreEnabled_) {
            scoreAbsX_ = window_.client.x + profile_.score.digit0X;
            scoreAbsY_ = window_.client.y + profile_.score.digit0Y;
            const int left = profile_.score.digit0X - (profile_.score.digits - 1) * profile_.score.dx - 5;
            if (left < 0 || profile_.score.digit0Y - 2 < 0 ||
                profile_.score.digit0Y + 22 >= window_.client.h) {
                error = "score digit geometry does not fit inside the client area";
                return false;
            }
        }
        laneHold_.fill(0);
        if (profile_.trigger.scheduledTrigger) {
            schedStop_.store(false);
            schedulerStarted_ = true;
            schedThread_ = std::thread(&Player::schedulerLoop, this);
        }
        error.clear();
        return true;
    }

    const RectI& modelAbsRoi() const { return modelAbs_; }
    bool done() const { return done_; }
    PlayerStats& stats() { return stats_; }
    const PlayerStats& stats() const { return stats_; }
    bool scoreEnabled() const { return scoreEnabled_; }
    long long scoreFinal() const { return lastScore_; }
    const std::string& stopReason() const { return stopReason_; }

    void onFrame(const FrameView& frame) {
        if (schedError_.load()) {
            std::string message;
            {
                std::lock_guard<std::mutex> lock(schedErrorMutex_);
                message = schedErrorText_;
            }
            throw std::runtime_error(message.empty() ? "scheduler failed" : message);
        }
        if (!injector_.dryRun() && GetForegroundWindow() != window_.hwnd) {
            // Never inject into another application. Near the natural end of a
            // song the target can lose foreground while closing; stop cleanly
            // instead of turning this into a capture error.
            stopReason_ = "foreground_lost";
            done_ = true;
            return;
        }
        const long long acquireQpc = frame.qpc;
        long long qpc = acquireQpc;
        if (profile_.trigger.usePresentQpc && frame.presentQpc > 0 &&
            frame.presentQpc <= acquireQpc &&
            acquireQpc - frame.presentQpc < msToQpc(100.0)) {
            qpc = frame.presentQpc;
        }
        const double tMs = qpcToMs(qpc - qpcStart_);
        const int frameId = stats_.frames;
        const double frameDeltaMs = stats_.frames > 0 ? qpcToMs(qpc - prevQpc_) : 0.0;
        if (!loggedCapture_) {
            loggedCapture_ = true;
            std::string line = "{\"type\":\"capture\",\"qpc\":";
            appendInt(line, qpc);
            line += ",\"width\":";
            appendInt(line, frame.width);
            line += ",\"height\":";
            appendInt(line, frame.height);
            line += ",\"origin_x\":";
            appendInt(line, frame.originX);
            line += ",\"origin_y\":";
            appendInt(line, frame.originY);
            line += "}";
            log_.line(line);
        }

        // Advance hold timers at the start of each new presented frame. This is
        // frame-based like the legacy player, but releases even if the note was
        // temporarily missed by the detector. Scheduled trigger mode uses the
        // high-priority worker thread's wall-clock hold instead.
        if (!profile_.trigger.scheduledTrigger) {
            for (int lane = 0; lane < Injector::kKeyCount; ++lane) {
                if (laneHold_[static_cast<std::size_t>(lane)] > 0) {
                    --laneHold_[static_cast<std::size_t>(lane)];
                    if (laneHold_[static_cast<std::size_t>(lane)] == 0) {
                        std::string error;
                        if (!injector_.release(lane, error)) {
                            throw std::runtime_error("key release failed: " + error);
                        }
                        ++stats_.keyUps;
                        logKey("up", lane, frameId, qpc, tMs, -1, "hold");
                    }
                }
            }
        }

        const int localX = modelAbs_.x - frame.originX;
        const int localY = modelAbs_.y - frame.originY;
        if (localX < 0 || localY < 0 || localX + modelAbs_.w > frame.width || localY + modelAbs_.h > frame.height) {
            throw std::runtime_error("model ROI lies outside the captured output");
        }
        const std::uint8_t* crop = frame.bgra + static_cast<std::size_t>(localY) * frame.pitch + localX * 4;
        const long long inferBegin = qpcNow();
        const std::vector<Detection> detections =
            detector_.detect(crop, frame.pitch, modelAbs_.w, modelAbs_.h);
        const long long inferEnd = qpcNow();
        const double inferMs = qpcToMs(inferEnd - inferBegin);
        stats_.inferMs.push_back(inferMs);

        tracker_.beginFrame();
        for (const auto& det : detections) {
            if (!Injector::isKeyValid(det.cls)) {
                continue;
            }
            NoteTrack* track = tracker_.feed(tMs / 1000.0, static_cast<double>(det.x), det.cls);
            if (track->played) {
                continue;
            }
            if (profile_.trigger.scheduledTrigger) {
                const auto schedule = srvision::evaluateScheduledTrigger(*track, profile_.trigger);
                if (!schedule.arm) {
                    continue;
                }
                const long long nowQpc = qpcNow();
                const long long plannedDueQpc = qpc + msToQpc(schedule.dueRelMs);
                const bool lateCommit = plannedDueQpc < nowQpc;
                const long long dueQpc = lateCommit ? nowQpc : plannedDueQpc;
                const double lateCommitMs = lateCommit ? qpcToMs(nowQpc - plannedDueQpc) : 0.0;
                if (lateCommit) {
                    ++stats_.lateCommits;
                }
                track->played = true;
                ++stats_.triggers;
                TriggerResult trigger;
                trigger.fire = true;
                trigger.x = track->x;
                trigger.xPre = track->xPre;
                trigger.leadPx = -track->v * profile_.trigger.leadMs / 1000.0;
                logTrigger(*track, trigger, frameId, qpc, tMs, true, dueQpc,
                            qpcToMs(dueQpc - nowQpc), plannedDueQpc, lateCommitMs,
                            schedule.timeToLineMs);
                {
                    ScheduledEvent event;
                    event.dueQpc = dueQpc;
                    event.frameId = frameId;
                    event.lane = det.cls;
                    event.trackId = track->id;
                    event.release = false;
                    std::lock_guard<std::mutex> lock(schedMutex_);
                    schedQueue_.push(event);
                }
                schedCv_.notify_one();
                continue;
            }
            const TriggerResult trigger = srvision::evaluateTrigger(*track, profile_.trigger);
            if (!trigger.fire) {
                continue;
            }
            track->played = true;
            ++stats_.triggers;
            const bool wasDown = laneHold_[static_cast<std::size_t>(det.cls)] > 0;
            if (!wasDown) {
                if (!injector_.dryRun() && GetForegroundWindow() != window_.hwnd) {
                    throw std::runtime_error("target window lost foreground; refusing to inject keys");
                }
                std::string error;
                if (!injector_.press(det.cls, error)) {
                    throw std::runtime_error("key press failed: " + error);
                }
                ++stats_.keyDowns;
                logKey("down", det.cls, frameId, qpc, tMs, track->id, "trigger");
            }
            laneHold_[static_cast<std::size_t>(det.cls)] = profile_.trigger.holdFrames;
            logTrigger(*track, trigger, frameId, qpc, tMs, !wasDown);
        }
        tracker_.endFrame();

        long long score = 0;
        bool scoreValid = false;
        if (scoreEnabled_) {
            const int scoreLocalX = scoreAbsX_ - frame.originX;
            const int scoreLocalY = scoreAbsY_ - frame.originY;
            score = srvision::parseScoreBgra(frame.bgra, frame.pitch, frame.width, frame.height,
                                             scoreLocalX, scoreLocalY, profile_.score);
            scoreValid = true;
            if (!haveScore_ || score != lastScore_) {
                const long long delta = haveScore_ ? score - lastScore_ : 0;
                std::string line = "{\"type\":\"score\",\"frame\":";
                appendInt(line, frameId);
                line += ",\"qpc\":";
                appendInt(line, qpc);
                line += ",\"t_ms\":";
                appendNumber(line, tMs, 3);
                line += ",\"score\":";
                appendInt(line, score);
                line += ",\"delta\":";
                appendInt(line, delta);
                line += "}";
                log_.line(line);
                ++stats_.scoreEvents;
                lastScore_ = score;
                haveScore_ = true;
            }
        }

        std::string line;
        line.reserve(256 + detections.size() * 72);
        line += "{\"type\":\"frame\",\"frame\":";
        appendInt(line, frameId);
        line += ",\"qpc\":";
        appendInt(line, qpc);
        line += ",\"present_qpc\":";
        appendInt(line, frame.presentQpc);
        line += ",\"acquire_qpc\":";
        appendInt(line, acquireQpc);
        line += ",\"t_ms\":";
        appendNumber(line, tMs, 3);
        line += ",\"dt_ms\":";
        appendNumber(line, frameDeltaMs, 3);
        line += ",\"infer_ms\":";
        appendNumber(line, inferMs, 3);
        line += ",\"det_count\":";
        appendInt(line, static_cast<long long>(detections.size()));
        line += ",\"score\":";
        if (scoreValid) {
            appendInt(line, score);
        } else {
            line += "null";
        }
        line += ",\"dets\":[";
        for (std::size_t i = 0; i < detections.size(); ++i) {
            const auto& det = detections[i];
            if (i != 0) {
                line += ",";
            }
            line += "{\"x\":";
            appendNumber(line, det.x, 1);
            line += ",\"cls\":";
            appendInt(line, det.cls);
            line += ",\"conf\":";
            appendNumber(line, det.conf, 4);
            line += ",\"prob\":";
            appendNumber(line, det.prob, 4);
            line += "}";
        }
        line += "]}";
        log_.line(line);

        if (stats_.frames == 0) {
            stats_.firstQpc = qpc;
        }
        prevQpc_ = qpc;
        stats_.lastQpc = qpc;
        stats_.frameMs.push_back(frameDeltaMs);
        ++stats_.frames;
        if (options_.maxFrames > 0 && stats_.frames >= options_.maxFrames) {
            done_ = true;
        }
        if (options_.maxSeconds > 0.0 && tMs >= options_.maxSeconds * 1000.0) {
            done_ = true;
        }
    }

    // Release any still-held lane after capture stopped and log it as an 'up'
    // event so every logged key-down has a matching key-up.
    void finalize() {
        stopScheduler();
        const long long qpc = qpcNow();
        const double tMs = qpcToMs(qpc - qpcStart_);
        for (int lane = 0; lane < Injector::kKeyCount; ++lane) {
            if (laneHold_[static_cast<std::size_t>(lane)] > 0) {
                laneHold_[static_cast<std::size_t>(lane)] = 0;
                std::string error;
                if (injector_.release(lane, error)) {
                    ++stats_.keyUps;
                    logKey("up", lane, stats_.frames, qpc, tMs, -1, "shutdown");
                }
            }
            if (laneDown_[static_cast<std::size_t>(lane)]) {
                laneDown_[static_cast<std::size_t>(lane)] = false;
                std::string error;
                if (injector_.release(lane, error)) {
                    ++stats_.keyUps;
                    logKey("up", lane, stats_.frames, qpc, tMs, -1, "shutdown");
                }
            }
        }
        injector_.releaseAll();
    }

    sr::json::Value summary(const std::string& error) const {
        using sr::json::Value;
        Value root = Value::makeObject();
        root["type"] = Value::makeString("summary");
        root["frames"] = Value::makeNumber(stats_.frames);
        root["triggers"] = Value::makeNumber(stats_.triggers);
        root["late_commits"] = Value::makeNumber(stats_.lateCommits);
        root["key_downs"] = Value::makeNumber(stats_.keyDowns.load());
        root["key_ups"] = Value::makeNumber(stats_.keyUps.load());
        root["score_events"] = Value::makeNumber(stats_.scoreEvents);
        root["score_final"] = Value::makeNumber(static_cast<double>(lastScore_));
        double durationMs = 0.0;
        double fps = 0.0;
        if (stats_.frames > 1 && stats_.lastQpc > stats_.firstQpc) {
            durationMs = qpcToMs(stats_.lastQpc - stats_.firstQpc);
            fps = static_cast<double>(stats_.frames - 1) * 1000.0 / durationMs;
        }
        root["duration_ms"] = Value::makeNumber(durationMs);
        root["fps"] = Value::makeNumber(fps);
        root["infer_ms"] = latencySummary(stats_.inferMs);
        root["frame_interval_ms"] = latencySummary(stats_.frameMs);
        root["load_ms"] = Value::makeNumber(stats_.loadMs);
        root["warmup_ms"] = Value::makeNumber(stats_.warmupMs);
        if (!error.empty()) {
            root["error"] = Value::makeString(error);
        }
        if (!stopReason_.empty()) {
            root["stop_reason"] = Value::makeString(stopReason_);
        }
        return root;
    }

private:
    struct ScheduledEvent {
        long long dueQpc = 0;
        int frameId = 0;
        int lane = 0;
        int trackId = -1;
        unsigned long long gen = 0;
        bool release = false;
    };
    struct ScheduledLater {
        bool operator()(const ScheduledEvent& a, const ScheduledEvent& b) const {
            return a.dueQpc > b.dueQpc;
        }
    };

    void stopScheduler() {
        if (!schedulerStarted_) {
            return;
        }
        schedStop_.store(true);
        schedCv_.notify_all();
        if (schedThread_.joinable()) {
            schedThread_.join();
        }
        schedulerStarted_ = false;
    }

    void setSchedulerError(const std::string& message) {
        std::lock_guard<std::mutex> lock(schedErrorMutex_);
        schedErrorText_ = message;
        schedError_.store(true);
    }

    void schedulerLoop() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        for (;;) {
            ScheduledEvent event;
            {
                std::unique_lock<std::mutex> lock(schedMutex_);
                schedCv_.wait(lock, [this] { return schedStop_.load() || !schedQueue_.empty(); });
                if (schedStop_.load()) {
                    break;
                }
                const long long due = schedQueue_.top().dueQpc;
                const long long now = qpcNow();
                if (now < due) {
                    const double remainMs = qpcToMs(due - now);
                    if (remainMs > 2.5) {
                        const long long waitUs = static_cast<long long>((remainMs - 1.5) * 1000.0);
                        schedCv_.wait_for(lock, std::chrono::microseconds(std::max<long long>(waitUs, 100)));
                        continue;
                    }
                    lock.unlock();
                    while (!schedStop_.load() && qpcNow() < due) {
                        YieldProcessor();
                    }
                    continue;
                }
                event = schedQueue_.top();
                schedQueue_.pop();
            }
            if (schedStop_.load()) {
                break;
            }
            processScheduledEvent(event, qpcNow());
        }
    }

    void processScheduledEvent(const ScheduledEvent& event, long long actualQpc) {
        const int lane = event.lane;
        if (!Injector::isKeyValid(lane)) {
            return;
        }
        const std::size_t idx = static_cast<std::size_t>(lane);
        if (event.release) {
            if (!laneDown_[idx] || laneGen_[idx] != event.gen) {
                return;
            }
            if (laneReleaseDue_[idx] > actualQpc) {
                return;
            }
            std::string error;
            if (!injector_.release(lane, error)) {
                setSchedulerError("key release failed: " + error);
                return;
            }
            laneDown_[idx] = false;
            laneReleaseDue_[idx] = 0;
            stats_.keyUps.fetch_add(1);
            logKey("up", lane, event.frameId, actualQpc, qpcToMs(actualQpc - qpcStart_),
                   event.trackId, "hold");
            return;
        }

        if (!injector_.dryRun() && GetForegroundWindow() != window_.hwnd) {
            setSchedulerError("target window lost foreground; refusing to inject keys");
            return;
        }
        if (!laneDown_[idx]) {
            std::string error;
            if (!injector_.press(lane, error)) {
                setSchedulerError("key press failed: " + error);
                return;
            }
            laneDown_[idx] = true;
            stats_.keyDowns.fetch_add(1);
            logKey("down", lane, event.frameId, actualQpc, qpcToMs(actualQpc - qpcStart_),
                   event.trackId, "trigger");
        }
        ++laneGen_[idx];
        const unsigned long long gen = laneGen_[idx];
        const long long releaseDue = actualQpc + msToQpc(profile_.trigger.holdMs);
        laneReleaseDue_[idx] = releaseDue;
        {
            std::lock_guard<std::mutex> lock(schedMutex_);
            ScheduledEvent release;
            release.dueQpc = releaseDue;
            release.frameId = event.frameId;
            release.lane = lane;
            release.trackId = event.trackId;
            release.gen = gen;
            release.release = true;
            schedQueue_.push(release);
        }
        schedCv_.notify_one();
    }

    void logKey(const char* action, int ikey, int frameId, long long qpc, double tMs, int trackId,
                const char* reason) {
        std::string line = "{\"type\":\"key\",\"action\":\"";
        line += action;
        line += "\",\"frame\":";
        appendInt(line, frameId);
        line += ",\"qpc\":";
        appendInt(line, qpc);
        line += ",\"t_ms\":";
        appendNumber(line, tMs, 3);
        line += ",\"ikey\":";
        appendInt(line, ikey);
        line += ",\"key\":";
        line += jsonString(keyString(ikey));
        line += ",\"track\":";
        appendInt(line, trackId);
        line += ",\"reason\":";
        line += jsonString(reason);
        line += "}";
        log_.line(line);
    }

    void logTrigger(const NoteTrack& track, const TriggerResult& trigger, int frameId, long long qpc, double tMs,
                    bool downTransition, long long dueQpc = 0, double scheduleMarginMs = 0.0,
                    long long plannedDueQpc = 0, double lateCommitMs = 0.0, double timeToLineMs = 0.0) {
        std::string line = "{\"type\":\"trigger\",\"frame\":";
        appendInt(line, frameId);
        line += ",\"qpc\":";
        appendInt(line, qpc);
        line += ",\"t_ms\":";
        appendNumber(line, tMs, 3);
        line += ",\"ikey\":";
        appendInt(line, track.ikey);
        line += ",\"key\":";
        line += jsonString(keyString(track.ikey));
        line += ",\"track\":";
        appendInt(line, track.id);
        line += ",\"x\":";
        appendNumber(line, track.x, 3);
        line += ",\"x0\":";
        appendNumber(line, track.x0, 3);
        line += ",\"x_pre\":";
        appendNumber(line, track.xPre, 3);
        line += ",\"v\":";
        appendNumber(line, track.v, 3);
        line += ",\"fps\":";
        appendNumber(line, track.fps, 3);
        if (track.hasFit) {
            line += ",\"fit_x\":";
            appendNumber(line, track.fitX, 3);
            line += ",\"fit_v\":";
            appendNumber(line, track.fitV, 3);
            line += ",\"fit_rmse\":";
            appendNumber(line, track.fitRmse, 3);
            line += ",\"fit_inliers\":";
            appendInt(line, track.fitInliers);
        }
        line += ",\"lead_px\":";
        appendNumber(line, trigger.leadPx, 3);
        line += ",\"down_transition\":";
        line += downTransition ? "true" : "false";
        if (dueQpc != 0) {
            line += ",\"scheduled\":true,\"due_qpc\":";
            appendInt(line, dueQpc);
            line += ",\"planned_due_qpc\":";
            appendInt(line, plannedDueQpc != 0 ? plannedDueQpc : dueQpc);
            line += ",\"schedule_margin_ms\":";
            appendNumber(line, scheduleMarginMs, 3);
            line += ",\"late_commit_ms\":";
            appendNumber(line, lateCommitMs, 3);
            line += ",\"time_to_line_ms\":";
            appendNumber(line, timeToLineMs, 3);
        }
        line += "}";
        log_.line(line);
    }

    const Options& options_;
    const Profile& profile_;
    TargetWindow window_;
    Detector& detector_;
    Injector& injector_;
    EventLog& log_;
    long long qpcStart_ = 0;
    NoteTracker tracker_;
    RectI modelAbs_{};
    int scoreAbsX_ = 0;
    int scoreAbsY_ = 0;
    bool scoreEnabled_ = false;
    bool loggedCapture_ = false;
    bool done_ = false;
    std::string stopReason_;
    bool haveScore_ = false;
    long long lastScore_ = 0;
    std::array<int, Injector::kKeyCount> laneHold_{};
    bool schedulerStarted_ = false;
    std::atomic<bool> schedStop_{false};
    std::atomic<bool> schedError_{false};
    std::mutex schedErrorMutex_;
    std::string schedErrorText_;
    std::thread schedThread_;
    std::mutex schedMutex_;
    std::condition_variable schedCv_;
    std::priority_queue<ScheduledEvent, std::vector<ScheduledEvent>, ScheduledLater> schedQueue_;
    std::array<bool, Injector::kKeyCount> laneDown_{};
    std::array<unsigned long long, Injector::kKeyCount> laneGen_{};
    std::array<long long, Injector::kKeyCount> laneReleaseDue_{};
    long long prevQpc_ = 0;
    PlayerStats stats_;
};

std::unique_ptr<Profile> loadProfile(const Options& options, std::string& error) {
    try {
        auto profile = std::make_unique<Profile>();
        if (!options.profilePath.empty()) {
            *profile = Profile::load(options.profilePath);
        }
        applyClientRoi(*profile, options.clientRoi);
        if (options.noScore) {
            profile->score.enabled = false;
        }
        if (options.warmupOverride >= 0) {
            profile->runtime.warmupFrames = options.warmupOverride;
        }
        error.clear();
        return profile;
    } catch (const std::exception& e) {
        error = e.what();
        return nullptr;
    }
}

int runDetectRaw(const Options& options, const Profile& profile, std::string& error) {
    std::ifstream in(options.detectRawPath, std::ios::binary | std::ios::ate);
    if (!in) {
        error = "cannot open raw input: " + options.detectRawPath;
        return 2;
    }
    const std::streamsize size = in.tellg();
    const std::size_t expected = static_cast<std::size_t>(options.rawW) * options.rawH * 4;
    if (size != static_cast<std::streamsize>(expected) || options.rawW != 128 || options.rawH != 224) {
        error = "detect-raw expects a 128x224 BGRA file (" + std::to_string(expected) + " bytes)";
        return 2;
    }
    in.seekg(0);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(data.data()), size);

    Detector detector;
    if (!detector.load(options.model, options.device, profile.model, error)) {
        return 2;
    }
    const long long begin = qpcNow();
    const auto detections = detector.detect(data.data(), options.rawW * 4, options.rawW, options.rawH);
    const long long end = qpcNow();
    std::string line = "{\"device\":";
    line += jsonString(detector.deviceName());
    line += ",\"infer_ms\":";
    appendNumber(line, qpcToMs(end - begin), 3);
    line += ",\"detections\":[";
    for (std::size_t i = 0; i < detections.size(); ++i) {
        const auto& det = detections[i];
        if (i != 0) {
            line += ",";
        }
        line += "{\"x\":";
        appendNumber(line, det.x, 1);
        line += ",\"cls\":";
        appendInt(line, det.cls);
        line += ",\"conf\":";
        appendNumber(line, det.conf, 4);
        line += ",\"prob\":";
        appendNumber(line, det.prob, 4);
        line += ",\"score\":";
        appendNumber(line, det.score, 4);
        line += "}";
    }
    line += "]}";
    std::cout << line << "\n" << std::flush;
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    QueryPerformanceFrequency(&gQpcFreq);
    SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    timeBeginPeriod(1);

    Options options;
    try {
        options = parseOptions(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 2;
    }

    std::string error;
    std::unique_ptr<Profile> profilePtr = loadProfile(options, error);
    if (!profilePtr) {
        std::cerr << "error: " << error << "\n";
        return 2;
    }
    const Profile& profile = *profilePtr;

    if (!options.detectRawPath.empty()) {
        const int rc = runDetectRaw(options, profile, error);
        if (!error.empty()) {
            std::cerr << "error: " << error << "\n";
        }
        return rc;
    }

    if (!options.hwndGiven && options.pid == 0 && options.title.empty()) {
        std::cerr << "error: specify --pid, --title or --hwnd\n";
        return 2;
    }

    TargetWindow window;
    if (!srvision::findTargetWindow(options.hwndGiven ? options.hwnd : 0, options.pid,
                                    srvision::wideFromUtf8(options.title), window, error)) {
        std::cerr << "error: " << error << "\n";
        return 2;
    }

    EventLog log;
    if (!log.open(options.logPath, error)) {
        std::cerr << "error: " << error << "\n";
        return 2;
    }

    std::uint64_t modelSize = 0;
    const std::string modelSha = sha256File(options.model, modelSize);
    if (modelSha.empty()) {
        std::cerr << "error: cannot read model file: " << options.model << "\n";
        return 2;
    }

    const long long qpcStart = qpcNow();
    Detector detector;
    const long long loadBegin = qpcNow();
    if (!detector.load(options.model, options.device, profile.model, error)) {
        std::cerr << "error: " << error << "\n";
        return 2;
    }
    const long long loadEnd = qpcNow();

    Injector injector;
    if (!injector.init(options.interceptionDll, options.inputDevice, options.dryRun, error)) {
        std::cerr << "error: " << error << "\n";
        return 2;
    }

    if (options.focus) {
        srvision::focusWindow(window.hwnd);
        Sleep(150);
    }

    Player player(options, profile, window, detector, injector, log, qpcStart);
    if (!player.init(error)) {
        std::cerr << "error: " << error << "\n";
        return 2;
    }

    // Meta event (compact JSON, one line).
    {
        using sr::json::Value;
        Value meta = Value::makeObject();
        meta["type"] = Value::makeString("meta");
        meta["tool"] = Value::makeString("srvision_player");
        meta["version"] = Value::makeNumber(1);
        meta["qpc_start"] = Value::makeNumber(static_cast<double>(qpcStart));
        meta["qpc_freq"] = Value::makeNumber(static_cast<double>(gQpcFreq.QuadPart));
        Value target = Value::makeObject();
        target["pid"] = Value::makeNumber(static_cast<double>(window.pid));
        target["hwnd"] = Value::makeNumber(static_cast<double>(reinterpret_cast<std::uintptr_t>(window.hwnd)));
        target["title"] = Value::makeString(srvision::utf8FromWide(window.title));
        target["foreground_at_start"] = Value::makeBool(srvision::isWindowForeground(window.hwnd));
        Value client = Value::makeObject();
        client["x"] = Value::makeNumber(window.client.x);
        client["y"] = Value::makeNumber(window.client.y);
        client["w"] = Value::makeNumber(window.client.w);
        client["h"] = Value::makeNumber(window.client.h);
        target["client"] = std::move(client);
        Value roi = Value::makeObject();
        roi["x"] = Value::makeNumber(player.modelAbsRoi().x);
        roi["y"] = Value::makeNumber(player.modelAbsRoi().y);
        roi["w"] = Value::makeNumber(player.modelAbsRoi().w);
        roi["h"] = Value::makeNumber(player.modelAbsRoi().h);
        target["model_roi_desktop"] = std::move(roi);
        meta["target"] = std::move(target);

        Value model = Value::makeObject();
        model["path"] = Value::makeString(options.model);
        model["size"] = Value::makeNumber(static_cast<double>(modelSize));
        model["sha256"] = Value::makeString(modelSha);
        model["device"] = Value::makeString(detector.deviceName());
        meta["model"] = std::move(model);

        Value interception = Value::makeObject();
        interception["dll"] = Value::makeString(options.interceptionDll);
        interception["device"] = Value::makeNumber(injector.device());
        interception["device_name"] = Value::makeString(injector.deviceName());
        interception["dry_run"] = Value::makeBool(options.dryRun);
        meta["interception"] = std::move(interception);

        meta["profile"] = Value::parse(profile.resolvedJson());
        meta["score_enabled"] = Value::makeBool(player.scoreEnabled());
        std::string command;
        for (int i = 0; i < argc; ++i) {
            if (i != 0) {
                command += ' ';
            }
            command += argv[i];
        }
        meta["argv"] = Value::makeString(command);
        log.line(meta.dump(0));
    }

    const long long warmupBegin = qpcNow();
    if (profile.runtime.warmupFrames > 0) {
        if (!detector.warmup(profile.runtime.warmupFrames, error)) {
            std::cerr << "error: " << error << "\n";
            return 2;
        }
    }
    const long long warmupEnd = qpcNow();
    player.stats().warmupMs = qpcToMs(warmupEnd - warmupBegin);

    DxgiCapture capture;
    if (!capture.start(player.modelAbsRoi(), [&player](const FrameView& frame) { player.onFrame(frame); }, error)) {
        std::cerr << "error: " << error << "\n";
        using sr::json::Value;
        Value summary = player.summary("capture start failed: " + error);
        log.line(summary.dump(0));
        log.flush();
        return 2;
    }

    bool targetClosed = false;
    while (capture.running() && !gStopRequested.load() && !player.done()) {
        if (!IsWindow(window.hwnd)) {
            targetClosed = true;
            break;
        }
        Sleep(20);
    }
    capture.stop();
    const std::string captureError = capture.error();
    player.finalize();
    log.flush();

    if (!captureError.empty()) {
        std::cerr << "error: " << captureError << "\n";
    }
    PlayerStats& stats = player.stats();
    stats.loadMs = qpcToMs(loadEnd - loadBegin);
    using sr::json::Value;
    Value summary = player.summary(captureError);
    summary["target_closed"] = Value::makeBool(targetClosed);
    log.line(summary.dump(0));
    log.flush();

    std::cout << "srvision_player: frames=" << stats.frames << " triggers=" << stats.triggers
              << " late_commits=" << stats.lateCommits
              << " downs=" << stats.keyDowns.load() << " ups=" << stats.keyUps.load() << " infer_avg_ms=" << meanOf(stats.inferMs)
              << " target_pid=" << window.pid << " hwnd=0x" << std::hex
              << reinterpret_cast<std::uintptr_t>(window.hwnd) << std::dec << "\n";
    return captureError.empty() && error.empty() ? 0 : 1;
}
