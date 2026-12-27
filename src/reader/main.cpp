#define SDL_MAIN_HANDLED

#include <SDL.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

#include "imgui.h"

#include "app/app_session.h"
#include "app/config.h"
#include "app/player_api.h"
#include "audio/audio_clock.h"
#include "core/chart.h"
#include "core/fixture.h"
#include "core/json.h"
#include "game/clef_animation.h"
#include "game/freeplay_flow.h"
#include "game/heartbeat_clock.h"
#include "game/rhythm_judge.h"
#include "game/timeline_clock.h"
#include "format/song_package.h"
#include "render/canvas.h"
#include "ui/layout_bridge.h"
#include "render/lyrics.h"
#include "render/reader_scene.h"
#include "render/texture.h"
#include "render/text_renderer.h"
#include "ui/ui_pack.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <random>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <sstream>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

// Resolve a UI-pack sprite image path without assuming its file extension.
std::filesystem::path uiSpritePath(const sr::ui::UiPack& pack, const char* name) {
    const auto it = pack.sprites.find(name);
    if (it == pack.sprites.end() || it->second.file.empty()) {
        return {};
    }
    return pack.root / it->second.file;
}

struct Options {
    enum class TimingProfile { Legacy, Precise };
    enum class VisualMode { Refresh, Smooth30 };
    enum class MusicTiming { Wave, Timer };
    std::filesystem::path song = "data/songs/demo";
    std::filesystem::path ui = "assets/ui/default";
    std::filesystem::path background;
    std::filesystem::path font;
    std::string screenshot;
    std::string language = "en";
    double time = 0.0;
    double mouthUnitMs = 233.333;
    double mouthStartOffsetMs = 30.0;
    double bganimFrameMs = 0.0;
    double bganimFadeMs = 0.0;
    // Engine-confirmed: 60 ticks of closed curtain + 21 ticks of opening at 30Hz.
    double introSeconds = 81.0 / 30.0;
    float speed = 1.0f;
    double inputOffsetMs = 0.0;
    bool inputOffsetProvided = false;
    bool difficultyProvided = false;
    bool uiProvided = false;
    sr::Difficulty difficulty = sr::Difficulty::Hard;
    int clefLevel = 2;
    int score = 0;
    int gauge = 20;
    float lyricSize = 30.0f;
    float lyricY = 15.0f;
    bool play = false;
    bool noAudio = false;
    bool calibrate = false;
    bool handHints = false;
    bool noImgui = false;
    bool musicVolumeProvided = false;
    float musicVolume = 1.0f;
    bool sampleVolumeProvided = false;
    float sampleVolume = 1.0f;
    bool showNotes = true;
    bool drawScore = true;
    bool fixed60 = false;
    bool loopAProvided = false;
    bool loopBProvided = false;
    double loopA = 0.0;
    double loopB = 0.0;
    int maxLoops = 0;
    bool useOpenGl = false;
    std::string scaleFilter = "bilinear";
    bool scaleFilterProvided = false;
    int scaleBenchFrames = 0;
    int windowWidth = 0;
    int windowHeight = 0;
    bool noLayout = false;
    bool quitOnEnd = false;
    sr::game::ClockMode clockMode = sr::game::ClockMode::Original;
    int autoFree = 0;
    bool playPositionClock = false;
    bool anime = true;
    int wordMode = 1; // 0=off, 1=normal, 2=high
    bool lyricSizeProvided = false;
    TimingProfile timing = TimingProfile::Legacy;
    sr::game::HeartbeatMode heartbeat = sr::game::HeartbeatMode::Legacy5;
    sr::game::TimerSource timerSource = sr::game::TimerSource::Simulated;
    MusicTiming musicTiming = MusicTiming::Wave;
    VisualMode visualMode = VisualMode::Smooth30;
    int frameCapHz = 0; // 0 = VSync/full
    double reorderMs = 20.0;
    double outputLatencyMs = 0.0;
    bool clockProvided = false;
    bool heartbeatProvided = false;
    bool visualProvided = false;
    std::filesystem::path flowTrace;
    std::filesystem::path judgeTrace;
    std::filesystem::path liveJudgeTrace;
    // Startup phase control is a per-run launch parameter, never per-song.
    // When enabled, the 30Hz heartbeat grid is re-anchored (once, at Play)
    // to the first audio callback anchor plus startPhaseMs. No continuous
    // drift correction is performed.
    bool startPhaseLock = false;
    bool startPhaseLockProvided = false;
    double startPhaseMs = 0.0;
    std::filesystem::path phaseTrace;
    // Optional judge-window overrides in milliseconds. Defaults remain the
    // retail/preview constants when unset. Intended for experiments and the
    // trainer; benchmark profiles do not set these.
    std::optional<double> judgePerfectMs;
    std::optional<double> judgeGreatMs;
    std::optional<double> judgeGoodMs;
    std::optional<double> judgeScanPadMs;
    bool preciseInputPoll = true;
    bool preciseInputPollProvided = false;
    bool preloadBga = true;
    // Headless fixture replay: drive the reader main loop from recorded
    // audio/delta/input frames without SDL, audio device or rendering.
    // Offline deterministic capture (video/screenshot production). All
    // behavior is opt-in and never used by normal interactive sessions.
    std::filesystem::path captureScript;
    std::filesystem::path captureVideo;
    std::filesystem::path fixtureFrames;
    std::filesystem::path fixtureInputs;
    std::filesystem::path fixtureTrace;
    std::filesystem::path renderTrace;
    std::filesystem::path drawTrace;
    int fixtureFps = 60;
    // Pixel-level visual verification: software render of drawReader at chosen
    // fixture indices (raw BGRA frames, same layout as SRHOOK_FB_DUMP).
    std::filesystem::path pixelDump;
    std::string pixelIndices;
    int pixelEvery = 0;
};

struct CaptureAction {
    int frame = 0;
    int order = 0;
    int duration = 1;
    std::string type;
    std::string target;
    std::string label;
    std::string value;
    double number = 0.0;
    bool flag = false;
};

struct CaptureScript {
    int fps = 60;
    int frames = 0;
    bool autoHits = true;
    std::vector<CaptureAction> actions;
};

std::string captureJsonScalar(const sr::json::Value* value) {
    if (value == nullptr) {
        return {};
    }
    if (value->isString()) {
        return value->string;
    }
    if (value->isBool()) {
        return value->boolean ? "1" : "0";
    }
    if (value->isNumber()) {
        std::ostringstream out;
        out.precision(12);
        out << value->number;
        return out.str();
    }
    return {};
}

CaptureScript loadCaptureScript(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open capture script: " + path.string());
    }
    std::ostringstream text;
    text << in.rdbuf();
    const sr::json::Value root = sr::json::Value::parse(text.str());
    if (!root.isObject()) {
        throw std::runtime_error("capture script root must be an object");
    }
    CaptureScript script;
    if (const auto* fps = root.find("fps"); fps != nullptr && fps->isNumber()) {
        script.fps = static_cast<int>(fps->number);
    }
    if (script.fps <= 0) {
        throw std::runtime_error("capture script fps must be positive");
    }
    if (const auto* frames = root.find("frames");
        frames != nullptr && frames->isNumber()) {
        script.frames = static_cast<int>(frames->number);
    }
    if (script.frames <= 0) {
        throw std::runtime_error("capture script frames must be positive");
    }
    if (const auto* autoHits = root.find("auto_hits");
        autoHits != nullptr && autoHits->isBool()) {
        script.autoHits = autoHits->boolean;
    }
    const auto* actions = root.find("actions");
    if (actions == nullptr || !actions->isArray()) {
        throw std::runtime_error("capture script requires actions array");
    }
    int order = 0;
    for (const auto& item : actions->array) {
        if (!item.isObject()) {
            throw std::runtime_error("capture action must be an object");
        }
        CaptureAction action;
        action.order = order++;
        if (const auto* frame = item.find("frame");
            frame != nullptr && frame->isNumber()) {
            action.frame = static_cast<int>(frame->number);
        }
        if (const auto* type = item.find("type"); type != nullptr && type->isString()) {
            action.type = type->string;
        }
        if (action.type.empty()) {
            throw std::runtime_error("capture action missing type");
        }
        action.target = captureJsonScalar(item.find("target"));
        action.label = captureJsonScalar(item.find("label"));
        action.value = captureJsonScalar(item.find("value"));
        if (const auto* value = item.find("value"); value != nullptr && value->isNumber()) {
            action.number = value->number;
        }
        if (const auto* value = item.find("value"); value != nullptr && value->isBool()) {
            action.flag = value->boolean;
        }
        if (const auto* number = item.find("number");
            number != nullptr && number->isNumber()) {
            action.number = number->number;
        }
        if (const auto* flag = item.find("flag"); flag != nullptr && flag->isBool()) {
            action.flag = flag->boolean;
        }
        if (const auto* duration = item.find("duration");
            duration != nullptr && duration->isNumber()) {
            action.duration = std::max(1, static_cast<int>(duration->number));
        }
        script.actions.push_back(action);
    }
    std::stable_sort(script.actions.begin(), script.actions.end(),
                     [](const CaptureAction& a, const CaptureAction& b) {
                         if (a.frame != b.frame) return a.frame < b.frame;
                         return a.order < b.order;
                     });
    return script;
}

void printUsage() {
    std::cout
        << "srplayer - Symphonic Rain chart/UI trainer (direct trainer mode)\n"
        << "\n"
        << "Usage:\n"
        << "  srplayer --song <dir> [options]   (or menu mode without --song)\n"
        << "\n"
        << "Options:\n"
        << "  --song <dir>       standard song package (default: data/songs/demo)\n"
        << "  --ui <dir>         UI pack (default: assets/ui/default)\n"
        << "  --background <png> override background image\n"
        << "  --language <code>  lyric/title language (default: en)\n"
        << "  --font <file>      CJK font for lyrics (default: system font)\n"
        << "  --lyric-size <px>  lyric font size (default: from --word)\n"
        << "  --lyric-y <px>     lyric top offset from word_panel (default: 15)\n"
        << "  --mouth-unit-ms <ms>  one S266 mouth unit (default: 233.333)\n"
        << "  --bganim-frame-ms <ms> BGANIM frame interval (0 = static first frame)\n"
        << "  --bganim-fade-ms <ms>  BGANIM group crossfade (0 = instant)\n"
        << "  --renderer <sdl|gl>    rendering backend (default: sdl)\n"
        << "  --scale-filter <bilinear|sharp|fsr1|bicubic>  GL upscale filter (default: bilinear)\n"
        << "  --scale-bench <frames>  benchmark GL post-upscale frame time (testing)\n"
        << "  --window-size <W>x<H>  override initial window/backbuffer size (testing)\n"
        << "  --no-layout            ignore layout.json, use ui.json geometry\n"
        << "  --quit-on-end          exit when the song ends (Free Play loop)\n"
        << "  --timing <legacy|precise>  timing profile (default: legacy)\n"
        << "  --clock <original|precise>  judge clock (default: from --timing)\n"
        << "  --heartbeat <legacy5|legacy10|smooth30|render30>\n"
        << "  --timer <sim|os>       heartbeat timer source (default: sim)\n"
        << "  --music-timing <wave|timer>  retail MusicTimingMode (default: wave)\n"
        << "  --fps-mode <full|30>   frame pacing (default: full)\n"
        << "  --visual <refresh|smooth30>  visual clock (default: from --timing)\n"
        << "  --reorder-ms <ms>      precise input reorder window (default: 20)\n"
        << "  --output-latency-ms <ms>  precise output latency compensation\n"
        << "  --flow-trace <csv>    write per-frame Free Play trace\n"
        << "  --judge-trace <csv>  write per-note judgement records\n"
        << "  --live-judge-trace <csv>  stream/flush judgements (testing)\n"
        << "  --phase-trace <csv>    per-frame audio/video/tick phase diagnostics\n"
        << "  --start-phase-ms <ms>  lock startup 30Hz grid to first audio anchor + offset (per-run)\n"
        << "  --lock-start-phase     lock startup phase using offset 0\n"
        << "  --no-lock-start-phase  disable startup phase lock (legacy free-running heartbeat)\n"
        << "  --judge-perfect-ms <ms> override judge Perfect distance (default 13.333)\n"
        << "  --judge-great-ms <ms>   override judge Great distance (default 53.333)\n"
        << "  --judge-good-ms <ms>    override judge Good distance (default 106.667)\n"
        << "  --judge-scan-pad-ms <ms> extra original-clock scan-window pad (default 0)\n"
        << "  --precise-input-poll  precise clock: force high-rate Win32 input QPC poller (default on)\n"
        << "  --no-precise-input-poll  precise clock: use legacy SDL event timestamp/mapping\n"
        << "  --no-preload-bga      disable eager BGA/character texture preload before play\n"
        << "  --capture-script <json> deterministic offline capture/action script (video production)\n"
        << "  --capture-video <mp4>   encode the captured frames to MP4 via ffmpeg\n"
        << "  --fixture <frames.csv>  headless fixture replay (no window/audio/render)\n"
        << "  --fixture-inputs <csv>   fixture DInput events\n"
        << "  --fixture-trace <csv>    tee fixture frame/hit trace to a file\n"
        << "  --render-trace <csv>     headless render-state trace (fixture mode)\n"
        << "  --draw-trace <csv>       headless drawReader op trace (fixture mode)\n"
        << "  --pixel-dump <dir>       write software BGRA frames (fixture mode)\n"
        << "  --pixel-indices <list>   comma-separated fixture indices to pixel-dump\n"
        << "  --pixel-every <n>        pixel-dump every nth fixture frame\n"
        << "  --fixture-fps <hz>       fixture synthetic clock rate (default 60)\n"
        << "  --auto-free <0|1|2>    0=off, 1=Auto, 2=Demo (default: 0)\n"
        << "  --audio-clock <write|play>  audio clock source (default: write)\n"
        << "  --anime <on|off>       BGA/character animation (default: on)\n"
        << "  --word <off|normal|hq> lyric font mode (default: normal)\n"
        << "  --intro <seconds>      opening curtain pre-roll (default 2.7, 0 = off)\n"
        << "  --no-intro             same as --intro 0\n"
        << "  --mouth-start-offset-ms <ms>  mouth start delay (default: 30)\n"
        << "  --input-offset-ms <ms>        input latency compensation (default: 0)\n"
        << "  --speed <x>        playback speed 0.25..2.0 (pitch preserved)\n"
        << "  --difficulty <hard|normal|easy>  difficulty (default: hard)\n"
        << "  --time <seconds>   initial chart time\n"
        << "  --clef <0..6>      initial clef level\n"
        << "  --score <value>    initial score (default: 0)\n"
        << "  --gauge <0..59>    initial gauge (default: 20)\n"
        << "  --play             start with playback enabled\n"
        << "  --no-audio         disable audio playback/clock\n"
        << "  --calibrate        open the calibration-mode skeleton\n"
        << "  --hand-hints       show upcoming key/hand hints\n"
        << "  --no-imgui         disable ImGui debug/trainer panels (pure game)\n"
        << "  --music-volume <x> music gain 0..1.5 (default: config)\n"
        << "  --sample-volume <x> sample gain 0..1.5 (default: config)\n"
        << "  --show-notes <0|1> show falling notes (default: 1)\n"
        << "  --draw-score <0|1> draw score/gauge (default: 1)\n"
        << "  --fixed60          fixed 60Hz frame pacing (training mode)\n"
        << "  --loop-a <sec>     A-B loop start (training mode)\n"
        << "  --loop-b <sec>     A-B loop end (training mode)\n"
        << "  --max-loops <n>    stop after n A-B loops (non-interactive self-check)\n"
        << "  --screenshot <bmp> render one frame, save BMP, and exit\n"
        << "  --help             show this help\n";
}

Options parseOptions(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto value = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                throw std::runtime_error(std::string("missing value for ") + name);
            }
            return argv[++i];
        };

        if (arg == "--song") {
            options.song = value("--song");
        } else if (arg == "--ui") {
            options.ui = value("--ui");
            options.uiProvided = true;
        } else if (arg == "--background") {
            options.background = value("--background");
        } else if (arg == "--language") {
            options.language = value("--language");
        } else if (arg == "--font") {
            options.font = value("--font");
        } else if (arg == "--lyric-size") {
            options.lyricSize = std::stof(value("--lyric-size"));
            options.lyricSizeProvided = true;
        } else if (arg == "--lyric-y") {
            options.lyricY = std::stof(value("--lyric-y"));
        } else if (arg == "--mouth-unit-ms") {
            options.mouthUnitMs = std::stod(value("--mouth-unit-ms"));
        } else if (arg == "--mouth-start-offset-ms") {
            options.mouthStartOffsetMs = std::stod(value("--mouth-start-offset-ms"));
        } else if (arg == "--bganim-frame-ms") {
            options.bganimFrameMs = std::stod(value("--bganim-frame-ms"));
        } else if (arg == "--bganim-fade-ms") {
            options.bganimFadeMs = std::stod(value("--bganim-fade-ms"));
        } else if (arg == "--input-offset-ms") {
            options.inputOffsetMs = std::stod(value("--input-offset-ms"));
            options.inputOffsetProvided = true;
        } else if (arg == "--speed") {
            options.speed = std::stof(value("--speed"));
            options.speed = std::clamp(options.speed, 0.25f, 2.0f);
        } else if (arg == "--difficulty") {
            if (!sr::parseDifficulty(value("--difficulty"), options.difficulty)) {
                throw std::runtime_error("invalid difficulty (expected hard/normal/easy)");
            }
            options.difficultyProvided = true;
        } else if (arg == "--time") {
            options.time = std::stod(value("--time"));
        } else if (arg == "--clef") {
            options.clefLevel = std::stoi(value("--clef"));
        } else if (arg == "--score") {
            options.score = std::stoi(value("--score"));
        } else if (arg == "--gauge") {
            options.gauge = std::stoi(value("--gauge"));
        } else if (arg == "--play") {
            options.play = true;
        } else if (arg == "--no-audio") {
            options.noAudio = true;
        } else if (arg == "--calibrate") {
            options.calibrate = true;
        } else if (arg == "--hand-hints") {
            options.handHints = true;
        } else if (arg == "--no-imgui") {
            options.noImgui = true;
        } else if (arg == "--music-volume") {
            options.musicVolume = std::clamp(std::stof(value("--music-volume")), 0.0f, 1.5f);
            options.musicVolumeProvided = true;
        } else if (arg == "--sample-volume") {
            options.sampleVolume = std::clamp(std::stof(value("--sample-volume")), 0.0f, 1.5f);
            options.sampleVolumeProvided = true;
        } else if (arg == "--show-notes") {
            options.showNotes = std::stoi(value("--show-notes")) != 0;
        } else if (arg == "--draw-score") {
            options.drawScore = std::stoi(value("--draw-score")) != 0;
        } else if (arg == "--fixed60") {
            options.fixed60 = true;
            options.frameCapHz = 60;
        } else if (arg == "--loop-a") {
            options.loopA = std::stod(value("--loop-a"));
            options.loopAProvided = true;
        } else if (arg == "--loop-b") {
            options.loopB = std::stod(value("--loop-b"));
            options.loopBProvided = true;
        } else if (arg == "--max-loops") {
            options.maxLoops = std::stoi(value("--max-loops"));
        } else if (arg == "--intro") {
            options.introSeconds = std::max(0.0, std::stod(value("--intro")));
        } else if (arg == "--no-intro") {
            options.introSeconds = 0.0;
        } else if (arg == "--no-layout") {
            options.noLayout = true;
        } else if (arg == "--quit-on-end") {
            options.quitOnEnd = true;
        } else if (arg == "--timing") {
            const std::string mode = value("--timing");
            if (mode == "legacy") {
                options.timing = Options::TimingProfile::Legacy;
            } else if (mode == "precise") {
                options.timing = Options::TimingProfile::Precise;
            } else {
                throw std::invalid_argument("unknown timing profile: " + mode);
            }
        } else if (arg == "--clock" || arg == "--judge") {
            const std::string mode = value(arg.c_str());
            if (mode == "precise") {
                options.clockMode = sr::game::ClockMode::Precise;
            } else if (mode == "original" || mode == "legacy") {
                options.clockMode = sr::game::ClockMode::Original;
            } else {
                throw std::invalid_argument("unknown judge mode: " + mode);
            }
            options.clockProvided = true;
        } else if (arg == "--heartbeat") {
            const std::string mode = value("--heartbeat");
            if (mode == "legacy5") {
                options.heartbeat = sr::game::HeartbeatMode::Legacy5;
            } else if (mode == "legacy10") {
                options.heartbeat = sr::game::HeartbeatMode::Legacy10;
            } else if (mode == "smooth30") {
                options.heartbeat = sr::game::HeartbeatMode::Smooth30;
            } else if (mode == "render30") {
                options.heartbeat = sr::game::HeartbeatMode::Render30;
            } else {
                throw std::invalid_argument("unknown heartbeat mode: " + mode);
            }
            options.heartbeatProvided = true;
        } else if (arg == "--timer") {
            const std::string mode = value("--timer");
            if (mode == "sim") {
                options.timerSource = sr::game::TimerSource::Simulated;
            } else if (mode == "os") {
                options.timerSource = sr::game::TimerSource::Os;
            } else {
                throw std::invalid_argument("unknown timer source: " + mode);
            }
        } else if (arg == "--music-timing") {
            const std::string mode = value("--music-timing");
            if (mode == "wave") {
                options.musicTiming = Options::MusicTiming::Wave;
            } else if (mode == "timer") {
                options.musicTiming = Options::MusicTiming::Timer;
            } else {
                throw std::invalid_argument("unknown music timing mode: " + mode);
            }
        } else if (arg == "--fps-mode") {
            const std::string mode = value("--fps-mode");
            if (mode == "full") {
                options.frameCapHz = 0;
            } else if (mode == "30") {
                options.frameCapHz = 30;
            } else {
                throw std::invalid_argument("unsupported fps mode: " + mode);
            }
        } else if (arg == "--visual") {
            const std::string mode = value("--visual");
            if (mode == "refresh") {
                options.visualMode = Options::VisualMode::Refresh;
            } else if (mode == "smooth30") {
                options.visualMode = Options::VisualMode::Smooth30;
            } else {
                throw std::invalid_argument("unknown visual mode: " + mode);
            }
            options.visualProvided = true;
        } else if (arg == "--reorder-ms") {
            options.reorderMs = std::max(0.0, std::stod(value("--reorder-ms")));
        } else if (arg == "--output-latency-ms") {
            options.outputLatencyMs = std::stod(value("--output-latency-ms"));
        } else if (arg == "--flow-trace") {
            options.flowTrace = value("--flow-trace");
        } else if (arg == "--judge-trace") {
            options.judgeTrace = value("--judge-trace");
        } else if (arg == "--live-judge-trace") {
            options.liveJudgeTrace = value("--live-judge-trace");
        } else if (arg == "--phase-trace") {
            options.phaseTrace = value("--phase-trace");
        } else if (arg == "--start-phase-ms") {
            options.startPhaseMs = std::stod(value("--start-phase-ms"));
            options.startPhaseLock = true;
            options.startPhaseLockProvided = true;
        } else if (arg == "--lock-start-phase") {
            options.startPhaseLock = true;
            options.startPhaseLockProvided = true;
        } else if (arg == "--no-lock-start-phase") {
            options.startPhaseLock = false;
            options.startPhaseLockProvided = true;
        } else if (arg == "--judge-perfect-ms") {
            options.judgePerfectMs = std::stod(value("--judge-perfect-ms"));
        } else if (arg == "--judge-great-ms") {
            options.judgeGreatMs = std::stod(value("--judge-great-ms"));
        } else if (arg == "--judge-good-ms") {
            options.judgeGoodMs = std::stod(value("--judge-good-ms"));
        } else if (arg == "--judge-scan-pad-ms") {
            options.judgeScanPadMs = std::stod(value("--judge-scan-pad-ms"));
        } else if (arg == "--precise-input-poll") {
            options.preciseInputPoll = true;
            options.preciseInputPollProvided = true;
        } else if (arg == "--no-precise-input-poll") {
            options.preciseInputPoll = false;
            options.preciseInputPollProvided = true;
        } else if (arg == "--no-preload-bga") {
            options.preloadBga = false;
        } else if (arg == "--capture-script") {
            options.captureScript = value("--capture-script");
        } else if (arg == "--capture-video") {
            options.captureVideo = value("--capture-video");
        } else if (arg == "--fixture") {
            options.fixtureFrames = value("--fixture");
        } else if (arg == "--fixture-inputs") {
            options.fixtureInputs = value("--fixture-inputs");
        } else if (arg == "--fixture-trace") {
            options.fixtureTrace = value("--fixture-trace");
        } else if (arg == "--render-trace") {
            options.renderTrace = value("--render-trace");
        } else if (arg == "--draw-trace") {
            options.drawTrace = value("--draw-trace");
        } else if (arg == "--pixel-dump") {
            options.pixelDump = value("--pixel-dump");
        } else if (arg == "--pixel-indices") {
            options.pixelIndices = value("--pixel-indices");
        } else if (arg == "--pixel-every") {
            options.pixelEvery = std::max(0, std::stoi(value("--pixel-every")));
        } else if (arg == "--fixture-fps") {
            options.fixtureFps = std::clamp(std::stoi(value("--fixture-fps")), 1, 240);
        } else if (arg == "--auto-free") {
            options.autoFree = std::clamp(std::stoi(value("--auto-free")), 0, 2);
        } else if (arg == "--audio-clock") {
            const std::string mode = value("--audio-clock");
            if (mode == "play") {
                options.playPositionClock = true;
            } else if (mode == "write") {
                options.playPositionClock = false;
            } else {
                throw std::invalid_argument("unknown audio clock: " + mode);
            }
        } else if (arg == "--anime") {
            const std::string mode = value("--anime");
            if (mode == "off") {
                options.anime = false;
            } else if (mode == "on") {
                options.anime = true;
            } else {
                throw std::invalid_argument("unknown anime mode: " + mode);
            }
        } else if (arg == "--word") {
            const std::string mode = value("--word");
            if (mode == "off") {
                options.wordMode = 0;
            } else if (mode == "normal") {
                options.wordMode = 1;
            } else if (mode == "hq" || mode == "hi" || mode == "high") {
                options.wordMode = 2;
            } else {
                throw std::invalid_argument("unknown word mode: " + mode);
            }
        } else if (arg == "--renderer") {
            const std::string mode = value("--renderer");
            if (mode == "gl" || mode == "opengl") {
                options.useOpenGl = true;
            } else if (mode == "sdl") {
                options.useOpenGl = false;
            } else {
                throw std::runtime_error("unknown renderer: " + mode);
            }
        } else if (arg == "--scale-filter") {
            options.scaleFilter = value("--scale-filter");
            if (options.scaleFilter != "bilinear" && options.scaleFilter != "fsr1" &&
                options.scaleFilter != "bicubic" && options.scaleFilter != "sharp") {
                throw std::runtime_error("unknown scale filter: " + options.scaleFilter);
            }
            options.scaleFilterProvided = true;
        } else if (arg == "--window-size") {
            const std::string size = value("--window-size");
            const std::size_t sep = size.find_first_of("xX");
            if (sep == std::string::npos) {
                throw std::runtime_error("--window-size expects <W>x<H>");
            }
            const int width = std::stoi(size.substr(0, sep));
            const int height = std::stoi(size.substr(sep + 1));
            if (width <= 0 || height <= 0) {
                throw std::runtime_error("--window-size expects positive dimensions");
            }
            options.windowWidth = width;
            options.windowHeight = height;
        } else if (arg == "--scale-bench") {
            options.scaleBenchFrames = std::stoi(value("--scale-bench"));
            if (options.scaleBenchFrames <= 0) {
                throw std::runtime_error("--scale-bench expects a positive frame count");
            }
        } else if (arg == "--screenshot") {
            options.screenshot = value("--screenshot");
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            std::exit(0);
        } else {
            throw std::runtime_error("unknown option: " + arg);
        }
    }
    options.clefLevel = std::clamp(options.clefLevel, 0, 6);
    options.reorderMs = std::clamp(options.reorderMs, 0.0, 100.0);
    if (options.loopAProvided != options.loopBProvided) {
        throw std::invalid_argument("--loop-a and --loop-b must be used together");
    }
    if (options.loopAProvided && !(options.loopB > options.loopA)) {
        throw std::invalid_argument("--loop-b must be greater than --loop-a");
    }
    if (options.maxLoops < 0) {
        throw std::invalid_argument("--max-loops must be non-negative");
    }
    if (options.maxLoops > 0 && !options.loopAProvided) {
        throw std::invalid_argument("--max-loops requires --loop-a and --loop-b");
    }
    if (options.captureScript.empty() != options.captureVideo.empty()) {
        throw std::invalid_argument("--capture-script and --capture-video must be used together");
    }
    if (options.timing == Options::TimingProfile::Precise) {
        if (!options.heartbeatProvided) {
            options.heartbeat = sr::game::HeartbeatMode::Smooth30;
        }
        if (!options.clockProvided) {
            options.clockMode = sr::game::ClockMode::Precise;
        }
        if (!options.visualProvided) {
            options.visualMode = Options::VisualMode::Refresh;
        }
    } else {
        if (!options.heartbeatProvided) {
            options.heartbeat = sr::game::HeartbeatMode::Legacy5;
        }
        if (!options.clockProvided) {
            options.clockMode = sr::game::ClockMode::Original;
        }
        if (!options.visualProvided) {
            options.visualMode = Options::VisualMode::Smooth30;
        }
    }
    if (options.preciseInputPollProvided && options.preciseInputPoll &&
        options.clockMode != sr::game::ClockMode::Precise) {
        throw std::invalid_argument(
            "--precise-input-poll requires --clock precise");
    }
    for (const auto* item : {&options.judgePerfectMs, &options.judgeGreatMs,
                             &options.judgeGoodMs}) {
        if (item->has_value() && !(**item > 0.0)) {
            throw std::invalid_argument("judge grade window must be > 0 ms");
        }
    }
    if (options.judgeScanPadMs.has_value() && *options.judgeScanPadMs < 0.0) {
        throw std::invalid_argument("--judge-scan-pad-ms must be >= 0");
    }
    // Precise mode defaults to startup phase lock after clean-host validation.
    // Original-clock mode stays free-running unless explicitly locked with
    // --start-phase-ms / --lock-start-phase to preserve retail behavior.
    if (!options.startPhaseLockProvided &&
        options.clockMode == sr::game::ClockMode::Precise) {
        options.startPhaseLock = true;
    }
    return options;
}

#ifdef _WIN32
struct PreciseInputEvent {
    int lane = -1;
    long long qpc = 0;
    bool down = false;
};

// Test-only high-rate key timestamp source for the precise clock. A dedicated
// high-priority thread polls the OS async key state at ~1 kHz and stamps the
// transition with QPC, independent of the 60 Hz SDL event pump. The main loop
// later maps that QPC to audio words using the latest audio anchor.
class PreciseInputPoller {
public:
    ~PreciseInputPoller() { stop(); }

    bool start(std::string& error) {
        if (started_) {
            return true;
        }
        error.clear();
        running_.store(true, std::memory_order_release);
        try {
            thread_ = std::thread(&PreciseInputPoller::loop, this);
        } catch (const std::exception& e) {
            running_.store(false, std::memory_order_release);
            error = std::string("cannot start precise input poller: ") + e.what();
            return false;
        }
        started_ = true;
        return true;
    }

    void stop() {
        if (!started_) {
            return;
        }
        running_.store(false, std::memory_order_release);
        if (thread_.joinable()) {
            thread_.join();
        }
        started_ = false;
    }

    void drain(std::vector<PreciseInputEvent>& out) {
        std::lock_guard<std::mutex> lock(mutex_);
        out.insert(out.end(), queue_.begin(), queue_.end());
        queue_.clear();
    }

private:
    static long long qpcNow() {
        LARGE_INTEGER value{};
        QueryPerformanceCounter(&value);
        return static_cast<long long>(value.QuadPart);
    }

    void loop() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        timeBeginPeriod(1);
        // Lane order matches Injector/kKeyChars and laneForScancode.
        static constexpr int kVks[30] = {
            'A', 'S', 'D', 'F', 'J', 'K', 'L', VK_OEM_1, 'G', 'H',
            'Q', 'W', 'E', 'R', 'U', 'I', 'O', 'P', 'T', 'Y',
            'Z', 'X', 'C', 'V', 'M', VK_OEM_COMMA, VK_OEM_PERIOD,
            VK_OEM_2, 'B', 'N',
        };
        std::array<bool, 30> down{};
        while (running_.load(std::memory_order_acquire)) {
            const long long qpc = qpcNow();
            std::array<PreciseInputEvent, 30> batch{};
            int count = 0;
            for (int lane = 0; lane < 30; ++lane) {
                const bool now =
                    (GetAsyncKeyState(kVks[lane]) & 0x8000) != 0;
                if (now != down[static_cast<std::size_t>(lane)]) {
                    down[static_cast<std::size_t>(lane)] = now;
                    batch[static_cast<std::size_t>(count++)] =
                        PreciseInputEvent{lane, qpc, now};
                }
            }
            if (count > 0) {
                std::lock_guard<std::mutex> lock(mutex_);
                for (int i = 0; i < count; ++i) {
                    queue_.push_back(batch[static_cast<std::size_t>(i)]);
                }
            }
            Sleep(1);
        }
        timeEndPeriod(1);
    }

    std::thread thread_;
    std::atomic<bool> running_{false};
    bool started_ = false;
    std::mutex mutex_;
    std::vector<PreciseInputEvent> queue_;
};
#endif

int laneForScancode(SDL_Scancode code) {
    switch (code) {
    case SDL_SCANCODE_A: return 0;
    case SDL_SCANCODE_S: return 1;
    case SDL_SCANCODE_D: return 2;
    case SDL_SCANCODE_F: return 3;
    case SDL_SCANCODE_G: return 8;
    case SDL_SCANCODE_H: return 9;
    case SDL_SCANCODE_J: return 4;
    case SDL_SCANCODE_K: return 5;
    case SDL_SCANCODE_L: return 6;
    case SDL_SCANCODE_SEMICOLON: return 7;
    case SDL_SCANCODE_Q: return 10;
    case SDL_SCANCODE_W: return 11;
    case SDL_SCANCODE_E: return 12;
    case SDL_SCANCODE_R: return 13;
    case SDL_SCANCODE_T: return 18;
    case SDL_SCANCODE_Y: return 19;
    case SDL_SCANCODE_U: return 14;
    case SDL_SCANCODE_I: return 15;
    case SDL_SCANCODE_O: return 16;
    case SDL_SCANCODE_P: return 17;
    case SDL_SCANCODE_Z: return 20;
    case SDL_SCANCODE_X: return 21;
    case SDL_SCANCODE_C: return 22;
    case SDL_SCANCODE_V: return 23;
    case SDL_SCANCODE_B: return 28;
    case SDL_SCANCODE_N: return 29;
    case SDL_SCANCODE_M: return 24;
    case SDL_SCANCODE_COMMA: return 25;
    case SDL_SCANCODE_PERIOD: return 26;
    case SDL_SCANCODE_SLASH: return 27;
    default: return -1;
    }
}

// Maps a fixture DIK to the SDL key event the interactive reader consumes.
bool fixtureKey(int dik, SDL_Keycode& sym, SDL_Scancode& scancode) {
    switch (dik) {
    case 0x01: sym = SDLK_ESCAPE; scancode = SDL_SCANCODE_ESCAPE; return true;
    case 0x1C: sym = SDLK_RETURN; scancode = SDL_SCANCODE_RETURN; return true;
    case 0x39: sym = SDLK_SPACE; scancode = SDL_SCANCODE_SPACE; return true;
    case 0x15: sym = SDLK_y; scancode = SDL_SCANCODE_Y; return true;
    case 0x31: sym = SDLK_n; scancode = SDL_SCANCODE_N; return true;
    case 0x1E: sym = SDLK_a; scancode = SDL_SCANCODE_A; return true;
    case 0x1F: sym = SDLK_s; scancode = SDL_SCANCODE_S; return true;
    case 0x20: sym = SDLK_d; scancode = SDL_SCANCODE_D; return true;
    case 0x21: sym = SDLK_f; scancode = SDL_SCANCODE_F; return true;
    case 0x22: sym = SDLK_g; scancode = SDL_SCANCODE_G; return true;
    case 0x23: sym = SDLK_h; scancode = SDL_SCANCODE_H; return true;
    case 0x24: sym = SDLK_j; scancode = SDL_SCANCODE_J; return true;
    case 0x25: sym = SDLK_k; scancode = SDL_SCANCODE_K; return true;
    case 0x26: sym = SDLK_l; scancode = SDL_SCANCODE_L; return true;
    case 0x27: sym = SDLK_SEMICOLON; scancode = SDL_SCANCODE_SEMICOLON; return true;
    case 0x10: sym = SDLK_q; scancode = SDL_SCANCODE_Q; return true;
    case 0x11: sym = SDLK_w; scancode = SDL_SCANCODE_W; return true;
    case 0x12: sym = SDLK_e; scancode = SDL_SCANCODE_E; return true;
    case 0x13: sym = SDLK_r; scancode = SDL_SCANCODE_R; return true;
    case 0x14: sym = SDLK_t; scancode = SDL_SCANCODE_T; return true;
    case 0x16: sym = SDLK_u; scancode = SDL_SCANCODE_U; return true;
    case 0x17: sym = SDLK_i; scancode = SDL_SCANCODE_I; return true;
    case 0x18: sym = SDLK_o; scancode = SDL_SCANCODE_O; return true;
    case 0x19: sym = SDLK_p; scancode = SDL_SCANCODE_P; return true;
    case 0x2C: sym = SDLK_z; scancode = SDL_SCANCODE_Z; return true;
    case 0x2D: sym = SDLK_x; scancode = SDL_SCANCODE_X; return true;
    case 0x2E: sym = SDLK_c; scancode = SDL_SCANCODE_C; return true;
    case 0x2F: sym = SDLK_v; scancode = SDL_SCANCODE_V; return true;
    case 0x30: sym = SDLK_b; scancode = SDL_SCANCODE_B; return true;
    case 0x32: sym = SDLK_m; scancode = SDL_SCANCODE_M; return true;
    case 0x33: sym = SDLK_COMMA; scancode = SDL_SCANCODE_COMMA; return true;
    case 0x34: sym = SDLK_PERIOD; scancode = SDL_SCANCODE_PERIOD; return true;
    case 0x35: sym = SDLK_SLASH; scancode = SDL_SCANCODE_SLASH; return true;
    default: return false;
    }
}

std::filesystem::path findLyricFont(const std::filesystem::path& requested) {
    if (!requested.empty()) {
        return requested;
    }
#ifdef _WIN32
    // Trace (SR.exe 0x48217B) shows the lyrics are GDI TextOutW with
    // "Microsoft YaHei", lfHeight=72, charset=134, quality=4 (ANTIALIASED),
    // drawn into a 1920x1080 scratch and scaled down. Prefer YaHei; SimHei is
    // only a fallback and its glyphs differ.
    const std::filesystem::path candidates[] = {
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/simhei.ttf",
        "C:/Windows/Fonts/simsun.ttc",
    };
#else
    const std::filesystem::path candidates[] = {
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc",
    };
#endif
    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

void triggerClef(sr::game::ClefAnimation& clef, sr::game::Grade grade) {
    switch (grade) {
    case sr::game::Grade::Perfect:
        clef.trigger(sr::game::ClefTrigger::Perfect);
        break;
    case sr::game::Grade::Great:
        clef.trigger(sr::game::ClefTrigger::Great);
        break;
    case sr::game::Grade::Good:
    case sr::game::Grade::Miss:
        clef.trigger(sr::game::ClefTrigger::Miss);
        break;
    }
}

void drawLyrics(sr::app::AppSession& session, sr::render::Canvas& canvas,
                const sr::format::SongPackage& song, const sr::ui::UiPack& ui,
                double timeSeconds, const std::string& language, int wordMode,
                float fontSize, float topOffset) {
    if (wordMode == 0 || song.lyrics.empty()) {
        return;
    }
    std::string lang = language;
    std::transform(lang.begin(), lang.end(), lang.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    auto it = song.lyrics.find(lang);
    if (it == song.lyrics.end()) {
        it = song.lyrics.begin();
    }
    const auto tick = static_cast<std::int64_t>(std::llround(timeSeconds * song.tickRate));
    const sr::format::LyricLine* current = nullptr;
    for (const auto& line : it->second) {
        if (line.tick <= tick) {
            current = &line;
        } else {
            break;
        }
    }
    if (current == nullptr || current->text.empty()) {
        return;
    }
    const int size = std::max(1, static_cast<int>(std::lround(fontSize)));
    int width = 0;
    int height = 0;
    if (!session.text().measure(current->text, size, &width, &height)) {
        return;
    }
    const int x = ui.wordPanel.x + (ui.wordPanel.w - width) / 2;
    const int y = ui.wordPanel.y + static_cast<int>(std::lround(topOffset));
    const SDL_Color shadow{0, 0, 0, 230};
    const SDL_Color white{255, 255, 255, 255};
    const int offsets[8][2] = {
        {-1, 0}, {1, 0}, {0, -1}, {0, 1},
        {-2, 0}, {2, 0}, {0, -2}, {0, 2},
    };
    for (const auto& offset : offsets) {
        session.text().draw(canvas, current->text, size, shadow,
                            x + offset[0], y + offset[1]);
    }
    session.text().draw(canvas, current->text, size, white, x, y);
}

void drawContinueFallback(sr::app::AppSession& session, sr::render::Canvas& canvas,
                          const sr::ui::UiPack& ui,
                          const sr::render::ReaderView& view) {
    if (!view.overlayVisible || view.overlayFrame < 0) {
        return;
    }
    const SDL_Color outline{12, 16, 26, 220};
    const SDL_Color white{255, 255, 255, 255};
    const auto drawCentered = [&](const sr::ui::Rect& rect, const std::string& text,
                                  int size) {
        int width = 0;
        int height = 0;
        if (!session.text().measure(text, size, &width, &height)) {
            return;
        }
        const int x = rect.x + (rect.w - width) / 2;
        const int y = rect.y + (rect.h - height) / 2;
        session.text().drawOutlined(canvas, text, size, white, outline, 3, x, y);
    };
    if (ui.sprites.find("continue_count") == ui.sprites.end()) {
        if (view.overlayFrame == 0) {
            drawCentered(ui.continueCount, "CONTINUE", 72);
        } else if (view.overlayFrame == 11) {
            drawCentered(ui.continueCount, "GAME OVER", 72);
        } else {
            const char digit = static_cast<char>('9' - (view.overlayFrame - 1));
            const std::string text(1, digit);
            drawCentered(ui.continueCount, text, 150);
        }
    }
    if (ui.sprites.find("continue_info") == ui.sprites.end()) {
        drawCentered(ui.continueInfo, "(Y/N)", 120);
    }
}

const char* clockModeName(sr::game::ClockMode mode) {
    return mode == sr::game::ClockMode::Precise ? "precise" : "original";
}

const char* heartbeatName(sr::game::HeartbeatMode mode) {
    switch (mode) {
    case sr::game::HeartbeatMode::Legacy5: return "legacy5";
    case sr::game::HeartbeatMode::Legacy10: return "legacy10";
    case sr::game::HeartbeatMode::Smooth30: return "smooth30";
    case sr::game::HeartbeatMode::Render30: return "render30";
    }
    return "?";
}

} // namespace

int sr::app::runReaderApp(int argc, char** argv,
                          std::unique_ptr<AppSession>* sessionSlot) {
    try {
        Options options = parseOptions(argc, argv);
        const bool captureMode = !options.captureScript.empty();
        CaptureScript capture;
        if (captureMode) {
            capture = loadCaptureScript(options.captureScript);
            options.noAudio = true;
            options.play = true;
            options.introSeconds = 0.0;
            options.noImgui = false;
            options.scaleBenchFrames = 0;
            options.frameCapHz = 0;
            options.fixed60 = true;
            options.windowWidth = 1280;
            options.windowHeight = 720;
        }
        // True only when the continuous app already owns a menu window; used
        // to arm the exit Windmill transition back to Song Select.
        const bool launchedFromMenu = sessionSlot != nullptr && *sessionSlot != nullptr;
        const sr::app::UserConfig userConfig = sr::app::loadUserConfig();

        if (!options.inputOffsetProvided) {
            options.inputOffsetMs = userConfig.inputOffsetMs;
        }
        if (!options.difficultyProvided) {
            options.difficulty = userConfig.difficulty;
        }
        if (!options.uiProvided && !userConfig.uiPack.empty()) {
            const std::filesystem::path configuredUi = userConfig.uiPack;
            options.ui = configuredUi.has_parent_path()
                             ? configuredUi
                             : std::filesystem::path("assets/ui") / configuredUi;
        }

        double savedInputOffsetMs = options.inputOffsetMs;
        if (savedInputOffsetMs != 0.0) {
            std::cout << "input offset: " << savedInputOffsetMs << " ms" << std::endl;
        }

        const bool fixtureMode = !options.fixtureFrames.empty();
        std::vector<sr::fixture::Frame> fixtureFrames;
        std::vector<sr::fixture::Input> fixtureInputs;
        if (fixtureMode) {
            // Headless replay has no drawable surface or audio device.
            options.useOpenGl = false;
            fixtureFrames = sr::fixture::loadFrames(options.fixtureFrames);
            if (!options.fixtureInputs.empty()) {
                fixtureInputs = sr::fixture::loadInputs(options.fixtureInputs);
            }
            std::cout << "fixture: " << fixtureFrames.size() << " frames, "
                      << fixtureInputs.size() << " inputs" << std::endl;
        }

        const sr::format::SongPackage song =
            sr::format::loadSongPackage(options.song, options.language);
        // Local packages may only ship a hard chart. Normal/Easy are then
        // derived from it by the original lane-collapse/Auto rules, so a
        // missing normal/easy CSV is still an available difficulty whenever
        // the hard chart exists. Explicit CLI --difficulty keeps its request.
        const auto chartAvailable = [&song](sr::Difficulty difficulty) {
            const auto it = song.charts.find(sr::difficultyName(difficulty));
            if (it != song.charts.end() && !it->second.empty()) {
                return true;
            }
            if (difficulty != sr::Difficulty::Hard) {
                const auto hard = song.charts.find("hard");
                return hard != song.charts.end() && !hard->second.empty();
            }
            return false;
        };
        if (!options.difficultyProvided && !chartAvailable(options.difficulty)) {
            for (const auto candidate :
                 {sr::Difficulty::Hard, sr::Difficulty::Normal, sr::Difficulty::Easy}) {
                if (chartAvailable(candidate)) {
                    options.difficulty = candidate;
                    break;
                }
            }
        }
        sr::ui::UiPack uiPack = sr::ui::loadUiPack(options.ui);
        {
            // layout.json (neutral geometry) is optional; ui.json stays the fallback.
            std::string layoutError;
            const bool applied =
                !options.noLayout && sr::ui::applyLayoutIfPresent(uiPack, &layoutError);
            if (applied) {
                std::cout << "layout: layout.json (" << uiPack.layoutWidgets
                          << " widgets, id " << uiPack.layoutId << ")" << std::endl;
            } else if (!layoutError.empty()) {
                std::cerr << "warning: layout.json ignored: " << layoutError << std::endl;
            } else {
                std::cout << "layout: ui.json" << std::endl;
            }
        }
        const bool benchmarkMode = options.scaleBenchFrames > 0;
        const bool screenshotMode = !options.screenshot.empty() || benchmarkMode;
        const bool calibrateMode = options.calibrate;
        // The opening curtain pre-roll only runs when starting the song from the
        // very beginning in interactive mode. Everything that starts the clock
        // (audio init, intro countdown) keys off this single decision.
        const bool introWillRun = !fixtureMode && !screenshotMode && !calibrateMode &&
                                  options.introSeconds > 0.0 && options.time <= 0.0;
        if (introWillRun) {
            std::cout << "intro: " << options.introSeconds << " s pre-roll" << std::endl;
        }
        float musicVolume = options.musicVolumeProvided ? options.musicVolume
                                                        : userConfig.musicVolume;
        float sampleVolume = options.sampleVolumeProvided ? options.sampleVolume
                                                          : userConfig.sampleVolume;

        sr::audio::AudioClock audio;
        bool audioReady = false;
        bool calibrationAudioReady = false;
        if (calibrateMode) {
            std::string error;
            try {
                audio.loadSilence(30.0, 48000, 2, &error);
                const auto clickDir =
                    std::filesystem::current_path() / "data" / "songs" / "demo" / "samples";
                audio.loadSamples(clickDir, &error);
                calibrationAudioReady = audio.startDevice(&error);
                if (calibrationAudioReady) {
                    audio.play();
                    std::cout << "calibration audio: 120 BPM, " << audio.sampleCount()
                              << " samples" << std::endl;
                }
            } catch (const std::exception& e) {
                error = e.what();
            }
            if (!calibrationAudioReady) {
                std::cerr << "calibration audio disabled: " << error << "\n";
            }
        } else if (!fixtureMode && !screenshotMode && !options.noAudio &&
                   !song.audioFile.empty()) {
            std::string error;
            try {
                const auto audioPath = sr::format::resolveInside(song.root, song.audioFile);
                if (audio.load(audioPath, &error)) {
                    const auto samplesPath = sr::format::resolveInside(
                        song.root, song.samplesDir.empty() ? "samples" : song.samplesDir);
                    audio.loadSamples(samplesPath, &error);
                    audioReady = audio.startDevice(&error);
                }
            } catch (const std::exception& e) {
                error = e.what();
            }
            if (audioReady) {
                audio.seekSeconds(options.time);
                // With a pre-roll the music must not start until the curtain is
                // open, otherwise the first second plays twice.
                if (options.play && !introWillRun) {
                    audio.play();
                }
                std::cout << "audio: " << song.audioFile << " (" << audio.sampleRate()
                          << " Hz, " << audio.durationSeconds() << " s, "
                          << audio.sampleCount() << " samples)" << std::endl;
            } else {
                std::cerr << "audio disabled: " << error << "\n";
            }
        }

        if (options.fixed60) {
            std::cout << "fixed60: enabled (60Hz frame pacing)" << std::endl;
        }
        if (options.musicTiming == Options::MusicTiming::Timer) {
            std::cout << "music timing: timer (0x45187E timer-ms clock)"
                      << std::endl;
        }

        AppSession* session = nullptr;
        std::unique_ptr<AppSession> ownedSession;
        if (fixtureMode) {
            if (sessionSlot != nullptr && *sessionSlot != nullptr) {
                (*sessionSlot)->logScene("reader");
            }
            std::cout << "renderer: headless fixture" << std::endl;
        } else {
            if (sessionSlot != nullptr) {
                if (*sessionSlot == nullptr) {
                    *sessionSlot = std::make_unique<AppSession>(
                        options.useOpenGl ? AppSession::Backend::Gl
                                          : AppSession::Backend::Sdl,
                        "Symphonic Rain Trainer", options.windowWidth,
                        options.windowHeight);
                }
                session = sessionSlot->get();
            } else {
                ownedSession = std::make_unique<AppSession>(
                    options.useOpenGl ? AppSession::Backend::Gl
                                      : AppSession::Backend::Sdl,
                    "Symphonic Rain Trainer", options.windowWidth,
                    options.windowHeight);
                session = ownedSession.get();
            }
            session->setTitle("Symphonic Rain Trainer");
            session->setCursorVisible(true);
            options.useOpenGl = session->isOpenGl();
            if (options.scaleFilterProvided) {
                session->setScaleFilter(options.scaleFilter == "fsr1"
                                            ? sr::render::ScaleFilter::Fsr1
                                        : options.scaleFilter == "bicubic"
                                            ? sr::render::ScaleFilter::Bicubic
                                        : options.scaleFilter == "sharp"
                                            ? sr::render::ScaleFilter::Sharp
                                            : sr::render::ScaleFilter::Bilinear);
            }
            if (options.scaleBenchFrames > 0 && !options.scaleFilterProvided) {
                options.scaleFilter = "bilinear";
            }
            session->setSwapInterval(
                (options.frameCapHz > 0 || options.scaleBenchFrames > 0 || captureMode)
                    ? 0
                    : 1);
            // Menu already restored the shared window; direct Reader launches
            // apply the persisted Display Size option too (not for captures).
            if (!screenshotMode && !captureMode) {
                session->setWindowMode(userConfig.windowMode);
            }
            if (captureMode) {
                SDL_HideWindow(session->window());
            }
            if (options.frameCapHz > 0) {
                std::cout << "frame cap: " << options.frameCapHz << " Hz" << std::endl;
            }
            std::cout << "renderer: " << (options.useOpenGl ? "OpenGL 3.3" : "SDL")
                      << std::endl;
            session->logScene("reader");
            if (!options.font.empty() && std::filesystem::exists(options.font)) {
                session->text().setFontPath(options.font.string());
            }
        }
        SDL_Renderer* renderer = session != nullptr ? session->renderer() : nullptr;

        // Original Free Play FadeMask transitions (SR.exe 0x433010 / 0x4150F0):
        // entry uses FadeMask07 Swirl from black; exit uses FadeMask14 Windmill
        // from the last Reader frame while the next Song Select is revealed.
        // Headless fixture / screenshot / calibration paths stay deterministic.
        const bool fullScreenMaskEnabled =
            session != nullptr && !fixtureMode && !screenshotMode && !calibrateMode &&
            !captureMode;
        const std::filesystem::path fadeSwirlPath =
            fullScreenMaskEnabled ? uiSpritePath(uiPack, "fade_swirl")
                                  : std::filesystem::path{};
        const std::filesystem::path fadeWindmillPath =
            fullScreenMaskEnabled ? uiSpritePath(uiPack, "fade_windmill")
                                  : std::filesystem::path{};
        const bool exitMaskAllowed =
            fullScreenMaskEnabled && launchedFromMenu && !fadeWindmillPath.empty();

        const sr::render::Backend textureBackend =
            fixtureMode ? sr::render::Backend::Headless
                        : (session->isOpenGl() ? sr::render::Backend::Gl
                                               : sr::render::Backend::Sdl);
        sr::render::TextureCache textures(textureBackend, renderer);
        sr::render::HeadlessCanvas headlessCanvas;
        std::optional<sr::render::PixelCanvas> pixelCanvas;
        const bool pixelDumpEnabled = fixtureMode && !options.pixelDump.empty();
        std::vector<int> pixelIndicesList;
        if (pixelDumpEnabled) {
            std::filesystem::create_directories(options.pixelDump);
            if (!options.pixelIndices.empty()) {
                const char* p = options.pixelIndices.c_str();
                while (*p != '\0') {
                    while (*p == ' ' || *p == ',' || *p == ';') {
                        ++p;
                    }
                    if (*p == '\0') {
                        break;
                    }
                    char* end = nullptr;
                    const long v = std::strtol(p, &end, 10);
                    if (end == p) {
                        break;
                    }
                    pixelIndicesList.push_back(static_cast<int>(v));
                    p = end;
                }
            }
            pixelCanvas.emplace(sr::ui::kCanvasWidth, sr::ui::kCanvasHeight);
        }
        std::ofstream pixelTrace;
        if (pixelDumpEnabled) {
            pixelTrace.open(options.pixelDump / "pixel_trace.csv",
                            std::ios::binary | std::ios::trunc);
            if (pixelTrace) {
                pixelTrace << "index,file,phase,overlay_visible,overlay_frame,"
                              "caption_mode,caption_frame,lamp_visible,time_ms,"
                              "visual_time_ms,score,gauge,clef_level,clef_counter,"
                              "difficulty,language,anime\n";
            }
        }
        sr::render::Canvas& canvas =
            fixtureMode ? static_cast<sr::render::Canvas&>(headlessCanvas)
                        : session->canvas();
        sr::render::ReaderView view;
        view.song = &song;
        view.ui = &uiPack;
        view.textures = &textures;

        // Same-named packs exist across asset roots (e.g. an imported
        // assets/ui/original and a stale build/ui/original). Keep one entry
        // per name, preferring the currently loaded pack, then the earlier
        // base (assets/ui before build/ui before local/ui).
        std::vector<std::pair<std::string, std::filesystem::path>> uiPacks;
        std::vector<std::filesystem::path> skippedUiPacks;
        for (const auto& base : {std::filesystem::path("assets/ui"),
                                 std::filesystem::path("build/ui"),
                                 std::filesystem::path("local/ui")}) {
            if (!std::filesystem::exists(base)) {
                continue;
            }
            std::vector<std::filesystem::directory_entry> entries;
            for (const auto& entry : std::filesystem::directory_iterator(base)) {
                entries.push_back(entry);
            }
            std::sort(entries.begin(), entries.end(),
                      [](const auto& a, const auto& b) {
                          return a.path().filename().string() <
                                 b.path().filename().string();
                      });
            for (const auto& entry : entries) {
                if (!entry.is_directory() ||
                    !std::filesystem::exists(entry.path() / "ui.json")) {
                    continue;
                }
                const std::string name = entry.path().filename().string();
                auto existing = std::find_if(
                    uiPacks.begin(), uiPacks.end(),
                    [&](const auto& pack) { return pack.first == name; });
                if (existing == uiPacks.end()) {
                    uiPacks.emplace_back(name, entry.path());
                } else if (entry.path() == uiPack.root &&
                           existing->second != uiPack.root) {
                    skippedUiPacks.push_back(existing->second);
                    existing->second = entry.path();
                } else {
                    skippedUiPacks.push_back(entry.path());
                }
            }
        }
        for (const auto& skipped : skippedUiPacks) {
            std::cerr << "skipping duplicate UI pack: " << skipped.string()
                      << "\n";
        }
        if (uiPacks.empty()) {
            uiPacks.emplace_back(uiPack.name, uiPack.root);
        }
        view.backgroundPath = options.background;
        view.timeSeconds = options.time;
        view.visualTimeSeconds = options.time;
        view.difficulty = options.difficulty;
        view.anime = options.anime;
        view.randomBackgroundSeed =
            (fixtureMode || screenshotMode || calibrateMode || captureMode)
                ? 0u
                : std::random_device{}();
        view.mouthUnitMs = options.mouthUnitMs;
        view.mouthStartOffsetMs = options.mouthStartOffsetMs;
        view.bganimFrameMs = options.bganimFrameMs;
        view.bganimFadeSeconds = options.bganimFadeMs / 1000.0;
        view.introSeconds = options.introSeconds;
        view.language = options.language;
        view.wordMode = options.wordMode;
        view.showNotes = options.showNotes;
        view.drawScore = options.drawScore;
        view.score = options.score;
        view.gauge = options.gauge;

        // Eagerly warm all BGA and character textures before Play. The retail
        // Anime_xx.txt declares every BGPIC/BGANIM/ECHAR image in [Load], so
        // timed [Perform] cues only switch references. Loading lazily inside
        // drawBackground() makes the first use of each background decode a
        // PNG and upload a 1280x720 texture on the render thread, which misses
        // a vsync at nearly every bgpic cue (see D-2026-12-25-01/02 analysis).
        if (!fixtureMode && !screenshotMode && !calibrateMode &&
            options.preloadBga) {
            const auto preloadStart = std::chrono::steady_clock::now();
            std::set<std::string> warmed;
            int bgCount = 0;
            int characterCount = 0;
            const auto warmBackground = [&](const std::filesystem::path& path) {
                if (path.empty()) {
                    return;
                }
                const std::string key = "bg:" + path.generic_string();
                if (!warmed.insert(key).second) {
                    return;
                }
                if (textures.get(path) != nullptr) {
                    ++bgCount;
                }
            };
            const auto cueBackgroundPath =
                [&](const sr::format::AnimeCue& cue) -> std::filesystem::path {
                if (cue.group >= 0) {
                    return {};
                }
                if (cue.image.empty()) {
                    return {};
                }
                try {
                    std::filesystem::path path =
                        sr::format::resolveInside(song.root, cue.image);
                    if (!std::filesystem::exists(path)) {
                        path = song.root / "bg" / cue.image;
                    }
                    return path;
                } catch (const std::exception&) {
                    return {};
                }
            };
            if (!song.backgroundBase.empty()) {
                try {
                    warmBackground(sr::format::resolveInside(
                        song.root, song.backgroundBase));
                } catch (const std::exception&) {
                }
            }
            for (const auto& cue : song.anime) {
                if (cue.group >= 0) {
                    const auto group = std::find_if(
                        song.backgroundGroups.begin(),
                        song.backgroundGroups.end(),
                        [&](const sr::format::BackgroundFrameGroup& item) {
                            return item.id == cue.group;
                        });
                    if (group != song.backgroundGroups.end()) {
                        for (const auto& image : group->images) {
                            warmBackground(song.root / "bg" / image);
                        }
                    }
                } else {
                    warmBackground(cueBackgroundPath(cue));
                }
            }
            for (const auto& group : song.backgroundGroups) {
                for (const auto& image : group.images) {
                    warmBackground(song.root / "bg" / image);
                }
            }
            for (const auto& image : song.randomBackground.images) {
                warmBackground(song.root / "bg" / image);
            }
            for (const auto& mouth : song.mouths) {
                if (mouth.file.empty()) {
                    continue;
                }
                const std::filesystem::path path = song.root / mouth.file;
                const std::string key = "char:" + path.generic_string();
                if (!warmed.insert(key).second) {
                    continue;
                }
                if (textures.get(path, false, false, false, true) != nullptr) {
                    ++characterCount;
                }
            }
            const double preloadMs =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - preloadStart)
                    .count();
            std::cout << "preload: bga=" << bgCount
                      << " random_bg=" << song.randomBackground.images.size()
                      << " character=" << characterCount << " in "
                      << static_cast<int>(std::lround(preloadMs)) << " ms"
                      << std::endl;
        }

        sr::game::ClefAnimation clef;
        clef.setLevel(options.clefLevel);

        sr::game::RhythmJudge judge;
        const auto applyJudgeWindowOptions = [&]() {
            if (!options.judgePerfectMs && !options.judgeGreatMs &&
                !options.judgeGoodMs && !options.judgeScanPadMs) {
                return;
            }
            const auto toWords = [&](double ms) {
                return static_cast<std::int64_t>(
                    std::llround(ms * static_cast<double>(song.tickRate) / 1000.0));
            };
            const std::int64_t perfect =
                options.judgePerfectMs ? toWords(*options.judgePerfectMs) : 1176;
            const std::int64_t great =
                options.judgeGreatMs ? toWords(*options.judgeGreatMs) : 4704;
            const std::int64_t good =
                options.judgeGoodMs ? toWords(*options.judgeGoodMs) : 9408;
            const std::int64_t pad =
                options.judgeScanPadMs ? toWords(*options.judgeScanPadMs) : 0;
            if (!(perfect > 0 && great >= perfect && good >= great && pad >= 0)) {
                throw std::invalid_argument(
                    "judge windows must satisfy 0 < perfect <= great <= good and scan pad >= 0");
            }
            judge.setWindowConfig(perfect, great, good, pad);
        };
        if (!screenshotMode && !calibrateMode) {
            judge.load(song, options.difficulty);
            applyJudgeWindowOptions();
            if (options.judgePerfectMs || options.judgeGreatMs ||
                options.judgeGoodMs || options.judgeScanPadMs) {
                std::cout << "judge: perfect_ms="
                          << (options.judgePerfectMs ? *options.judgePerfectMs : 13.333333)
                          << " great_ms="
                          << (options.judgeGreatMs ? *options.judgeGreatMs : 53.333333)
                          << " good_ms="
                          << (options.judgeGoodMs ? *options.judgeGoodMs : 106.666667)
                          << " scan_pad_ms="
                          << (options.judgeScanPadMs ? *options.judgeScanPadMs : 0.0)
                          << std::endl;
            }
            if (options.autoFree == 1) {
                judge.setAllAuto(true);
            }
            judge.setInitial(options.score, options.gauge);
            const auto startTick = audioReady
                ? audio.positionTicks(static_cast<int>(song.tickRate))
                : static_cast<std::int64_t>(
                      std::llround(options.time * static_cast<double>(song.tickRate)));
            judge.skipBefore(startTick);
            view.score = judge.score();
            view.gauge = judge.gauge();
            view.noteTimers.assign(song.notes.size(), 1);
        }

        // Test-only streaming judge trace: each judgement row is flushed as
        // soon as it is produced, so short prefix sweeps can inspect per-note
        // offsets without playing the whole song.
        std::ofstream liveJudgeOut;
        std::size_t liveJudgeWritten = 0;
        if (!screenshotMode && !calibrateMode && !options.liveJudgeTrace.empty()) {
            liveJudgeOut.open(options.liveJudgeTrace, std::ios::binary | std::ios::trunc);
            if (liveJudgeOut) {
                liveJudgeOut << "note_tick,lane,grade,offset_words,auto,lo_words,hi_words,"
                                "event_ts_ms,handle_now_ms,anchor_ms,anchor_words,"
                                "raw_words,handle_qpc\n";
                liveJudgeOut << std::fixed << std::setprecision(3);
                liveJudgeOut.flush();
            } else {
                std::cerr << "cannot open live judge trace: " << options.liveJudgeTrace << "\n";
            }
        }

        std::ofstream phaseOut;
        if (!fixtureMode && !options.phaseTrace.empty()) {
            phaseOut.open(options.phaseTrace, std::ios::binary | std::ios::trunc);
            if (phaseOut) {
                phaseOut << "frame,wall_ms,present_ms,playing,audio_playing,time_ms,audio_seconds,"
                            "audio_words,anchor_words,anchor_ms,anchor_age_ms,delta_ticks,logic_tick,"
                            "frame_raw_words,window_lo_words,window_hi_words,scan,"
                            "judge_lo_words,judge_hi_words,pending,audio_offset_ms,audio_drift_ms\n";
                phaseOut << std::fixed << std::setprecision(3);
                phaseOut.flush();
            } else {
                std::cerr << "cannot open phase trace: " << options.phaseTrace << "\n";
            }
        }

        struct PhaseSample {
            long long frame = 0;
            double wallMs = 0.0;
            double presentMs = 0.0;
            int playing = 0;
            int audioPlaying = 0;
            double timeMs = 0.0;
            double audioSeconds = 0.0;
            std::int64_t audioWords = 0;
            std::int64_t anchorWords = 0;
            double anchorMs = 0.0;
            double anchorAgeMs = 0.0;
            int deltaTicks = 0;
            std::uint64_t logicTick = 0;
            std::int64_t frameRawWords = 0;
            std::int64_t windowLoWords = 0;
            std::int64_t windowHiWords = 0;
            int scan = 0;
            std::int64_t judgeLoWords = 0;
            std::int64_t judgeHiWords = 0;
            std::size_t pending = 0;
        };
        PhaseSample phaseSample;
        bool phaseLockPending = false;
        bool phaseLockApplied = false;
        double phaseLockPlayWall = 0.0;
        double phasePlaySteadyWall = 0.0;
        double phaseLockAnchorMs = 0.0;
        double phaseLockAnchorSeconds = 0.0;
        double phaseLockResetMs = 0.0;
        std::int64_t phaseLockAnchorWords = 0;
        bool phaseDriftStarted = false;
        double phaseDriftRefOffsetMs = 0.0;
        double phaseDriftLastOffsetMs = 0.0;
        double phaseDriftFirstAnchorSeconds = 0.0;
        double phaseDriftLastAnchorSeconds = 0.0;
        double phaseDriftMinMs = 0.0;
        double phaseDriftMaxMs = 0.0;
        double phaseDriftMaxAbsMs = 0.0;
        double phaseDriftLastAnchorSecondsSeen = -1.0;
        double phaseDriftSumX = 0.0;
        double phaseDriftSumY = 0.0;
        double phaseDriftSumXX = 0.0;
        double phaseDriftSumXY = 0.0;
        std::size_t phaseAnchorCount = 0;
        std::array<long long, 4> phaseDeltaHist{};
        double phaseScanWidthSumMs = 0.0;
        double phaseScanWidthMinMs = 0.0;
        double phaseScanWidthMaxMs = 0.0;
        std::size_t phaseScanWidthCount = 0;

        ImFont* lyricFont = nullptr;
        const bool imguiReady = !fixtureMode && !screenshotMode && !options.noImgui;
        if (session != nullptr) {
            session->setImGuiAllowed(!options.noImgui);
        }
        if (imguiReady) {
            if (session == nullptr || !session->ensureImGui()) {
                throw std::runtime_error("ImGui initialization failed");
            }
            lyricFont = session->ensureLyricFont(findLyricFont(options.font));
        }
        (void)lyricFont;
        const bool showDebugPanel = imguiReady && !screenshotMode && !fixtureMode;

        double duration = 10.0;
        for (const auto& note : song.notes) {
            duration = std::max(duration, note.time + 2.0);
        }
        if (audioReady) {
            // The decoded audio stream is the authoritative song clock. If a
            // chart tail is longer than the audio, truncating at audio EOF
            // keeps the stream-end transition reachable instead of retrying
            // playback with a zero-frame cursor forever.
            duration = audio.durationSeconds();
        }

        bool running = true;
        bool exitMaskCapturePending = false;
        bool exitMaskFrameCaptured = false;
        std::vector<std::uint8_t> exitMaskFrameRgba;
        const bool flowEnabled = !screenshotMode && !calibrateMode;
        sr::game::FreePlayConfig flowConfig;
        flowConfig.clock = options.clockMode;
        flowConfig.autoFree = options.autoFree;
        flowConfig.anime = options.anime;
        sr::game::FreePlayFlow flow;
        sr::game::TimelineClock timeline;
        sr::game::HeartbeatClock heartbeat;
        heartbeat.setMode(options.heartbeat);
        heartbeat.setTimerSource(options.timerSource);
        if (options.timerSource == sr::game::TimerSource::Os &&
            (!sr::game::HeartbeatClock::osTimerSupported() ||
             (options.heartbeat != sr::game::HeartbeatMode::Legacy5 &&
              options.heartbeat != sr::game::HeartbeatMode::Legacy10))) {
            std::cerr << "timer source 'os' unavailable for this heartbeat; using sim\n";
            heartbeat.setTimerSource(sr::game::TimerSource::Simulated);
        }
        double fixtureFrameNow = 0.0;
        double captureNow = 0.0;
#ifdef _WIN32
        const bool preciseInputPollActive =
            options.preciseInputPoll && !fixtureMode && !screenshotMode &&
            !calibrateMode && !captureMode &&
            options.clockMode == sr::game::ClockMode::Precise;
#else
        const bool preciseInputPollActive = false;
#endif
        const auto monotonicNow = [&] {
            if (captureMode) {
                return captureNow;
            }
            if (fixtureMode) {
                return fixtureFrameNow;
            }
            if (!preciseInputPollActive) {
                return static_cast<double>(SDL_GetTicks64()) / 1000.0;
            }
            const Uint64 freq = SDL_GetPerformanceFrequency();
            return freq == 0 ? static_cast<double>(SDL_GetTicks64()) / 1000.0
                             : static_cast<double>(SDL_GetPerformanceCounter()) /
                                   static_cast<double>(freq);
        };
        heartbeat.reset(monotonicNow());
#ifdef _WIN32
        PreciseInputPoller preciseInputPoller;
        bool preciseInputPollerStarted = false;
        if (preciseInputPollActive) {
            std::string pollerError;
            if (!preciseInputPoller.start(pollerError)) {
                std::cerr << "srplayer: " << pollerError << "\n";
                return 1;
            }
            preciseInputPollerStarted = true;
            std::cout << "input: precise high-rate Win32 QPC poller" << std::endl;
        }
#endif
        std::int64_t audioAnchorWords = 0;
        std::int64_t lastAudioWords = -1;
        double audioAnchorSeconds = monotonicNow();
        bool flowDoneLogged = false;
        struct PendingLaneKey {
            int lane = -1;
            std::int64_t words = 0;
            // Test-only precise-clock mapping metadata (live judge trace).
            double eventTsMs = 0.0;
            double handleNowMs = 0.0;
            double anchorSeconds = 0.0;
            std::int64_t anchorWords = 0;
            std::int64_t rawWords = 0;
            long long handleQpc = 0;
        };
        std::vector<PendingLaneKey> pendingLanes;
        bool anyKeyPressed = false;
        int captionBlinkTicks = 0;
        std::uint64_t flowLogicTick = 0;
        std::ofstream flowTrace;
        if (flowEnabled && !options.flowTrace.empty()) {
            flowTrace.open(options.flowTrace, std::ios::binary | std::ios::trunc);
            if (flowTrace) {
                flowTrace << "t_ms,logic_tick,phase,intro_ticks,countdown_ticks,"
                             "overlay_frame,result_code,gauge,score,judge_words,"
                             "delta_ticks,scan_now,clock,heartbeat\n";
            } else {
                std::cerr << "cannot open flow trace: " << options.flowTrace << "\n";
            }
        }
        sr::game::FreePlayPhase lastFlowPhase = sr::game::FreePlayPhase::Idle;

        std::size_t fixtureIndex = 0;
        std::size_t fixtureInputPos = 0;
        bool fixtureEscHeld = false;
        std::int64_t fixtureFrameRaw = 0;
        int fixtureDeltaTicks = 0;
        int fixtureState = 3;
        std::int64_t fixtureCurrentIndex = -1;
        int frameVisualDelta = 0;
        std::ofstream fixtureTrace;
        if (fixtureMode && !options.fixtureTrace.empty()) {
            fixtureTrace.open(options.fixtureTrace, std::ios::binary | std::ios::trunc);
            if (fixtureTrace) {
                fixtureTrace << "index,phase,overlay,result,gauge,score,now,delta,skip\n";
            } else {
                std::cerr << "cannot open fixture trace: " << options.fixtureTrace << "\n";
            }
        }
        const auto emitFixtureLine = [&](const std::string& line) {
            if (fixtureMode) {
                std::cout << line << '\n';
                if (fixtureTrace) {
                    fixtureTrace << line << '\n';
                }
            }
        };
        std::ofstream renderTrace;
        if (fixtureMode && !options.renderTrace.empty()) {
            renderTrace.open(options.renderTrace, std::ios::binary | std::ios::trunc);
            if (renderTrace) {
                renderTrace
                    << "index,phase,overlay_visible,overlay_frame,caption_mode,"
                       "caption_frame,lamp_visible,time_ms,visual_time_ms,score,"
                       "gauge,clef_level,clef_counter\n";
            } else {
                std::cerr << "cannot open render trace: " << options.renderTrace << "\n";
            }
        }
        std::ofstream drawTrace;
        if (fixtureMode && !options.drawTrace.empty()) {
            drawTrace.open(options.drawTrace, std::ios::binary | std::ios::trunc);
            if (drawTrace) {
                drawTrace
                    << "frame,seq,op,texture,src_x,src_y,src_w,src_h,"
                       "dst_x,dst_y,dst_w,dst_h,color_r,color_g,color_b,color_a,"
                       "clip_x,clip_y,clip_w,clip_h\n";
            } else {
                std::cerr << "cannot open draw trace: " << options.drawTrace << "\n";
            }
        }

        bool playing = fixtureMode ? true : options.play;
        bool playStarted = false;
        if (flowEnabled) {
            if (introWillRun) {
                flow.start(flowConfig);
                view.introSeconds = static_cast<double>(
                    sr::game::FreePlayFlow::Constants::kIntroTicks) / 30.0;
            } else {
                flow.startAtPlay(flowConfig);
            }
        } else {
            view.introSeconds = 0.0;
        }
        if (fixtureMode && options.autoFree != 0) {
            // Retail fixture replay reaches state 3 after the pre-Play
            // states/loading accumulated 82 delta ticks (state 1 = 82 ticks,
            // state 2 = 0; fixture frame 0 supplies the first state-3 delta).
            // The caption timer and blink frame carry over into Play
            // (0x44EEAE): 82 ticks -> 5 toggles (frame 1) and timer 7.
            captionBlinkTicks = 7;
            view.captionFrame = 1;
            view.captionMode = options.autoFree;
        }
        timeline.reset();
        lastFlowPhase = flowEnabled ? flow.phase() : sr::game::FreePlayPhase::Idle;
        float speed = options.speed;
        bool showHandHints = options.handHints;
        float inputOffsetMs = static_cast<float>(savedInputOffsetMs);
        const auto saveCurrentConfig = [&] {
            // Keep the Option/ConfigMenu block and unrelated keys intact while
            // saving the reader-owned fields.
            sr::app::UserConfig updated = sr::app::loadUserConfig();
            updated.musicVolume = musicVolume;
            updated.sampleVolume = sampleVolume;
            updated.mainVolume =
                std::clamp(static_cast<int>(std::lround(musicVolume * 100.0f)), 0, 100);
            updated.keyVolume =
                std::clamp(static_cast<int>(std::lround(sampleVolume * 100.0f)), 0, 100);
            updated.inputOffsetMs = inputOffsetMs;
            updated.difficulty = options.difficulty;
            updated.uiPack = options.ui.generic_string();
            if (!sr::app::saveUserConfig(updated)) {
                std::cerr << "cannot save user config\n";
            }
        };
        int lampCountdown = 0;
        std::int64_t lampStoredTick = 0;  // original [esi+0x1b30]
        std::int64_t lampPrevTick = 0;    // original [esi+0x1b38] (updated on delta > 0)
        int gaugeAnimTick = 0;            // original [music+0x2b54]
        int gaugeAnimState = 0;           // original [music+0x2b50]
        int bgCueIndex = -1;
        std::int64_t bgTransitionTicks = 0;
        bool bgTransitionInitialized = false;
        std::int64_t sceneTimelineTicks = 0;
        bool sceneTimelineInitialized = false;
        // Stored stream clock visible to scene/character updates before the
        // music update refreshes it for the current frame.
        double previousFrameTimeSeconds = 0.0;
        // Live debug metrics (clock-chain panel; fixture mode leaves them 0).
        double lastFrameDtMs = 0.0;
        double tickJitterEwmaMs = 0.0;
        bool tickJitterInitialized = false;
        double lastInputEventLatencyMs = 0.0;
        bool haveInputEventLatency = false;
        double lastJudgmentWallSeconds = -1.0;
        double lastJudgmentAudioSeconds = -1.0;
        // Start of the retail TIMER-mode ms counter (app+0x328 resets on
        // entering Play); WAVE mode never reads this.
        double musicTimerAnchorSeconds = monotonicNow();
        const auto timerModeSeconds = [&]() {
            return std::max(0.0, monotonicNow() - musicTimerAnchorSeconds);
        };
        int bgGroupCueIndex = -1;
        int bgGroupFrame = 0;
        std::int64_t bgGroupTimer = 0;
        std::vector<double> calibrationOffsets;
        int calibrationLastBeat = -1;
        int calibrationLastTapBeat = -1;
        constexpr double kCalibrationBeat = 0.5;
        std::optional<double> loopA;
        std::optional<double> loopB;
        bool loopEnabled = false;
        if (options.loopAProvided && options.loopBProvided) {
            loopA = options.loopA;
            loopB = options.loopB;
            loopEnabled = true;
        }
        bool loopStopRequested = false;
        std::uint64_t trainerFrameCount = 0;
        const int benchmarkWarmup =
            std::min(20, std::max(1, options.scaleBenchFrames / 10));
        int benchmarkFrames = 0;
        std::vector<double> benchmarkMs;
        std::int64_t fixtureLoopCycle = -1;
        struct LoopSnapshot {
            int score = 0;
            int gauge = 0;
            int perfect = 0;
            int great = 0;
            int good = 0;
            int miss = 0;
            int autoCount = 0;
            double meanOffsetMs = 0.0;
            std::vector<sr::game::HitRecord> records;
        };
        std::vector<LoopSnapshot> loopHistory;
        int loopCount = 0;
        struct GaugeSample {
            double time = 0.0;
            int gauge = 20;
        };
        std::vector<GaugeSample> gaugeHistory;
        const auto captureLoop = [&] {
            loopHistory.push_back(LoopSnapshot{
                judge.score(),
                judge.gauge(),
                judge.gradeCount(sr::game::Grade::Perfect),
                judge.gradeCount(sr::game::Grade::Great),
                judge.gradeCount(sr::game::Grade::Good),
                judge.gradeCount(sr::game::Grade::Miss),
                judge.autoCount(),
                judge.meanOffsetMs(static_cast<int>(song.tickRate)),
                judge.hitRecords()});
            if (loopHistory.size() > 20) {
                loopHistory.erase(loopHistory.begin());
            }
            ++loopCount;
        };

        const auto currentRawWords = [&]() -> std::int64_t {
            if (fixtureMode) {
                return fixtureFrameRaw;
            }
            if (options.musicTiming == Options::MusicTiming::Timer) {
                const auto ms = static_cast<std::int64_t>(
                    std::floor(timerModeSeconds() * 1000.0));
                return sr::game::TimelineClock::timerWordsFromMs(ms);
            }
            if (audioReady) {
                const auto words =
                    options.playPositionClock
                        ? audio.playPositionTicks(static_cast<int>(song.tickRate))
                        : audio.positionTicks(static_cast<int>(song.tickRate));
                const double now = monotonicNow();
                if (words != lastAudioWords) {
                    lastAudioWords = words;
                    audioAnchorWords = words;
                    audioAnchorSeconds = now;
                }
                if (options.clockMode == sr::game::ClockMode::Precise &&
                    audio.isPlaying()) {
                    const auto maxWords = static_cast<std::int64_t>(
                        std::llround(duration * static_cast<double>(song.tickRate)));
                    return sr::game::TimelineClock::wordsAt(
                        audioAnchorWords, audioAnchorSeconds, now,
                        static_cast<int>(song.tickRate), maxWords);
                }
                return words;
            }
            return static_cast<std::int64_t>(
                std::llround(view.timeSeconds * static_cast<double>(song.tickRate)));
        };

        const auto updateLamp = [&](int deltaTicks) {
            const auto tick = currentRawWords();
            // Original 0x4518D5: when delta == 0 and the clock tick has not
            // advanced, 0x451870 returns early without touching the lamp.
            if (deltaTicks == 0 && lampStoredTick == tick) {
                return;
            }
            bool nearNote = false;
            for (const auto& note : song.notes) {
                if (note.sample.empty()) {
                    continue;
                }
                // 0x4519E2..0x451A11: distance uses the previous committed
                // tick (0x1b38) as the low edge and the current tick as the
                // high edge; ticks inside that window count as distance 0.
                std::int64_t distance = 0;
                if (note.tick <= lampPrevTick) {
                    distance = lampPrevTick - note.tick + 1;
                } else if (note.tick > tick) {
                    distance = note.tick - tick;
                }
                if (distance <= 0x498) {
                    nearNote = true;
                    break;
                }
            }
            if (nearNote) {
                lampCountdown = 3;
            }
            // Original 0x451F64..0x451F8E: visibility follows the countdown
            // value *before* the decrement, then the countdown drops by one.
            // The lamp therefore stays visible on the update that reaches 0
            // and is hidden on the following update.
            if (lampCountdown > 0) {
                view.lampVisible = true;
                --lampCountdown;
            } else {
                view.lampVisible = false;
            }
            // 0x451FCD..0x451FE7: commit the clock snapshot at the end.
            if (deltaTicks > 0) {
                lampPrevTick = tick;
            }
            lampStoredTick = tick;
        };

        struct CaptureHitNote {
            std::int64_t tick = 0;
            int lane = -1;
        };
        std::vector<CaptureHitNote> captureHitNotes;
        std::size_t captureHitPos = 0;
        const auto rebuildCaptureHits = [&]() {
            captureHitNotes.clear();
            for (const auto& note : song.notes) {
                int lane = note.lane;
                if (lane < 0 && !note.key.empty()) {
                    lane = sr::laneForChar(note.key.front());
                }
                if (lane < 0) {
                    continue;
                }
                lane = sr::collapseLane(lane, options.difficulty);
                const bool isAuto =
                    (note.hasAuto && note.autoPlay) ||
                    (options.difficulty == sr::Difficulty::Easy &&
                     (lane < 2 || lane > 5));
                if (!isAuto) {
                    captureHitNotes.push_back({note.tick, lane});
                }
            }
            std::stable_sort(captureHitNotes.begin(), captureHitNotes.end(),
                             [](const CaptureHitNote& a, const CaptureHitNote& b) {
                                 return a.tick < b.tick;
                             });
            captureHitPos = 0;
        };
        const auto syncCaptureHitPos = [&](double time) {
            const std::int64_t tick = static_cast<std::int64_t>(
                std::llround(time * static_cast<double>(song.tickRate)));
            const std::int64_t keepFrom = tick - 9408;
            captureHitPos = static_cast<std::size_t>(std::lower_bound(
                                captureHitNotes.begin(), captureHitNotes.end(), keepFrom,
                                [](const CaptureHitNote& note, std::int64_t value) {
                                    return note.tick < value;
                                }) -
                            captureHitNotes.begin());
        };
        rebuildCaptureHits();

        const auto resetTo = [&](double time) {
            judge.load(song, options.difficulty);
            applyJudgeWindowOptions();
            if (options.autoFree == 1) {
                judge.setAllAuto(true);
            }
            judge.setInitial(options.score, options.gauge);
            const auto tick = static_cast<std::int64_t>(
                std::llround(time * static_cast<double>(song.tickRate)));
            judge.skipBefore(tick);
            if (captureMode) {
                syncCaptureHitPos(time);
            }
            view.noteTimers.assign(song.notes.size(), 1);
            view.difficulty = options.difficulty;
            view.timeSeconds = time;
            view.score = judge.score();
            view.gauge = judge.gauge();
            view.lampVisible = false;
            clef.setLevel(options.clefLevel);
            heartbeat.reset(monotonicNow());
            lampCountdown = 0;
            lampStoredTick = 0;
            lampPrevTick = 0;
            gaugeAnimTick = 0;
            gaugeAnimState = 0;
            view.gaugeAnim = 0;
            bgCueIndex = -1;
            bgTransitionTicks = 0;
            bgTransitionInitialized = false;
            view.backgroundTransitionTicksValid = false;
            sceneTimelineTicks = 0;
            sceneTimelineInitialized = false;
            bgGroupCueIndex = -1;
            bgGroupFrame = 0;
            bgGroupTimer = 0;
            view.sceneTimeSeconds = 0.0;
            view.backgroundGroupTicksValid = false;
            view.backgroundGroupFrame = 0;
            view.characterTimeSeconds = time;
            view.characterVisualTimeSeconds = time;
            previousFrameTimeSeconds = time;
            musicTimerAnchorSeconds = monotonicNow() - std::max(0.0, time);
            lastJudgmentWallSeconds = -1.0;
            lastJudgmentAudioSeconds = -1.0;
            haveInputEventLatency = false;
            tickJitterInitialized = false;
            if (flowEnabled) {
                flow.startAtPlay(flowConfig);
                flowDoneLogged = false;
                timeline.reset();
                pendingLanes.clear();
                anyKeyPressed = false;
                captionBlinkTicks = 0;
                lastFlowPhase = flow.phase();
                view.overlayVisible = false;
                view.overlayFrame = -1;
                view.captionMode = 0;
                view.captionFrame = 0;
                view.fadeCurtain = false;
                view.fadeTicks = 0;
            }
            gaugeHistory.clear();
            if (audioReady) {
                audio.seekSeconds(time);
                lastAudioWords = -1;
                audioAnchorSeconds = monotonicNow();
            }
        };

        const auto wrapLoop = [&]() {
            if (!loopA.has_value() || !loopB.has_value()) {
                return;
            }
            captureLoop();
            const LoopSnapshot& last = loopHistory.back();
            std::cout << "trainer.loop," << loopCount << ',' << *loopA << ','
                      << *loopB << ',' << last.score << ',' << last.gauge << '\n';
            resetTo(*loopA);
            if (options.maxLoops > 0 && loopCount >= options.maxLoops) {
                loopStopRequested = true;
                running = false;
            }
        };

        const auto switchDifficulty = [&](int difficultyIndex) {
            options.difficulty = static_cast<sr::Difficulty>(difficultyIndex);
            view.difficulty = options.difficulty;
            judge.load(song, options.difficulty);
            applyJudgeWindowOptions();
            if (options.autoFree == 1) {
                judge.setAllAuto(true);
            }
            judge.setInitial(options.score, options.gauge);
            judge.skipBefore(currentRawWords());
            view.noteTimers.assign(song.notes.size(), 1);
            view.score = judge.score();
            view.gauge = judge.gauge();
            clef.setLevel(options.clefLevel);
            heartbeat.reset(monotonicNow());
            lampCountdown = 0;
            lampStoredTick = 0;
            lampPrevTick = 0;
            gaugeAnimTick = 0;
            gaugeAnimState = 0;
            view.gaugeAnim = 0;
            bgCueIndex = -1;
            bgTransitionTicks = 0;
            bgTransitionInitialized = false;
            view.backgroundTransitionTicksValid = false;
            sceneTimelineTicks = 0;
            sceneTimelineInitialized = false;
            bgGroupCueIndex = -1;
            bgGroupFrame = 0;
            bgGroupTimer = 0;
            view.sceneTimeSeconds = 0.0;
            view.backgroundGroupTicksValid = false;
            view.backgroundGroupFrame = 0;
            view.lampVisible = false;
            if (flowEnabled) {
                flow.startAtPlay(flowConfig);
                flowDoneLogged = false;
                timeline.reset();
                pendingLanes.clear();
                captionBlinkTicks = 0;
                lastFlowPhase = flow.phase();
                view.overlayVisible = false;
                view.overlayFrame = -1;
                view.captionMode = 0;
                view.captionFrame = 0;
            }
            loopHistory.clear();
            loopCount = 0;
            gaugeHistory.clear();
            if (captureMode) {
                rebuildCaptureHits();
                syncCaptureHitPos(view.timeSeconds);
            } else {
                saveCurrentConfig();
            }
        };

        const auto switchUiPack = [&](int uiIndex) {
            if (uiIndex < 0 ||
                static_cast<std::size_t>(uiIndex) >= uiPacks.size()) {
                return;
            }
            try {
                const auto path = uiPacks[static_cast<std::size_t>(uiIndex)].second;
                sr::ui::UiPack replacement = sr::ui::loadUiPack(path);
                uiPack = std::move(replacement);
                textures.clear();
                view.ui = &uiPack;
                options.ui = path;
                if (!captureMode) {
                    saveCurrentConfig();
                }
            } catch (const std::exception& e) {
                std::cerr << "cannot switch UI pack: " << e.what() << "\n";
            }
        };

        // Test-only window/clock values of the most recent key judgement so
        // --live-judge-trace can record the actual [lo,hi] window used.
        std::int64_t lastJudgeLoWords = 0;
        std::int64_t lastJudgeHiWords = 0;
        double lastKeyEventTsMs = 0.0;
        double lastKeyHandleNowMs = 0.0;
        double lastKeyAnchorSeconds = 0.0;
        std::int64_t lastKeyAnchorWords = 0;
        std::int64_t lastKeyRawWords = 0;
        long long lastKeyHandleQpc = 0;

        const auto applyJudgement =
            [&](const std::optional<sr::game::Judgement>& judgement) {
                if (judgement.has_value()) {
                    lastJudgmentWallSeconds = monotonicNow();
                    lastJudgmentAudioSeconds = view.timeSeconds;
                    if (judgement->noteIndex < view.noteTimers.size()) {
                        view.noteTimers[judgement->noteIndex] = 5;
                    }
                    triggerClef(clef, judgement->grade);
                    if (audioReady && !judgement->sample.empty()) {
                        audio.playSample(judgement->sample);
                    }
                    view.score = judge.score();
                    view.gauge = judge.gauge();
                    if (liveJudgeOut) {
                        const auto& records = judge.hitRecords();
                        if (liveJudgeWritten > records.size()) {
                            liveJudgeWritten = 0;
                            liveJudgeOut << "note_tick,lane,grade,offset_words,auto,lo_words,hi_words,"
                                            "event_ts_ms,handle_now_ms,anchor_ms,anchor_words,"
                                            "raw_words,handle_qpc\n";
                        }
                        for (; liveJudgeWritten < records.size(); ++liveJudgeWritten) {
                            const auto& record = records[liveJudgeWritten];
                            liveJudgeOut << record.noteTick << ',' << record.lane << ','
                                         << sr::game::gradeName(record.grade) << ','
                                         << record.offsetWords << ','
                                         << (record.autoPlay ? 1 : 0) << ','
                                         << lastJudgeLoWords << ','
                                         << lastJudgeHiWords << ','
                                         << lastKeyEventTsMs << ','
                                         << lastKeyHandleNowMs << ','
                                         << (lastKeyAnchorSeconds * 1000.0) << ','
                                         << lastKeyAnchorWords << ','
                                         << lastKeyRawWords << ','
                                         << lastKeyHandleQpc << '\n';
                        }
                        liveJudgeOut.flush();
                    }
                    if (fixtureMode && !judge.hitRecords().empty()) {
                        const auto& record = judge.hitRecords().back();
                        emitFixtureLine(
                            "hit," + std::to_string(fixtureCurrentIndex) + "," +
                            std::to_string(record.lane) + "," +
                            std::to_string(record.noteTick) + "," +
                            sr::game::gradeName(record.grade));
                    }
                }
            };

        const auto judgeLane = [&](int lane, std::int64_t words) {
            const auto offsetTicks = static_cast<std::int64_t>(
                std::llround(inputOffsetMs * static_cast<double>(song.tickRate) / 1000.0));
            lastJudgeLoWords = words - offsetTicks;
            lastJudgeHiWords = words - offsetTicks;
            applyJudgement(judge.handleKey(lane, words - offsetTicks));
        };

        const auto judgeLaneWindow = [&](int lane, std::int64_t loWords,
                                         std::int64_t hiWords) {
            const auto offsetTicks = static_cast<std::int64_t>(
                std::llround(inputOffsetMs * static_cast<double>(song.tickRate) / 1000.0));
            lastJudgeLoWords = loWords - offsetTicks;
            lastJudgeHiWords = hiWords - offsetTicks;
            applyJudgement(
                judge.handleKeyWindow(lane, loWords - offsetTicks, hiWords - offsetTicks));
        };

        const auto handleKeyDown = [&](SDL_Keycode sym, SDL_Scancode scancode,
                                       bool repeat, double timestampMs) {
            if (!repeat) {
                anyKeyPressed = true;
            }
            if (!fixtureMode && !repeat && timestampMs > 0.0) {
                const double nowMs = monotonicNow() * 1000.0;
                lastInputEventLatencyMs = std::max(0.0, nowMs - timestampMs);
                haveInputEventLatency = true;
            }
            if (calibrateMode && sym == SDLK_r) {
                calibrationOffsets.clear();
                calibrationLastTapBeat = -1;
                inputOffsetMs = static_cast<float>(savedInputOffsetMs);
            } else if (calibrateMode && calibrationAudioReady && !repeat) {
                const double time = audio.positionSeconds();
                const int beat = static_cast<int>(std::floor(time / kCalibrationBeat));
                if (beat >= 2 && beat != calibrationLastTapBeat &&
                    calibrationOffsets.size() < 64) {
                    calibrationLastTapBeat = beat;
                    double phase = std::fmod(time, kCalibrationBeat);
                    if (phase > kCalibrationBeat * 0.5) {
                        phase -= kCalibrationBeat;
                    }
                    calibrationOffsets.push_back(phase * 1000.0);
                }
            } else if (flowEnabled &&
                       flow.phase() == sr::game::FreePlayPhase::RetryWait) {
                if (sym == SDLK_ESCAPE || sym == SDLK_n) {
                    flow.queueAction(sr::game::FreePlayAction::Continue);
                } else if (sym == SDLK_y || sym == SDLK_SPACE || sym == SDLK_RETURN) {
                    flow.queueAction(sr::game::FreePlayAction::Retry);
                }
            } else if (sym == SDLK_ESCAPE) {
                // During play Esc is a hold-to-abort input; the flow reads
                // the key level each tick. Elsewhere it exits the reader.
                if (!(flowEnabled &&
                      flow.phase() == sr::game::FreePlayPhase::Play)) {
                    running = false;
                    if (exitMaskAllowed) {
                        exitMaskCapturePending = true;
                    }
                }
            } else if (sym == SDLK_F12) {
                if (!fixtureMode) {
                    if (session != nullptr) {
                        session->captureScreenshot("reader.bmp");
                    }
                }
            } else if (sym == SDLK_SPACE && !calibrateMode) {
                if (!fixtureMode) {
                    playing = !playing;
                }
            } else if (!screenshotMode && !calibrateMode && !repeat) {
                const int lane = laneForScancode(scancode);
                const bool canJudge =
                    playing &&
                    (!flowEnabled ||
                     flow.phase() == sr::game::FreePlayPhase::Play);
                if (lane >= 0 && canJudge && options.autoFree == 0 &&
                    !preciseInputPollActive) {
                    const auto nowWords = currentRawWords();
                    if (flowEnabled &&
                        options.clockMode == sr::game::ClockMode::Original) {
                        pendingLanes.push_back(PendingLaneKey{lane, 0});
                    } else if (options.clockMode == sr::game::ClockMode::Precise) {
                        const double now = monotonicNow();
                        double eventSeconds = timestampMs / 1000.0;
                        if (eventSeconds <= 0.0 || eventSeconds > now) {
                            eventSeconds = now;
                        }
                        const auto latencyWords = static_cast<std::int64_t>(
                            std::llround(options.outputLatencyMs *
                                         static_cast<double>(song.tickRate) /
                                         1000.0));
                        const auto words = std::max<std::int64_t>(
                            0,
                            sr::game::TimelineClock::wordsAt(
                                audioAnchorWords, audioAnchorSeconds,
                                eventSeconds,
                                static_cast<int>(song.tickRate), nowWords) -
                                latencyWords);
                        PendingLaneKey pending;
                        pending.lane = lane;
                        pending.words = words;
                        pending.eventTsMs = timestampMs;
                        pending.handleNowMs = now * 1000.0;
                        pending.anchorSeconds = audioAnchorSeconds;
                        pending.anchorWords = audioAnchorWords;
                        pending.rawWords = nowWords;
                        pending.handleQpc = static_cast<long long>(SDL_GetPerformanceCounter());
                        pendingLanes.push_back(pending);
                    } else {
                        judgeLane(lane, nowWords);
                    }
                }
            }
        };

        updateLamp(0);

        // ---- Offline capture mode (opt-in video production) -----------------
        std::map<std::string, ImVec4> captureRects;
        std::map<std::string, float> captureContentY;
        float captureMaxScroll = 0.0f;
        float captureScrollCurrent = 0.0f;
        float captureScrollTarget = 0.0f;
        std::string captureScrollTargetName;
        double captureCursorX = 640.0;
        double captureCursorY = 360.0;
        std::string capturePointerTargetName;
        std::string captureLabel;
        int captureLabelStart = -100000;
        int captureLabelEnd = -100000;
        int capturePulseStart = -100000;
        bool captureDragActive = false;
        int captureDragStart = 0;
        int captureDragEnd = 0;
        int captureDragDuration = 1;
        double captureDragFrom = 0.0;
        double captureDragTo = 0.0;
        std::string captureDragKind;
        int captureFrameIndex = 0;
        FILE* capturePipe = nullptr;
        std::ofstream captureTrace;
        bool captureWriteFailed = false;

        const auto captureTag = [&](const char* name) {
            if (!captureMode) {
                return;
            }
            const ImVec2 a = ImGui::GetItemRectMin();
            const ImVec2 b = ImGui::GetItemRectMax();
            captureRects[name] = ImVec4(a.x, a.y, b.x, b.y);
            const float contentY =
                (a.y - ImGui::GetWindowPos().y) + ImGui::GetScrollY();
            captureContentY[name] = contentY;
        };

        if (captureMode) {
            if (session == nullptr) {
                throw std::runtime_error("capture mode requires a renderer session");
            }
            const std::filesystem::path outPath = options.captureVideo;
            if (outPath.has_parent_path()) {
                std::filesystem::create_directories(outPath.parent_path());
            }
            const std::string outStr = outPath.string();
            std::string cmd = "ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgba "
                              "-s 1280x720 -r " + std::to_string(capture.fps) +
                              " -i - -an -c:v libx264 -preset veryfast -crf 16 "
                              "-pix_fmt yuv420p \"" + outStr + "\"";
#if defined(_WIN32)
            capturePipe = _popen(cmd.c_str(), "wb");
#else
            capturePipe = popen(cmd.c_str(), "w");
#endif
            if (capturePipe == nullptr) {
                throw std::runtime_error("cannot start ffmpeg for capture: " + cmd);
            }
            captureTrace.open(outStr + ".trace.csv", std::ios::binary | std::ios::trunc);
            if (captureTrace) {
                captureTrace << "frame,video_ms,song_s,score,gauge,clef_level,playing,speed,"
                                "difficulty,ui_pack,loop_enabled,loop_a,loop_b,panel_scroll,"
                                "cursor_x,cursor_y,label\n";
            }
            std::cout << "capture: " << capture.frames << " frames @ " << capture.fps
                      << " fps -> " << outStr << std::endl;
        }

        const auto captureSetPointer = [&](const std::string& target,
                                           const std::string& label) {
            if (!target.empty()) {
                capturePointerTargetName = target;
            }
            if (!label.empty()) {
                captureLabel = label;
                captureLabelStart = captureFrameIndex;
                captureLabelEnd = captureFrameIndex + 140;
            }
        };

        const auto applyCaptureFrame = [&](int frame) {
            if (captureDragActive) {
                const double progress =
                    captureDragDuration <= 1
                        ? 1.0
                        : std::clamp(
                              static_cast<double>(frame - captureDragStart) /
                                  static_cast<double>(captureDragDuration - 1),
                              0.0, 1.0);
                const double value =
                    captureDragFrom + (captureDragTo - captureDragFrom) * progress;
                if (captureDragKind == "seek") {
                    resetTo(value);
                } else if (captureDragKind == "speed") {
                    speed = static_cast<float>(value);
                }
                if (frame >= captureDragEnd) {
                    captureDragActive = false;
                }
            }
            for (const auto& action : capture.actions) {
                if (action.frame != frame) {
                    continue;
                }
                const std::string target =
                    action.target.empty() ? std::string() : action.target;
                const auto setPointer = [&](const std::string& defaultTarget) {
                    captureSetPointer(target.empty() ? defaultTarget : target,
                                      action.label);
                    capturePulseStart = frame;
                };
                const auto lower = [](std::string text) {
                    std::transform(text.begin(), text.end(), text.begin(),
                                   [](unsigned char c) { return std::tolower(c); });
                    return text;
                };
                if (action.type == "ui") {
                    int index = -1;
                    const std::string wanted = lower(action.value);
                    for (std::size_t i = 0; i < uiPacks.size(); ++i) {
                        if (lower(uiPacks[i].first) == wanted) {
                            index = static_cast<int>(i);
                            break;
                        }
                    }
                    if (index >= 0) {
                        switchUiPack(index);
                    }
                    setPointer("ui_pack");
                } else if (action.type == "difficulty") {
                    const std::string wanted = lower(action.value);
                    const int index = wanted == "normal" ? 0
                                      : wanted == "hard" ? 1
                                      : wanted == "easy" ? 2
                                                         : -1;
                    if (index >= 0) {
                        switchDifficulty(index);
                    }
                    setPointer("difficulty");
                } else if (action.type == "play") {
                    playing = action.flag ||
                              (action.value == "1" || lower(action.value) == "true");
                    setPointer("play");
                } else if (action.type == "seek") {
                    if (action.duration > 1) {
                        captureDragActive = true;
                        captureDragKind = "seek";
                        captureDragStart = frame;
                        captureDragEnd = frame + action.duration - 1;
                        captureDragDuration = action.duration;
                        captureDragFrom = view.timeSeconds;
                        captureDragTo = action.number;
                        setPointer("time");
                    } else {
                        resetTo(action.number);
                        setPointer("time");
                    }
                } else if (action.type == "speed") {
                    if (action.duration > 1) {
                        captureDragActive = true;
                        captureDragKind = "speed";
                        captureDragStart = frame;
                        captureDragEnd = frame + action.duration - 1;
                        captureDragDuration = action.duration;
                        captureDragFrom = speed;
                        captureDragTo = action.number;
                        setPointer("speed");
                    } else {
                        speed = static_cast<float>(action.number);
                        setPointer("speed");
                    }
                } else if (action.type == "loop_a") {
                    loopA = action.number;
                    setPointer("set_a");
                } else if (action.type == "loop_b") {
                    loopB = action.number;
                    setPointer("set_b");
                } else if (action.type == "loop_enable") {
                    loopEnabled = action.flag ||
                                  (action.value == "1" || lower(action.value) == "true");
                    setPointer("ab_loop");
                } else if (action.type == "hand_hints") {
                    showHandHints = action.flag ||
                                    (action.value == "1" || lower(action.value) == "true");
                    setPointer("hand_hints");
                } else if (action.type == "scroll") {
                    captureScrollTargetName = action.target;
                } else if (action.type == "move") {
                    captureSetPointer(action.target, action.label);
                }
            }
        };

        const auto drawCaptureOverlay = [&]() {
            if (!captureMode || !imguiReady) {
                return;
            }
            if (captureDragActive) {
                const char* widget = captureDragKind == "seek" ? "time" : "speed";
                const auto it = captureRects.find(widget);
                if (it != captureRects.end()) {
                    const double progress =
                        captureDragDuration <= 1
                            ? 1.0
                            : std::clamp(
                                  static_cast<double>(captureFrameIndex -
                                                      captureDragStart) /
                                      static_cast<double>(captureDragDuration - 1),
                                  0.0, 1.0);
                    const double x0 = static_cast<double>(it->second.x) + 10.0;
                    const double x1 = static_cast<double>(it->second.z) - 10.0;
                    const double y =
                        (static_cast<double>(it->second.y) +
                         static_cast<double>(it->second.w)) *
                        0.5;
                    captureCursorX = x0 + (x1 - x0) * progress;
                    captureCursorY = y;
                }
            } else if (!capturePointerTargetName.empty()) {
                const auto it = captureRects.find(capturePointerTargetName);
                if (it != captureRects.end()) {
                    const double tx =
                        (static_cast<double>(it->second.x) +
                         static_cast<double>(it->second.z)) *
                        0.5;
                    const double ty =
                        (static_cast<double>(it->second.y) +
                         static_cast<double>(it->second.w)) *
                        0.5;
                    captureCursorX += (tx - captureCursorX) * 0.28;
                    captureCursorY += (ty - captureCursorY) * 0.28;
                    if (std::abs(tx - captureCursorX) < 0.75) {
                        captureCursorX = tx;
                    }
                    if (std::abs(ty - captureCursorY) < 0.75) {
                        captureCursorY = ty;
                    }
                }
            }
            captureCursorX = std::clamp(captureCursorX, 0.0, 1279.0);
            captureCursorY = std::clamp(captureCursorY, 0.0, 719.0);
            ImDrawList* draw = ImGui::GetForegroundDrawList();
            const ImVec2 pos(static_cast<float>(captureCursorX),
                             static_cast<float>(captureCursorY));
            const int pulseAge = captureFrameIndex - capturePulseStart;
            if (pulseAge >= 0 && pulseAge < 18) {
                const float t = static_cast<float>(pulseAge) / 18.0f;
                const float radius = 12.0f + 22.0f * t;
                const int alpha = static_cast<int>(210.0f * (1.0f - t));
                draw->AddCircle(pos, radius, IM_COL32(255, 214, 90, alpha), 40,
                                3.0f);
            }
            draw->AddCircleFilled(pos, 12.0f, IM_COL32(12, 16, 24, 190), 36);
            draw->AddCircle(pos, 12.0f, IM_COL32(250, 250, 252, 240), 36, 2.4f);
            draw->AddCircleFilled(pos, 3.2f, IM_COL32(255, 214, 90, 255), 16);
            if (!captureLabel.empty() && captureFrameIndex >= captureLabelStart &&
                captureFrameIndex <= captureLabelEnd) {
                ImFont* font = ImGui::GetFont();
                const float fontSize = 22.0f;
                const ImVec2 textSize =
                    font->CalcTextSizeA(fontSize, 10000.0f, 0.0f,
                                        captureLabel.c_str());
                float lx = static_cast<float>(captureCursorX) + 20.0f;
                float ly = static_cast<float>(captureCursorY) + 18.0f;
                lx = std::clamp(lx, 10.0f, 1270.0f - textSize.x);
                if (ly + textSize.y + 14.0f > 710.0f) {
                    ly = static_cast<float>(captureCursorY) - textSize.y - 28.0f;
                }
                ly = std::max(ly, 8.0f);
                const ImVec2 a(lx - 9.0f, ly - 6.0f);
                const ImVec2 b(lx + textSize.x + 9.0f, ly + textSize.y + 7.0f);
                draw->AddRectFilled(a, b, IM_COL32(10, 14, 20, 224), 8.0f);
                draw->AddRect(a, b, IM_COL32(255, 214, 90, 220), 8.0f, 0, 1.5f);
                draw->AddText(font, fontSize, ImVec2(lx, ly),
                              IM_COL32(245, 247, 250, 255),
                              captureLabel.c_str());
            }
        };

        if (fullScreenMaskEnabled && !fadeSwirlPath.empty()) {
            session->beginMaskTransition(fadeSwirlPath, true, nullptr);
        }

        Uint64 lastCounter = SDL_GetPerformanceCounter();
        const Uint64 frequency = SDL_GetPerformanceFrequency();
        const double steadyMinusQpc =
            sr::audio::AudioClock::monotonicSeconds() -
            static_cast<double>(lastCounter) / static_cast<double>(frequency);

        while (running) {
            bool exitMaskFrame = false;
            ++trainerFrameCount;
            Uint64 nowCounter = 0;
            double dt = 0.0;
            if (captureMode) {
                if (captureFrameIndex >= capture.frames) {
                    running = false;
                    break;
                }
                captureNow = static_cast<double>(captureFrameIndex) /
                             static_cast<double>(capture.fps);
                dt = 1.0 / static_cast<double>(capture.fps);
                applyCaptureFrame(captureFrameIndex);
            } else if (fixtureMode) {
                if (fixtureIndex >= fixtureFrames.size()) {
                    break;
                }
                const auto& frame = fixtureFrames[fixtureIndex];
                fixtureCurrentIndex = static_cast<std::int64_t>(fixtureIndex);
                fixtureFrameRaw = frame.audio;
                fixtureDeltaTicks = frame.delta;
                fixtureState = frame.state;
                fixtureFrameNow =
                    static_cast<double>(fixtureIndex) / static_cast<double>(options.fixtureFps);
                dt = 1.0 / static_cast<double>(options.fixtureFps);

                if (loopEnabled && loopA.has_value() && loopB.has_value() &&
                    *loopB > *loopA) {
                    const double rawTime =
                        static_cast<double>(frame.audio) /
                        static_cast<double>(song.tickRate);
                    if (rawTime >= *loopA) {
                        const double span = *loopB - *loopA;
                        const auto cycle = static_cast<std::int64_t>(
                            std::floor((rawTime - *loopA) / span));
                        if (fixtureLoopCycle >= 0 && cycle > fixtureLoopCycle) {
                            wrapLoop();
                        }
                        fixtureLoopCycle = cycle;
                        const double wrapped =
                            *loopA + std::fmod(rawTime - *loopA, span);
                        fixtureFrameRaw = static_cast<std::int64_t>(
                            std::llround(wrapped * static_cast<double>(song.tickRate)));
                        fixtureFrameNow = wrapped;
                    }
                }

                const auto& flowBefore = flow.status();
                const auto windowBefore = timeline.window();
                emitFixtureLine(
                    std::to_string(fixtureIndex) + "," +
                    sr::game::phaseName(flow.phase()) + "," +
                    std::to_string(flowBefore.overlayFrame) + "," +
                    std::to_string(flowBefore.resultCode) + "," +
                    std::to_string(judge.gauge()) + "," +
                    std::to_string(judge.score()) + "," +
                    std::to_string(windowBefore.nowWords) + "," +
                    std::to_string(fixtureDeltaTicks) + "," +
                    (flowBefore.skip ? "1" : "0"));

                while (fixtureInputPos < fixtureInputs.size() &&
                       fixtureInputs[fixtureInputPos].index ==
                           static_cast<int>(fixtureIndex)) {
                    const int dik = fixtureInputs[fixtureInputPos].dik;
                    const bool down = (fixtureInputs[fixtureInputPos].value & 0x80) != 0;
                    if (dik == 0x01) {
                        fixtureEscHeld = down;
                    }
                    if (down) {
                        SDL_Keycode sym = SDLK_UNKNOWN;
                        SDL_Scancode scancode = SDL_SCANCODE_UNKNOWN;
                        if (fixtureKey(dik, sym, scancode)) {
                            handleKeyDown(sym, scancode, false, fixtureFrameNow * 1000.0);
                        }
                    }
                    ++fixtureInputPos;
                }
            } else {
                nowCounter = SDL_GetPerformanceCounter();
                dt = static_cast<double>(nowCounter - lastCounter) /
                     static_cast<double>(frequency);
                lastCounter = nowCounter;
                dt = std::min(dt, 0.1);
                audio.setMusicVolume(musicVolume);
                audio.setSampleVolume(sampleVolume);
                audio.setPlaybackRate(speed);

                if (calibrateMode && calibrationAudioReady) {
                    const double time = audio.positionSeconds();
                    const int beat = static_cast<int>(std::floor(time / kCalibrationBeat));
                    if (beat != calibrationLastBeat) {
                        calibrationLastBeat = beat;
                        if (beat >= 2) {
                            audio.playSample("click1");
                        }
                    }
                }

                SDL_Event event;
                while (SDL_PollEvent(&event) != 0) {
                    if (imguiReady && session != nullptr) {
                        session->processEvent(event);
                    }
                    if (event.type == SDL_QUIT) {
                        running = false;
                    } else if (event.type == SDL_KEYDOWN &&
                               !(imguiReady && ImGui::GetIO().WantCaptureKeyboard)) {
                        handleKeyDown(event.key.keysym.sym, event.key.keysym.scancode,
                                      event.key.repeat != 0,
                                      static_cast<double>(event.key.timestamp));
                    }
                }
            }

            const bool introActive =
                flowEnabled && flow.phase() == sr::game::FreePlayPhase::Intro;
            if (fixtureMode) {
                view.timeSeconds =
                    static_cast<double>(fixtureFrameRaw) / static_cast<double>(song.tickRate);
            } else if (introActive) {
                const int remainingTicks = std::max(
                    0, sr::game::FreePlayFlow::Constants::kIntroTicks -
                           flow.status().introTicks);
                view.timeSeconds =
                    -static_cast<double>(remainingTicks) / 30.0;
                if (audioReady && audio.isPlaying()) {
                    audio.pause();
                }
            } else if (flowEnabled &&
                       flow.phase() == sr::game::FreePlayPhase::Track1) {
                view.timeSeconds = 0.0;
                if (audioReady && audio.isPlaying()) {
                    audio.pause();
                }
            } else if (audioReady) {
                const bool canPlay =
                    !flowEnabled || flow.phase() == sr::game::FreePlayPhase::Play;
                if (playing && canPlay && !audio.isPlaying()) {
                    if (audio.positionSeconds() >= duration - 0.001 ||
                        audio.positionSeconds() >= audio.durationSeconds() - 0.001) {
                        playing = false;
                    } else {
                        audio.play();
                        lastAudioWords = -1;
                        audioAnchorSeconds = monotonicNow();
                    }
                } else if ((!playing || !canPlay) && audio.isPlaying()) {
                    audio.pause();
                }
                view.timeSeconds = audio.positionSeconds();
                if (loopEnabled && loopA.has_value() && loopB.has_value() &&
                    *loopB > *loopA && view.timeSeconds >= *loopB) {
                    wrapLoop();
                }
                if (view.timeSeconds >= duration) {
                    view.timeSeconds = duration;
                    playing = false;
                    audio.pause();
                }
            } else if (playing && (!flowEnabled ||
                                   flow.phase() == sr::game::FreePlayPhase::Play) &&
                       !(imguiReady && ImGui::GetIO().WantCaptureKeyboard)) {
                view.timeSeconds += dt * static_cast<double>(speed);
                if (loopEnabled && loopA.has_value() && loopB.has_value() &&
                    *loopB > *loopA && view.timeSeconds >= *loopB) {
                    wrapLoop();
                } else if (view.timeSeconds > duration) {
                    view.timeSeconds = duration;
                    playing = false;
                }
            }

            if (!fixtureMode &&
                options.musicTiming == Options::MusicTiming::Timer &&
                (!flowEnabled ||
                 flow.phase() == sr::game::FreePlayPhase::Play)) {
                view.timeSeconds = timerModeSeconds();
            }

            view.visualTimeSeconds = view.timeSeconds;
            if (options.visualMode == Options::VisualMode::Smooth30) {
                view.visualTimeSeconds =
                    std::floor(view.visualTimeSeconds * 30.0) / 30.0;
            }
            view.characterTimeSeconds = previousFrameTimeSeconds;
            view.characterVisualTimeSeconds = previousFrameTimeSeconds;
            if (options.visualMode == Options::VisualMode::Smooth30) {
                view.characterVisualTimeSeconds =
                    std::floor(view.characterVisualTimeSeconds * 30.0) / 30.0;
            }

            // Original feedback/judgement updates are 30Hz; rendering stays at
            // display rate. Input/judgement sampling follows the audio scan
            // cadence (10ms in Original), while the flow state machine advances
            // on the 30Hz delta.
            if (!calibrateMode) {
                const double frameNow = monotonicNow();
                const int deltaTicks =
                    fixtureMode ? fixtureDeltaTicks : heartbeat.advance(frameNow, dt);
                frameVisualDelta = deltaTicks;
                if (!fixtureMode) {
                    lastFrameDtMs = dt * 1000.0;
                    if (deltaTicks > 0) {
                        const double perTickMs =
                            dt * 1000.0 / static_cast<double>(deltaTicks);
                        const double jitter = std::abs(perTickMs - 1000.0 / 30.0);
                        if (!tickJitterInitialized) {
                            tickJitterEwmaMs = jitter;
                            tickJitterInitialized = true;
                        } else {
                            tickJitterEwmaMs += (jitter - tickJitterEwmaMs) * 0.1;
                        }
                    }
                }
                // BGANIM/character layers are scene-tick layers: the retail
                // 0x450320/0x4505B0 updates run on the 30Hz delta accumulator.
                // Event time for the current frame is the cumulative tick
                // count before this frame's delta; animation timers consume
                // subsequent frames' deltas.
                if (!screenshotMode) {
                    if (!sceneTimelineInitialized) {
                        sceneTimelineInitialized = true;
                        sceneTimelineTicks = static_cast<std::int64_t>(
                            std::llround(view.visualTimeSeconds * 30.0));
                    }
                    view.sceneTimeSeconds =
                        static_cast<double>(sceneTimelineTicks) / 30.0;
                    view.backgroundGroupTicksValid = true;
                    int activeGroupCue = -1;
                    for (std::size_t cueIndex = 0; cueIndex < song.anime.size(); ++cueIndex) {
                        const auto& cue = song.anime[cueIndex];
                        if (cue.group >= 0 && cue.time <= view.sceneTimeSeconds + 1e-9) {
                            activeGroupCue = static_cast<int>(cueIndex);
                        }
                    }
                    if (activeGroupCue != bgGroupCueIndex) {
                        bgGroupCueIndex = activeGroupCue;
                        bgGroupFrame = 0;
                        bgGroupTimer = 0;
                    } else if (activeGroupCue >= 0) {
                        const auto& cue = song.anime[static_cast<std::size_t>(activeGroupCue)];
                        const auto group = std::find_if(
                            song.backgroundGroups.begin(), song.backgroundGroups.end(),
                            [&](const sr::format::BackgroundFrameGroup& item) {
                                return item.id == cue.group;
                            });
                        const std::size_t count =
                            group != song.backgroundGroups.end() ? group->images.size() : 0;
                        bool timed = count > 1 && group->extra.size() >= count;
                        if (timed) {
                            for (std::size_t i = 0; i < count; ++i) {
                                if (group->extra[i] <= 0) {
                                    timed = false;
                                    break;
                                }
                            }
                        }
                        if (timed) {
                            bgGroupTimer += std::max(0, deltaTicks);
                            int guard = 0;
                            while (guard < 128) {
                                const int duration = group->extra[static_cast<std::size_t>(
                                    bgGroupFrame) % count];
                                if (bgGroupTimer <= duration) {
                                    break;
                                }
                                bgGroupTimer -= duration;
                                bgGroupFrame = static_cast<int>(
                                    (static_cast<std::size_t>(bgGroupFrame) + 1) % count);
                                ++guard;
                            }
                        } else {
                            bgGroupFrame = 0;
                            bgGroupTimer = 0;
                        }
                    } else {
                        bgGroupFrame = 0;
                        bgGroupTimer = 0;
                    }
                    view.backgroundGroupFrame = bgGroupFrame;
                    sceneTimelineTicks += std::max(0, deltaTicks);
                } else {
                    view.backgroundGroupTicksValid = false;
                    view.backgroundGroupFrame = 0;
                }
                // Retail BGPANEL transitions (kinds 1..4) are 16-level
                // staircases advancing every 1/2/3/4 delta ticks. The frame
                // that first crosses a cue starts the counter at 0 without
                // consuming that frame's delta; later frames accumulate it.
                if (!screenshotMode && song.anime.size() > 0) {
                    int activeCue = -1;
                    for (std::size_t cueIndex = 0; cueIndex < song.anime.size(); ++cueIndex) {
                        const auto& cue = song.anime[cueIndex];
                        // Transitioned BGANIM groups gate on raw audio time;
                        // BGPIC/BGPANEL and transition0 keep the visual clock.
                        const double cueClock =
                            cue.group >= 0 && cue.transition != 0
                                ? view.timeSeconds
                                : view.visualTimeSeconds;
                        if (cue.time <= cueClock + 1e-9) {
                            activeCue = static_cast<int>(cueIndex);
                        }
                    }
                    if (!bgTransitionInitialized) {
                        bgTransitionInitialized = true;
                        bgCueIndex = activeCue;
                        bgTransitionTicks = 0;
                        if (activeCue >= 0) {
                            const auto& cue =
                                song.anime[static_cast<std::size_t>(activeCue)];
                            const double cueClock =
                                cue.group >= 0 && cue.transition != 0
                                    ? view.timeSeconds
                                    : view.visualTimeSeconds;
                            // Fixture slices/seek may start after a cue became
                            // active; approximate the already elapsed 30Hz
                            // delta ticks instead of restarting its fade.
                            if (cue.time < cueClock - 1e-9) {
                                const auto elapsedTicks = static_cast<std::int64_t>(
                                    std::floor((cueClock - cue.time) * 30.0));
                                bgTransitionTicks = std::max<std::int64_t>(0, elapsedTicks);
                            }
                        }
                    } else if (activeCue != bgCueIndex) {
                        bgCueIndex = activeCue;
                        bgTransitionTicks = 0;
                    } else if (activeCue >= 0) {
                        bgTransitionTicks += std::max(0, deltaTicks);
                    }
                    if (activeCue >= 0) {
                        const int kind = song.anime[static_cast<std::size_t>(activeCue)].transition;
                        if (kind >= 1 && kind <= 4) {
                            view.backgroundTransitionStep = static_cast<int>(
                                std::min<std::int64_t>(16, bgTransitionTicks / kind));
                        } else {
                            view.backgroundTransitionStep = 16;
                        }
                        view.backgroundTransitionTicksValid = true;
                    } else {
                        view.backgroundTransitionStep = 16;
                        view.backgroundTransitionTicksValid = false;
                    }
                } else {
                    view.backgroundTransitionTicksValid = false;
                }
                const auto frameRawWords = currentRawWords();
                if (audioReady && playStarted) {
                    std::int64_t anchorWords = 0;
                    double anchorSeconds = 0.0;
                    const bool playbackActive = playing && audio.isPlaying();
                    if (playbackActive &&
                        audio.positionAnchor(false, static_cast<int>(song.tickRate),
                                             anchorWords, anchorSeconds) &&
                        phasePlaySteadyWall > 0.0 &&
                        anchorSeconds >= phasePlaySteadyWall - 0.02) {
                        if (phaseLockPending && anchorWords > 0) {
                            // Convert the steady-clock anchor into the reader's
                            // monotonic heartbeat domain (SDL ticks for legacy,
                            // high-resolution performance counter for precise).
                            const double steadyNow = sr::audio::AudioClock::monotonicSeconds();
                            const double anchorAge = std::max(0.0, steadyNow - anchorSeconds);
                            const double resetAt =
                                monotonicNow() - anchorAge +
                                options.startPhaseMs / 1000.0;
                            heartbeat.reset(resetAt);
                            phaseLockPending = false;
                            phaseLockApplied = true;
                            phaseLockAnchorWords = anchorWords;
                            phaseLockAnchorSeconds = anchorSeconds;
                            phaseLockAnchorMs = anchorSeconds * 1000.0;
                            phaseLockResetMs = resetAt * 1000.0;
                            std::cout << "phase: lock applied anchor_ms=" << phaseLockAnchorMs
                                      << " anchor_words=" << anchorWords
                                      << " reset_ms=" << phaseLockResetMs
                                      << " anchor_age_ms=" << anchorAge * 1000.0
                                      << " requested_offset_ms=" << options.startPhaseMs
                                      << std::endl;
                        }
                        if (anchorSeconds != phaseDriftLastAnchorSecondsSeen) {
                            phaseDriftLastAnchorSecondsSeen = anchorSeconds;
                            const double offsetMs =
                                anchorSeconds * 1000.0 -
                                static_cast<double>(anchorWords) * 1000.0 /
                                    static_cast<double>(song.tickRate);
                            if (!phaseDriftStarted) {
                                phaseDriftStarted = true;
                                phaseDriftFirstAnchorSeconds = anchorSeconds;
                                phaseDriftRefOffsetMs = offsetMs;
                                phaseDriftLastOffsetMs = offsetMs;
                                phaseDriftMinMs = 0.0;
                                phaseDriftMaxMs = 0.0;
                                phaseDriftMaxAbsMs = 0.0;
                            } else {
                                const double rel = offsetMs - phaseDriftRefOffsetMs;
                                phaseDriftLastOffsetMs = offsetMs;
                                phaseDriftMinMs = std::min(phaseDriftMinMs, rel);
                                phaseDriftMaxMs = std::max(phaseDriftMaxMs, rel);
                                phaseDriftMaxAbsMs =
                                    std::max(phaseDriftMaxAbsMs, std::abs(rel));
                                phaseDriftLastAnchorSeconds = anchorSeconds;
                                const double x = anchorSeconds - phaseDriftFirstAnchorSeconds;
                                phaseDriftSumX += x;
                                phaseDriftSumY += rel;
                                phaseDriftSumXX += x * x;
                                phaseDriftSumXY += x * rel;
                                ++phaseAnchorCount;
                            }
                        }
                    }
                }
                const auto clockWindow = timeline.window();
                const bool clockUpdate = timeline.needsUpdate(frameRawWords, deltaTicks);
                const auto latencyWords = static_cast<std::int64_t>(
                    std::llround(options.outputLatencyMs *
                                 static_cast<double>(song.tickRate) / 1000.0));
                std::int64_t judgeWords =
                    flowEnabled ? clockWindow.nowWords : frameRawWords;
                // Auto mode (SRHOOK_AUTOFREE / --auto-free 1) processes every
                // auto note up to the current stream position; 0x451870
                // windows auto notes through [oldTick, currentTick].
                if (options.autoFree == 1) {
                    judgeWords = frameRawWords;
                }
                if (options.clockMode == sr::game::ClockMode::Precise) {
                    judgeWords = std::max<std::int64_t>(0, frameRawWords - latencyWords);
                }
                const auto graceWords = static_cast<std::int64_t>(
                    std::llround(options.reorderMs *
                                 static_cast<double>(song.tickRate) / 1000.0));

                const bool judgeActive =
                    !screenshotMode &&
                    (!flowEnabled ||
                     flow.phase() == sr::game::FreePlayPhase::Play);
#ifdef _WIN32
                if (preciseInputPollerStarted) {
                    std::vector<PreciseInputEvent> polled;
                    preciseInputPoller.drain(polled);
                    if (playing && judgeActive && options.autoFree == 0) {
                        std::int64_t mapAnchorWords = audioAnchorWords;
                        double mapAnchorSeconds = audioAnchorSeconds;
                        double eventClockOffset = 0.0;
                        std::int64_t callbackWords = 0;
                        double callbackSeconds = 0.0;
                        if (audioReady &&
                            audio.positionAnchor(options.playPositionClock,
                                                 static_cast<int>(song.tickRate),
                                                 callbackWords, callbackSeconds)) {
                            mapAnchorWords = callbackWords;
                            mapAnchorSeconds = callbackSeconds;
                            eventClockOffset = steadyMinusQpc;
                        }
                        const double mapNow = monotonicNow() + eventClockOffset;
                        const auto maxWords = static_cast<std::int64_t>(
                            std::llround(duration *
                                         static_cast<double>(song.tickRate)));
                        const auto mappedNow = sr::game::TimelineClock::wordsAt(
                            mapAnchorWords, mapAnchorSeconds, mapNow,
                            static_cast<int>(song.tickRate), maxWords);
                        for (const auto& input : polled) {
                            if (!input.down) {
                                continue;
                            }
                            const double eventSeconds =
                                static_cast<double>(input.qpc) /
                                    static_cast<double>(frequency) +
                                eventClockOffset;
                            const auto mapped = std::clamp<std::int64_t>(
                                sr::game::TimelineClock::wordsAt(
                                    mapAnchorWords, mapAnchorSeconds,
                                    eventSeconds,
                                    static_cast<int>(song.tickRate),
                                    maxWords),
                                0, mappedNow);
                            PendingLaneKey pending;
                            pending.lane = input.lane;
                            pending.words = std::max<std::int64_t>(
                                0, mapped - latencyWords);
                            pending.eventTsMs = eventSeconds * 1000.0;
                            pending.handleNowMs = mapNow * 1000.0;
                            pending.anchorSeconds = mapAnchorSeconds;
                            pending.anchorWords = mapAnchorWords;
                            pending.rawWords = mappedNow;
                            pending.handleQpc = input.qpc;
                            pendingLanes.push_back(pending);
                        }
                    }
                }
#endif
                const bool shouldScan =
                    !flowEnabled ||
                    options.clockMode == sr::game::ClockMode::Precise ||
                    clockUpdate;
                if (!fixtureMode) {
                    phaseSample = PhaseSample{};
                    phaseSample.frame = static_cast<long long>(trainerFrameCount);
                    phaseSample.wallMs = frameNow * 1000.0;
                    phaseSample.playing = playing ? 1 : 0;
                    phaseSample.audioPlaying = audioReady && audio.isPlaying() ? 1 : 0;
                    phaseSample.timeMs = view.timeSeconds * 1000.0;
                    phaseSample.audioSeconds =
                        audioReady ? audio.positionSeconds() : view.timeSeconds;
                    phaseSample.audioWords =
                        audioReady
                            ? audio.positionTicks(static_cast<int>(song.tickRate))
                            : static_cast<std::int64_t>(
                                  std::llround(view.timeSeconds * song.tickRate));
                    if (audioReady) {
                        std::int64_t aw = 0;
                        double as = 0.0;
                        if (audio.positionAnchor(false, static_cast<int>(song.tickRate),
                                                 aw, as)) {
                            phaseSample.anchorWords = aw;
                            phaseSample.anchorMs = as * 1000.0;
                            phaseSample.anchorAgeMs = std::max(
                                0.0, (sr::audio::AudioClock::monotonicSeconds() - as) *
                                         1000.0);
                        }
                    }
                    phaseSample.deltaTicks = deltaTicks;
                    phaseSample.logicTick = flowLogicTick;
                    phaseSample.frameRawWords = frameRawWords;
                    phaseSample.windowLoWords = clockWindow.loWords;
                    phaseSample.windowHiWords = clockWindow.nowWords;
                    phaseSample.scan = (judgeActive && shouldScan) ? 1 : 0;
                    phaseSample.judgeLoWords = clockWindow.loWords;
                    phaseSample.judgeHiWords = frameRawWords;
                    phaseSample.pending = pendingLanes.size();
                    if (playStarted) {
                        const int bin = std::clamp(deltaTicks, 0, 3);
                        ++phaseDeltaHist[static_cast<std::size_t>(bin)];
                        if (options.clockMode == sr::game::ClockMode::Original &&
                            judgeActive && shouldScan) {
                            const double widthMs =
                                static_cast<double>(frameRawWords - clockWindow.loWords) *
                                1000.0 / static_cast<double>(song.tickRate);
                            if (phaseScanWidthCount == 0) {
                                phaseScanWidthMinMs = widthMs;
                                phaseScanWidthMaxMs = widthMs;
                            } else {
                                phaseScanWidthMinMs =
                                    std::min(phaseScanWidthMinMs, widthMs);
                                phaseScanWidthMaxMs =
                                    std::max(phaseScanWidthMaxMs, widthMs);
                            }
                            phaseScanWidthSumMs += widthMs;
                            ++phaseScanWidthCount;
                        }
                    }
                }
                // Original update order in TMusicUnit::Update (0x44E730):
                // clef decay (0x44F250, once per delta tick) runs before the
                // note/input pass (0x451870). The hit lamp is ticked once per
                // update call inside 0x451870, even when delta is 0.
                for (int i = 0; i < deltaTicks; ++i) {
                    clef.update(1);
                }
                if (judgeActive) {
                    updateLamp(deltaTicks);
                } else {
                    view.lampVisible = false;
                }
                flowLogicTick += static_cast<std::uint64_t>(std::max(0, deltaTicks));
                if (captureMode && capture.autoHits && judgeActive && playing) {
                    const std::int64_t hitWords = static_cast<std::int64_t>(
                        std::llround(view.timeSeconds *
                                     static_cast<double>(song.tickRate)));
                    while (captureHitPos < captureHitNotes.size() &&
                           captureHitNotes[captureHitPos].tick <= hitWords) {
                        const auto hit = captureHitNotes[captureHitPos++];
                        judge.beginInputFrame();
                        applyJudgement(
                            judge.handleKeyWindow(hit.lane, hit.tick, hit.tick));
                    }
                }
                if (judgeActive && shouldScan) {
                    judge.beginInputFrame();
                    if (flowEnabled &&
                        options.clockMode == sr::game::ClockMode::Original) {
                        // Retail consumes buffered key events only on a delta
                        // tick; the judge window is the one stored at the end
                        // of the previous update.
                        if (deltaTicks > 0) {
                            for (const auto& key : pendingLanes) {
                                // The retail judge window is [lo, current stream
                                // position], not [lo, previous stored now]:
                                // 0x4519E2 uses [esp+0xC] as hi.
                                judgeLaneWindow(key.lane, clockWindow.loWords,
                                                frameRawWords);
                            }
                            pendingLanes.clear();
                        } else if (fixtureMode) {
                            // Fixture key pulses are one-frame edge events; the
                            // recorded retail traces drop a pulse drained on a
                            // delta==0 scan, so keep that replay behavior.
                            pendingLanes.clear();
                        }
                        // Real SDL key-down events are edge-triggered too, but a
                        // key held across a delta==0 video frame is still down in
                        // the retail DInput state at the next delta tick. Keep
                        // real pending presses until the next delta>0 scan
                        // instead of losing every press that arrives on an odd
                        // 60fps frame (verified by srvision against SR.exe).
                    } else if (options.clockMode == sr::game::ClockMode::Precise) {
                        for (const auto& key : pendingLanes) {
                            lastKeyEventTsMs = key.eventTsMs;
                            lastKeyHandleNowMs = key.handleNowMs;
                            lastKeyAnchorSeconds = key.anchorSeconds;
                            lastKeyAnchorWords = key.anchorWords;
                            lastKeyRawWords = key.rawWords;
                            lastKeyHandleQpc = key.handleQpc;
                            judgeLane(key.lane, key.words);
                        }
                        pendingLanes.clear();
                    }
                    const auto grace =
                        options.clockMode == sr::game::ClockMode::Precise
                            ? graceWords
                            : 0;
                    std::vector<sr::game::Judgement> autoJudgements;
                    if (flowEnabled &&
                        options.clockMode == sr::game::ClockMode::Original) {
                        autoJudgements = judge.updateWithClock(
                            judgeWords, clockWindow.loWords, deltaTicks);
                    } else {
                        autoJudgements = judge.update(judgeWords, grace);
                    }
                    for (const auto& judgement : autoJudgements) {
                        lastJudgmentWallSeconds = monotonicNow();
                        lastJudgmentAudioSeconds = view.timeSeconds;
                        if (judgement.noteIndex < view.noteTimers.size()) {
                            view.noteTimers[judgement.noteIndex] =
                                judgement.grade == sr::game::Grade::Miss ? 1 : 5;
                        }
                        if (!judgement.autoPlay) {
                            triggerClef(clef, judgement.grade);
                        }
                        if (audioReady && !judgement.sample.empty()) {
                            audio.playSample(judgement.sample);
                        }
                    }
                } else if (!judgeActive) {
                    pendingLanes.clear();
                }

                if (clockUpdate) {
                    timeline.advance(frameRawWords, deltaTicks);
                }

                const bool anyKeyForFlow = anyKeyPressed;
                anyKeyPressed = false;
                if (flowEnabled) {
                    bool flowShouldTick =
                        flow.phase() != sr::game::FreePlayPhase::Done;
                    if (flow.phase() == sr::game::FreePlayPhase::Intro ||
                        flow.phase() == sr::game::FreePlayPhase::Track1) {
                        flowShouldTick = playing;
                    } else if (flow.phase() == sr::game::FreePlayPhase::Play) {
                        flowShouldTick =
                            playing || view.timeSeconds >= duration - 0.001;
                    }
                    if (flowShouldTick) {
                        sr::game::FreePlayTickInput flowInput;
                        flowInput.deltaTicks = deltaTicks;
                        flowInput.judgeWords = judgeWords;
                        flowInput.gauge = judge.gauge();
                        flowInput.streamEnded =
                            fixtureMode
                                ? (fixtureState == 3 &&
                                   fixtureIndex + 1 < fixtureFrames.size() &&
                                   fixtureFrames[fixtureIndex + 1].state == 4)
                                : (view.timeSeconds >= duration - 0.001);
                        flowInput.escHeld =
                            fixtureMode
                                ? fixtureEscHeld
                                : (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_ESCAPE] != 0);
                        flowInput.anyKeyPressed = anyKeyForFlow;
                        flow.tick(flowInput);
                        if (flow.phase() != lastFlowPhase) {
                            std::cout << "flow: state "
                                      << sr::game::phaseName(flow.phase())
                                      << std::endl;
                            lastFlowPhase = flow.phase();
                        }

                        if (flow.takePlaybackStart()) {
                            musicTimerAnchorSeconds = monotonicNow();
                            playStarted = true;
                            if (audioReady) {
                                audio.seekSeconds(0.0);
                                audio.play();
                                lastAudioWords = -1;
                                audioAnchorSeconds = monotonicNow();
                            }
                            playing = true;
                            view.timeSeconds = 0.0;
                            phaseLockPending = options.startPhaseLock && audioReady &&
                                               !fixtureMode && !screenshotMode && !calibrateMode;
                            phaseLockApplied = false;
                            phaseLockPlayWall = audioAnchorSeconds;
                            phasePlaySteadyWall = sr::audio::AudioClock::monotonicSeconds();
                            phaseDriftStarted = false;
                            phaseDriftRefOffsetMs = 0.0;
                            phaseDriftLastOffsetMs = 0.0;
                            phaseDriftMinMs = 0.0;
                            phaseDriftMaxMs = 0.0;
                            phaseDriftMaxAbsMs = 0.0;
                            phaseDriftLastAnchorSecondsSeen = -1.0;
                            phaseAnchorCount = 0;
                            std::cout << "flow: play" << std::endl;
                            if (options.startPhaseLock) {
                                std::cout << "phase: lock requested offset_ms="
                                          << options.startPhaseMs << std::endl;
                            }
                        }
                        if (flow.takeRetryRequested()) {
                            resetTo(0.0);
                            if (audioReady) {
                                audio.play();
                            }
                            playing = true;
                            loopHistory.clear();
                            loopCount = 0;
                            std::cout << "flow: retry" << std::endl;
                        }
                        if (flow.takeContinueRequested()) {
                            playing = false;
                            if (audioReady) {
                                audio.pause();
                            }
                            std::cout << "flow: continue" << std::endl;
                        }
                        if (flow.takeAbortRequested()) {
                            playing = false;
                            if (audioReady) {
                                audio.pause();
                            }
                            std::cout << "flow: abort" << std::endl;
                        }
                        if (flow.phase() == sr::game::FreePlayPhase::Done &&
                            !flowDoneLogged) {
                            flowDoneLogged = true;
                            playing = false;
                            if (audioReady) {
                                audio.pause();
                            }
                            std::cout << "flow: done, result "
                                      << flow.status().resultCode << std::endl;
                            if (options.quitOnEnd) {
                                running = false;
                                if (exitMaskAllowed) {
                                    // Keep the final state-5 closed-curtain
                                    // frame for the Windmill old-screen mask.
                                    exitMaskFrame = true;
                                    exitMaskCapturePending = true;
                                }
                            }
                        }
                    }
                }

                if (flowEnabled) {
                    view.overlayVisible = flow.status().overlayVisible;
                    view.overlayFrame = flow.status().overlayFrame;
                    view.fadeCurtain =
                        flow.phase() == sr::game::FreePlayPhase::Fade ||
                        exitMaskFrame;
                    view.fadeTicks = flow.status().fadeTicks;

                    const bool captionPhase =
                        flow.phase() == sr::game::FreePlayPhase::Intro ||
                        flow.phase() == sr::game::FreePlayPhase::Track1 ||
                        flow.phase() == sr::game::FreePlayPhase::Play ||
                        flow.phase() == sr::game::FreePlayPhase::Track3 ||
                        flow.phase() == sr::game::FreePlayPhase::Fade ||
                        flow.phase() == sr::game::FreePlayPhase::RetryWait;
                    if (options.autoFree != 0 && captionPhase) {
                        view.captionMode = options.autoFree;
                        // Original 0x44EEAE..0x44EEE4: timer += delta; when
                        // timer > 15 subtract 15 and toggle the caption frame.
                        captionBlinkTicks += deltaTicks;
                        while (captionBlinkTicks > 15) {
                            captionBlinkTicks -= 15;
                            view.captionFrame ^= 1;
                        }
                    } else {
                        view.captionMode = 0;
                        view.captionFrame = 0;
                    }
                } else {
                    view.overlayVisible = false;
                    view.overlayFrame = -1;
                    view.captionMode = 0;
                    view.captionFrame = 0;
                    view.fadeCurtain = false;
                    view.fadeTicks = 0;
                }

                if (flowEnabled && flowTrace) {
                    const auto& status = flow.status();
                    flowTrace
                        << (frameNow * 1000.0) << ',' << flowLogicTick << ','
                        << sr::game::phaseName(flow.phase()) << ','
                        << status.introTicks << ',' << status.countdownTicks << ','
                        << status.overlayFrame << ',' << status.resultCode << ','
                        << judge.gauge() << ',' << judge.score() << ','
                        << judgeWords << ',' << deltaTicks << ','
                        << (clockUpdate ? 1 : 0) << ','
                        << clockModeName(options.clockMode) << ','
                        << heartbeatName(options.heartbeat) << '\n';
                }

                for (int i = 0; i < deltaTicks; ++i) {
                    if (!screenshotMode) {
                        gaugeHistory.push_back(
                            GaugeSample{view.timeSeconds, judge.gauge()});
                        if (gaugeHistory.size() > 20000) {
                            gaugeHistory.erase(gaugeHistory.begin());
                        }
                    }
                }

                if (!screenshotMode) {
                    view.score = judge.score();
                    view.gauge = judge.gauge();
                }
                // Original 0x44F04D..0x44F0C5 (called from 0x44EF10 after the
                // judge update): while gauge >= 40, timer increments every
                // update and animation advances every 8 updates (0..3, 3
                // wraps via >3 to 0).
                if (view.gauge >= 40) {
                    ++gaugeAnimTick;
                    if (gaugeAnimTick >= 8) {
                        gaugeAnimTick = 0;
                        ++gaugeAnimState;
                        if (gaugeAnimState > 3) {
                            gaugeAnimState = 0;
                        }
                    }
                }
                view.gaugeAnim = gaugeAnimState;
            }

            if (fixtureMode) {
                headlessCanvas.clear();
                if (!calibrateMode) {
                    sr::render::drawReader(headlessCanvas, view, clef);
                }
                if (drawTrace) {
                    for (const auto& op : headlessCanvas.ops()) {
                        drawTrace
                            << fixtureIndex << ',' << op.sequence << ','
                            << (op.kind == sr::render::DrawOpKind::Copy ? "copy" : "fill")
                            << ',' << op.texture << ','
                            << op.src.x << ',' << op.src.y << ','
                            << op.src.w << ',' << op.src.h << ','
                            << op.dst.x << ',' << op.dst.y << ','
                            << op.dst.w << ',' << op.dst.h << ','
                            << static_cast<int>(op.color.r) << ','
                            << static_cast<int>(op.color.g) << ','
                            << static_cast<int>(op.color.b) << ','
                            << static_cast<int>(op.color.a) << ','
                            << (op.hasClip ? op.clip.x : -1) << ','
                            << (op.hasClip ? op.clip.y : -1) << ','
                            << (op.hasClip ? op.clip.w : -1) << ','
                            << (op.hasClip ? op.clip.h : -1) << '\n';
                    }
                }
                if (renderTrace) {
                    renderTrace << fixtureIndex << ','
                                << sr::game::phaseName(flow.phase()) << ','
                                << (view.overlayVisible ? 1 : 0) << ','
                                << view.overlayFrame << ',' << view.captionMode << ','
                                << view.captionFrame << ','
                                << (view.lampVisible ? 1 : 0) << ','
                                << (view.timeSeconds * 1000.0) << ','
                                << (view.visualTimeSeconds * 1000.0) << ','
                                << view.score << ',' << view.gauge << ','
                                << clef.level() << ',' << clef.counter() << '\n';
                }
                if (pixelCanvas.has_value() && !calibrateMode) {
                    bool selected = pixelIndicesList.empty();
                    for (int target : pixelIndicesList) {
                        if (target == static_cast<int>(fixtureIndex)) {
                            selected = true;
                            break;
                        }
                    }
                    if (selected && options.pixelEvery > 0 &&
                        (fixtureIndex % static_cast<std::size_t>(options.pixelEvery)) != 0) {
                        selected = false;
                    }
                    if (selected) {
                        pixelCanvas->clear();
                        sr::render::drawReader(*pixelCanvas, view, clef);
                        char filename[64]{};
                        std::snprintf(filename, sizeof(filename), "fb_%06zu.raw",
                                      fixtureIndex);
                        const std::filesystem::path outPath =
                            options.pixelDump / filename;
                        pixelCanvas->saveRaw(outPath.string());
                        if (pixelTrace) {
                            pixelTrace
                                << fixtureIndex << ',' << filename << ','
                                << sr::game::phaseName(flow.phase()) << ','
                                << (view.overlayVisible ? 1 : 0) << ','
                                << view.overlayFrame << ',' << view.captionMode << ','
                                << view.captionFrame << ','
                                << (view.lampVisible ? 1 : 0) << ','
                                << (view.timeSeconds * 1000.0) << ','
                                << (view.visualTimeSeconds * 1000.0) << ','
                                << view.score << ',' << view.gauge << ','
                                << clef.level() << ',' << clef.counter() << ','
                                << sr::difficultyName(view.difficulty) << ','
                                << view.language << ','
                                << (view.anime ? 1 : 0) << '\n';
                        }
                    }
                }
                ++fixtureIndex;
            } else {
            if (imguiReady) {
                AppSession::FramePointer pointer;
                if (captureMode) {
                    pointer.x = static_cast<float>(captureCursorX);
                    pointer.y = static_cast<float>(captureCursorY);
                    pointer.hover = true;
                }
                session->newImGuiFrame(captureMode ? &pointer : nullptr);
            }

            if (calibrateMode && showDebugPanel) {
                ImGui::SetNextWindowPos(ImVec2(440, 250), ImGuiCond_Always);
                ImGui::SetNextWindowSize(ImVec2(400, 180), ImGuiCond_Always);
                ImGui::Begin("Calibration", nullptr,
                             ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
                ImGui::TextUnformatted("Calibration mode");
                ImGui::TextDisabled("Tap Space or any game key on the 120 BPM click.");
                if (!calibrationAudioReady) {
                    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                                       "Audio/click unavailable.");
                }
                ImGui::Text("Taps: %zu", calibrationOffsets.size());
                double median = 0.0;
                if (!calibrationOffsets.empty()) {
                    std::vector<double> sorted = calibrationOffsets;
                    std::sort(sorted.begin(), sorted.end());
                    median = sorted[sorted.size() / 2];
                    ImGui::Text("Median: %.1f ms", median);
                    ImGui::Text("Suggested offset: %.1f ms", median);
                    if (ImGui::Button("Use offset")) {
                        inputOffsetMs = static_cast<float>(median);
                        saveCurrentConfig();
                    }
                } else {
                    ImGui::TextUnformatted("Median: --");
                }
                ImGui::Text("Current offset: %.1f ms", inputOffsetMs);
                if (ImGui::Button("Reset samples (R)")) {
                    calibrationOffsets.clear();
                }
                ImGui::SameLine();
                if (ImGui::Button("Exit")) {
                    running = false;
                }
                ImGui::End();
            }

            if (showDebugPanel && !calibrateMode) {
                if (captureMode) {
                    if (!captureScrollTargetName.empty()) {
                        const auto it = captureContentY.find(captureScrollTargetName);
                        if (it != captureContentY.end()) {
                            captureScrollTarget = std::clamp(
                                it->second - 112.0f, 0.0f, captureMaxScroll);
                        }
                    }
                    const float delta = captureScrollTarget - captureScrollCurrent;
                    if (std::abs(delta) <= 24.0f) {
                        captureScrollCurrent = captureScrollTarget;
                    } else {
                        captureScrollCurrent += delta > 0.0f ? 24.0f : -24.0f;
                    }
                    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_Always);
                    ImGui::SetNextWindowSize(ImVec2(390, 360), ImGuiCond_Always);
                    ImGui::SetNextWindowScroll(
                        ImVec2(-1.0f, captureScrollCurrent));
                } else {
                    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
                    ImGui::SetNextWindowSize(ImVec2(390, 650), ImGuiCond_FirstUseEver);
                }
                ImGui::Begin("Trainer");
                ImGui::Text("Song: %s", song.id.c_str());
                if (flowEnabled) {
                    ImGui::Text("Flow: %s", sr::game::phaseName(flow.phase()));
                    if (flow.status().resultCode >= 0) {
                        ImGui::Text("Result: %d", flow.status().resultCode);
                    }
                }
                ImGui::Text("Theoretical max: %d", judge.theoreticalMaxScore());
                captureTag("theoretical_max");
                int difficultyIndex = static_cast<int>(options.difficulty);
                const char* difficulties[] = {"Normal", "Hard", "Easy"};
                if (ImGui::Combo("Difficulty", &difficultyIndex, difficulties, 3)) {
                    switchDifficulty(difficultyIndex);
                }
                captureTag("difficulty");
                ImGui::Text("Difficulty: %s", sr::difficultyName(options.difficulty).c_str());
                std::vector<const char*> uiNames;
                uiNames.reserve(uiPacks.size());
                int uiIndex = 0;
                for (std::size_t i = 0; i < uiPacks.size(); ++i) {
                    uiNames.push_back(uiPacks[i].first.c_str());
                    if (uiPacks[i].second == uiPack.root) {
                        uiIndex = static_cast<int>(i);
                    }
                }
                if (!uiNames.empty() &&
                    ImGui::Combo("UI pack", &uiIndex, uiNames.data(),
                                 static_cast<int>(uiNames.size()))) {
                    switchUiPack(uiIndex);
                }
                captureTag("ui_pack");
                ImGui::Text("UI: %s", uiPack.name.c_str());
                ImGui::Text("Notes: %zu", song.notes.size());
                if (!screenshotMode) {
                    ImGui::Text("Judged: %zu / %zu  streak: %d", judge.judgedCount(),
                                judge.noteCount(), judge.perfectStreak());
                    ImGui::Text("P/G/G/M: %d / %d / %d / %d  auto: %d",
                                judge.gradeCount(sr::game::Grade::Perfect),
                                judge.gradeCount(sr::game::Grade::Great),
                                judge.gradeCount(sr::game::Grade::Good),
                                judge.gradeCount(sr::game::Grade::Miss),
                                judge.autoCount());
                    captureTag("stats");
                    if (!judge.hitOffsets().empty()) {
                        std::vector<float> offsets;
                        offsets.reserve(judge.hitOffsets().size());
                        for (const auto offset : judge.hitOffsets()) {
                            offsets.push_back(static_cast<float>(
                                static_cast<double>(offset) * 1000.0 /
                                static_cast<double>(song.tickRate)));
                        }
                        ImGui::Text("Mean offset: %.2f ms", judge.meanOffsetMs(
                                        static_cast<int>(song.tickRate)));
                        captureTag("offset");
                        ImGui::PlotHistogram("Offset (ms)", offsets.data(),
                                             static_cast<int>(offsets.size()), 0, nullptr,
                                             -100.0f, 100.0f, ImVec2(360, 60));
                        captureTag("offset_hist");
                        if (ImGui::Button("Export offsets CSV")) {
                            std::filesystem::create_directories("out");
                            std::ofstream out("out/offsets.csv");
                            out << "tick,lane,grade,offset_ms,sample,auto\n";
                            for (const auto& record : judge.hitRecords()) {
                                out << record.noteTick << ',' << record.lane << ','
                                    << sr::game::gradeName(record.grade) << ','
                                    << static_cast<double>(record.offsetWords) * 1000.0 /
                                           static_cast<double>(song.tickRate)
                                    << ',' << record.sample << ','
                                    << (record.autoPlay ? 1 : 0) << '\n';
                            }
                        }
                    }
                }
                if (audioReady) {
                    const double submitted = audio.submittedSeconds();
                    const double audible = audio.audibleSeconds();
                    const double bufferMs = audio.bufferLatencySeconds() * 1000.0;
                    ImGui::Text("Audio: %.0f Hz, %.2f s", audio.sampleRate(),
                                audio.durationSeconds());
                    ImGui::Text("Clock: submitted=%.3fs audible=%.3fs",
                                submitted, audible);
                    ImGui::Text("Buffer latency: %.1f ms", bufferMs);
                } else if (captureMode) {
                    ImGui::TextUnformatted("Audio: offline capture");
                    ImGui::Text("Clock: time=%.3fs", view.timeSeconds);
                } else {
                    ImGui::TextUnformatted("Audio: disabled");
                    ImGui::Text("Clock: time=%.3fs (no audio)", view.timeSeconds);
                }
                ImGui::Text("Frame dt: %.2f ms  Tick jitter: %.2f ms",
                            lastFrameDtMs, tickJitterEwmaMs);
                if (haveInputEventLatency) {
                    ImGui::Text("Last key event age: %.1f ms",
                                lastInputEventLatencyMs);
                } else {
                    ImGui::TextUnformatted("Last key event age: --");
                }
                ImGui::Text("Input offset: %.1f ms  Output latency opt: %.1f ms",
                            inputOffsetMs, options.outputLatencyMs);
                if (lastJudgmentWallSeconds >= 0.0) {
                    const double wallAgo =
                        std::max(0.0, (monotonicNow() - lastJudgmentWallSeconds) * 1000.0);
                    const double audioAgo =
                        std::max(0.0, (view.timeSeconds - lastJudgmentAudioSeconds) * 1000.0);
                    ImGui::Text("Last judgment: %.1f ms ago (audio %.1f ms)",
                                wallAgo, audioAgo);
                } else {
                    ImGui::TextUnformatted("Last judgment: --");
                }
                if (options.fixed60) {
                    ImGui::TextUnformatted("Mode: FIXED60 (60Hz training pacing)");
                }
                ImGui::Text("MusicTimingMode: %s",
                            options.musicTiming == Options::MusicTiming::Timer
                                ? "TIMER (timer-ms)"
                                : "WAVE (audio stream)");

                float time = static_cast<float>(view.timeSeconds);
                if (time < 0.0f) {
                    time = 0.0f;
                }
                if (ImGui::SliderFloat("Time", &time, 0.0f, static_cast<float>(duration),
                                       "%.3f s")) {
                    // Seeking cancels the opening pre-roll: the user asked for a
                    // specific chart position, not the intro.
                    resetTo(static_cast<double>(time));
                }
                captureTag("time");
                ImGui::Checkbox("A-B loop", &loopEnabled);
                captureTag("ab_loop");
                if (ImGui::Button("Set A")) {
                    loopA = view.timeSeconds;
                }
                captureTag("set_a");
                ImGui::SameLine();
                if (ImGui::Button("Set B")) {
                    loopB = view.timeSeconds;
                }
                captureTag("set_b");
                ImGui::SameLine();
                if (ImGui::Button("Clear loop")) {
                    loopA.reset();
                    loopB.reset();
                    loopEnabled = false;
                }
                captureTag("clear_loop");
                if (loopA.has_value() && loopB.has_value()) {
                    ImGui::Text("Loop: %.3f .. %.3f", *loopA, *loopB);
                }
                if (!loopHistory.empty()) {
                    const LoopSnapshot& last = loopHistory.back();
                    ImGui::Text("Loops: %d  last score=%d gauge=%d  mean=%.1f ms",
                                loopCount, last.score, last.gauge, last.meanOffsetMs);
                    ImGui::Text("last P/G/G/M/A: %d/%d/%d/%d/%d", last.perfect,
                                last.great, last.good, last.miss, last.autoCount);
                    const std::size_t show = std::min<std::size_t>(loopHistory.size(), 3);
                    for (std::size_t i = 0; i < show; ++i) {
                        const LoopSnapshot& s = loopHistory[loopHistory.size() - 1 - i];
                        ImGui::Text("  #%zu score=%d gauge=%d mean=%.1f",
                                    loopHistory.size() - i, s.score, s.gauge,
                                    s.meanOffsetMs);
                    }
                    if (ImGui::Button("Export loop CSV")) {
                        std::filesystem::create_directories("out");
                        std::ofstream out("out/loop_history.csv");
                        out << "loop,score,gauge,perfect,great,good,miss,auto,mean_offset_ms\n";
                        for (std::size_t i = 0; i < loopHistory.size(); ++i) {
                            const LoopSnapshot& s = loopHistory[i];
                            out << (i + 1) << ',' << s.score << ',' << s.gauge << ','
                                << s.perfect << ',' << s.great << ',' << s.good << ','
                                << s.miss << ',' << s.autoCount << ','
                                << s.meanOffsetMs << '\n';
                        }
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Export loop offsets CSV")) {
                        std::filesystem::create_directories("out");
                        std::ofstream out("out/loop_offsets.csv");
                        out << "loop,tick,lane,grade,offset_ms,sample,auto\n";
                        for (std::size_t i = 0; i < loopHistory.size(); ++i) {
                            for (const auto& record : loopHistory[i].records) {
                                out << (i + 1) << ',' << record.noteTick << ','
                                    << record.lane << ','
                                    << sr::game::gradeName(record.grade) << ','
                                    << static_cast<double>(record.offsetWords) * 1000.0 /
                                           static_cast<double>(song.tickRate)
                                    << ',' << record.sample << ','
                                    << (record.autoPlay ? 1 : 0) << '\n';
                            }
                        }
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Clear history")) {
                        loopHistory.clear();
                        loopCount = 0;
                    }
                }
                ImGui::Checkbox("Play", &playing);
                captureTag("play");
                ImGui::SliderFloat("Music volume", &musicVolume, 0.0f, 1.5f, "%.2f");
                captureTag("music_volume");
                ImGui::SliderFloat("Sample volume", &sampleVolume, 0.0f, 1.5f, "%.2f");
                captureTag("sample_volume");
                ImGui::SliderFloat("Input offset (ms)", &inputOffsetMs, -100.0f, 100.0f,
                                   "%.1f ms");
                captureTag("input_offset");
                ImGui::Checkbox("Hand hints", &showHandHints);
                captureTag("hand_hints");
                if (ImGui::Button("Save settings")) {
                    saveCurrentConfig();
                }
                captureTag("save_settings");
                ImGui::SliderFloat("Speed", &speed, 0.25f, 2.0f, "%.2fx");
                captureTag("speed");
                if (audio.isPitchPreserving() || captureMode) {
                    ImGui::TextDisabled("Pitch preserved.");
                } else {
                    ImGui::TextDisabled("Speed also changes pitch (stretch unavailable).");
                }

                if (!gaugeHistory.empty()) {
                    std::vector<float> gaugeValues;
                    gaugeValues.reserve(gaugeHistory.size());
                    for (const auto& sample : gaugeHistory) {
                        gaugeValues.push_back(static_cast<float>(sample.gauge));
                    }
                    ImGui::Text("Gauge curve: %.1fs", gaugeHistory.back().time);
                    ImGui::PlotLines("Gauge curve##gauge_curve", gaugeValues.data(),
                                     static_cast<int>(gaugeValues.size()), 0, nullptr,
                                     0.0f, 59.0f, ImVec2(360, 60));
                    if (ImGui::Button("Export gauge CSV")) {
                        std::filesystem::create_directories("out");
                        std::ofstream out("out/gauge.csv");
                        out << "time,gauge\n";
                        for (const auto& sample : gaugeHistory) {
                            out << sample.time << ',' << sample.gauge << '\n';
                        }
                    }
                }

                ImGui::Separator();
                if (ImGui::Button("Perfect")) {
                    clef.trigger(sr::game::ClefTrigger::Perfect);
                }
                ImGui::SameLine();
                if (ImGui::Button("Great")) {
                    clef.trigger(sr::game::ClefTrigger::Great);
                }
                ImGui::SameLine();
                if (ImGui::Button("Good/Miss")) {
                    clef.trigger(sr::game::ClefTrigger::Miss);
                }
                ImGui::SameLine();
                if (ImGui::Button("Idle")) {
                    clef.trigger(sr::game::ClefTrigger::Idle);
                }

                int clefLevel = clef.level();
                if (ImGui::SliderInt("Clef level", &clefLevel, 0, 6)) {
                    clef.setLevel(clefLevel);
                }
                const sr::game::ClefSize size = clef.size();
                ImGui::Text("level=%d counter=%d size=%dx%d", clef.level(), clef.counter(),
                            size.width, size.height);

                ImGui::Separator();
                ImGui::Checkbox("Show notes", &view.showNotes);
                ImGui::Checkbox("Score/gauge", &view.drawScore);
                ImGui::SliderInt("Gauge##gauge_slider", &view.gauge, 0, 59);
                ImGui::InputInt("Score", &view.score);
                ImGui::Text("Space: play/pause  F12: screenshot");
                if (captureMode) {
                    captureMaxScroll = ImGui::GetScrollMaxY();
                }
                ImGui::End();
            }

            if (showHandHints && showDebugPanel && !calibrateMode) {
                const auto nowTick = currentRawWords();
                const auto horizon = nowTick + static_cast<std::int64_t>(song.tickRate * 2);
                std::string left;
                std::string right;
                int groups = 0;
                std::int64_t lastTick = -1;
                for (const auto& note : song.notes) {
                    if (note.tick < nowTick || note.tick > horizon) {
                        continue;
                    }
                    if (note.tick != lastTick) {
                        if (groups >= 4) {
                            break;
                        }
                        lastTick = note.tick;
                        ++groups;
                    }
                    int lane = note.lane;
                    if (lane < 0 && !note.key.empty()) {
                        lane = sr::laneForChar(note.key.front());
                    }
                    if (lane < 0) {
                        continue;
                    }
                    const std::string key = note.key.empty()
                                                ? std::to_string(lane)
                                                : std::string(1, note.key.front());
                    if ((lane % 10) <= 4) {
                        left += key + " ";
                    } else {
                        right += key + " ";
                    }
                }
                ImGui::SetNextWindowPos(
                    captureMode ? ImVec2(420, 12) : ImVec2(440, 620),
                    ImGuiCond_Always);
                if (captureMode) {
                    ImGui::SetNextWindowSizeConstraints(ImVec2(210, 0), ImVec2(280, 200));
                }
                ImGui::Begin("Hand hints", nullptr,
                             ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_AlwaysAutoResize);
                ImGui::Text("L: %s", left.c_str());
                ImGui::Text("R: %s", right.c_str());
                ImGui::End();
            }

            if (flowEnabled && flow.phase() == sr::game::FreePlayPhase::Done &&
                showDebugPanel) {
                ImGui::SetNextWindowPos(ImVec2(440, 250), ImGuiCond_Always);
                ImGui::SetNextWindowSize(ImVec2(400, 150), ImGuiCond_Always);
                ImGui::Begin("Result", nullptr,
                             ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
                const int result = flow.status().resultCode;
                const char* text =
                    result == 0 ? "CLEAR" : result == 1 ? "FAILED" : "ABORTED";
                ImGui::Text("%s", text);
                ImGui::Text("Gauge: %d / 59", judge.gauge());
                ImGui::Text("Score: %d", judge.score());
                ImGui::Text("Esc: exit");
                ImGui::End();
            }

            if (captureMode) {
                drawCaptureOverlay();
            }
            if (imguiReady) {
                ImGui::Render();
            }

            const Uint64 benchStart = SDL_GetPerformanceCounter();
            session->beginFrame(SDL_Color{sr::render::kReaderClearR,
                                          sr::render::kReaderClearG,
                                          sr::render::kReaderClearB, 255});
            if (!calibrateMode) {
                sr::render::drawReader(canvas, view, clef);
                float lyricSize = options.lyricSize;
                if (!options.lyricSizeProvided) {
                    lyricSize = options.wordMode == 2 ? 72.0f : 36.0f;
                }
                if (!sr::render::nativeLyricsSupported()) {
                    drawLyrics(*session, canvas, song, uiPack, view.visualTimeSeconds,
                               options.language, options.wordMode, lyricSize,
                               options.lyricY);
                }
            }
            drawContinueFallback(*session, canvas, uiPack, view);
            if (fullScreenMaskEnabled) {
                session->drawMaskTransition(canvas);
            }
            session->flushScene();
            if (exitMaskCapturePending && !exitMaskFrameCaptured && session != nullptr) {
                exitMaskFrameRgba = session->captureFrameRgba();
                exitMaskFrameCaptured = !exitMaskFrameRgba.empty();
            }
            if (imguiReady) {
                session->renderImGui();
            }

            if (benchmarkMode) {
                session->finishGpu();
                const double elapsedMs =
                    static_cast<double>(SDL_GetPerformanceCounter() - benchStart) *
                    1000.0 / static_cast<double>(frequency);
                if (benchmarkFrames >= benchmarkWarmup) {
                    benchmarkMs.push_back(elapsedMs);
                }
                ++benchmarkFrames;
                session->present();
                if (benchmarkFrames >= options.scaleBenchFrames) {
                    running = false;
                }
            } else if (screenshotMode) {
                session->captureScreenshot(options.screenshot);
                running = false;
            } else if (captureMode) {
                session->finishGpu();
                const auto rgba = session->captureFrameRgba();
                const std::size_t expected =
                    static_cast<std::size_t>(sr::ui::kCanvasWidth) *
                    static_cast<std::size_t>(sr::ui::kCanvasHeight) * 4u;
                if (capturePipe != nullptr && rgba.size() == expected) {
                    if (std::fwrite(rgba.data(), 1, rgba.size(), capturePipe) !=
                        rgba.size()) {
                        captureWriteFailed = true;
                        running = false;
                    }
                } else {
                    captureWriteFailed = true;
                    running = false;
                }
                if (captureTrace) {
                    captureTrace << captureFrameIndex << ','
                                 << (static_cast<double>(captureFrameIndex) * 1000.0 /
                                     static_cast<double>(capture.fps))
                                 << ',' << view.timeSeconds << ',' << view.score << ','
                                 << view.gauge << ',' << clef.level() << ','
                                 << (playing ? 1 : 0) << ',' << speed << ','
                                 << sr::difficultyName(view.difficulty) << ','
                                 << uiPack.name << ',' << (loopEnabled ? 1 : 0) << ','
                                 << (loopA.has_value() ? *loopA : -1.0) << ','
                                 << (loopB.has_value() ? *loopB : -1.0) << ','
                                 << captureScrollCurrent << ',' << captureCursorX << ','
                                 << captureCursorY << ',' << captureLabel << '\n';
                }
                session->present();
                ++captureFrameIndex;
                if (captureFrameIndex >= capture.frames) {
                    running = false;
                }
            } else {
                session->present();
                if (options.frameCapHz > 0) {
                    const double elapsed = static_cast<double>(
                        SDL_GetPerformanceCounter() - nowCounter) /
                                           static_cast<double>(frequency);
                    const double remaining = (1.0 / options.frameCapHz) - elapsed;
                    if (remaining > 0.0) {
                        SDL_Delay(static_cast<Uint32>(remaining * 1000.0));
                    }
                }
            }
            if (phaseOut && playStarted) {
                phaseSample.presentMs = monotonicNow() * 1000.0;
                double audioOffsetMs = 0.0;
                double audioDriftMs = 0.0;
                if (phaseSample.anchorWords > 0) {
                    audioOffsetMs =
                        phaseSample.anchorMs -
                        static_cast<double>(phaseSample.anchorWords) * 1000.0 /
                            static_cast<double>(song.tickRate);
                    if (phaseDriftStarted) {
                        audioDriftMs = audioOffsetMs - phaseDriftRefOffsetMs;
                    }
                }
                phaseOut << phaseSample.frame << ','
                         << phaseSample.wallMs << ','
                         << phaseSample.presentMs << ','
                         << phaseSample.playing << ','
                         << phaseSample.audioPlaying << ','
                         << phaseSample.timeMs << ','
                         << phaseSample.audioSeconds << ','
                         << phaseSample.audioWords << ','
                         << phaseSample.anchorWords << ','
                         << phaseSample.anchorMs << ','
                         << phaseSample.anchorAgeMs
                         << ',' << phaseSample.deltaTicks
                         << ',' << phaseSample.logicTick
                         << ',' << phaseSample.frameRawWords
                         << ',' << phaseSample.windowLoWords
                         << ',' << phaseSample.windowHiWords
                         << ',' << phaseSample.scan
                         << ',' << phaseSample.judgeLoWords
                         << ',' << phaseSample.judgeHiWords
                         << ',' << phaseSample.pending
                         << ',' << audioOffsetMs
                         << ',' << audioDriftMs << '\n';
                phaseOut.flush();
            }
            if (exitMaskCapturePending) {
                if (exitMaskFrameCaptured) {
                    session->beginMaskTransition(fadeWindmillPath, false,
                                                 &exitMaskFrameRgba);
                }
                exitMaskCapturePending = false;
            }
            }
            // Original 0x451870 builds the visual entry with the current
            // hit_effect_timer and decrements it at the end of the update, so
            // the frame rendered after the hit still uses timer=5.
            if (!calibrateMode && frameVisualDelta > 0) {
                for (int& timer : view.noteTimers) {
                    if (timer > 1) {
                        timer = std::max(1, timer - frameVisualDelta);
                    }
                }
            }
            previousFrameTimeSeconds = view.timeSeconds;
        }
#ifdef _WIN32
        preciseInputPoller.stop();
#endif
        if (capturePipe != nullptr) {
            const int closeRc =
#if defined(_WIN32)
                _pclose(capturePipe);
#else
                pclose(capturePipe);
#endif
            capturePipe = nullptr;
            if (captureWriteFailed) {
                std::cerr << "capture: failed while writing frames\n";
            } else if (closeRc != 0) {
                std::cerr << "capture: ffmpeg exited with code " << closeRc << "\n";
            } else {
                std::cout << "capture: wrote " << captureFrameIndex << " frames to "
                          << options.captureVideo.string() << std::endl;
            }
        }

        if (loopCount > 0 && !loopHistory.empty()) {
            const LoopSnapshot& last = loopHistory.back();
            std::cout << "trainer: loops=" << loopCount
                      << " frames=" << trainerFrameCount
                      << " last_score=" << last.score
                      << " last_gauge=" << last.gauge
                      << " stopped=" << (loopStopRequested ? 1 : 0) << '\n';
        }
        if (benchmarkMode && !benchmarkMs.empty()) {
            double sum = 0.0;
            double minMs = benchmarkMs.front();
            double maxMs = benchmarkMs.front();
            for (double ms : benchmarkMs) {
                sum += ms;
                minMs = std::min(minMs, ms);
                maxMs = std::max(maxMs, ms);
            }
            std::sort(benchmarkMs.begin(), benchmarkMs.end());
            const double p95Ms =
                benchmarkMs[std::min<std::size_t>(benchmarkMs.size() - 1,
                                                  benchmarkMs.size() * 95 / 100)];
            const int width = options.windowWidth > 0 ? options.windowWidth : 1280;
            const int height = options.windowHeight > 0 ? options.windowHeight : 720;
            std::printf("scale_bench filter=%s backend=%s window=%dx%d frames=%zu "
                        "avg_ms=%.3f min_ms=%.3f p95_ms=%.3f max_ms=%.3f\n",
                        options.scaleFilter.c_str(),
                        options.useOpenGl ? "gl" : "sdl",
                        width, height, benchmarkMs.size(),
                        sum / static_cast<double>(benchmarkMs.size()),
                        minMs, p95Ms, maxMs);
            std::fflush(stdout);
        }

        if (fixtureMode) {
            const auto& finalStatus = flow.status();
            emitFixtureLine(
                "final," + std::string(sr::game::phaseName(finalStatus.phase)) + "," +
                std::to_string(finalStatus.overlayFrame) + "," +
                std::to_string(finalStatus.resultCode) + "," +
                std::to_string(judge.gauge()) + "," +
                std::to_string(judge.score()) + "," +
                (finalStatus.skip ? "1" : "0"));
            emitFixtureLine(
                "summary,notes=" + std::to_string(judge.noteCount()) +
                ",judged=" + std::to_string(judge.judgedCount()) +
                ",score=" + std::to_string(judge.score()) +
                ",gauge=" + std::to_string(judge.gauge()) +
                ",perfect=" + std::to_string(judge.gradeCount(sr::game::Grade::Perfect)) +
                ",great=" + std::to_string(judge.gradeCount(sr::game::Grade::Great)) +
                ",good=" + std::to_string(judge.gradeCount(sr::game::Grade::Good)) +
                ",miss=" + std::to_string(judge.gradeCount(sr::game::Grade::Miss)));
        }

        if (!options.judgeTrace.empty() && !screenshotMode && !calibrateMode) {
            std::ofstream out(options.judgeTrace);
            if (out) {
                out << "note_tick,lane,grade,offset_words,auto\n";
                for (const auto& record : judge.hitRecords()) {
                    out << record.noteTick << ',' << record.lane << ','
                        << sr::game::gradeName(record.grade) << ','
                        << record.offsetWords << ','
                        << (record.autoPlay ? 1 : 0) << '\n';
                }
            }
        }

        if (!fixtureMode && playStarted) {
            const double driftSeconds =
                phaseDriftLastAnchorSeconds - phaseDriftFirstAnchorSeconds;
            double driftSlopeMsPerSecond = 0.0;
            const double n = static_cast<double>(phaseAnchorCount);
            const double denominator = n * phaseDriftSumXX -
                                       phaseDriftSumX * phaseDriftSumX;
            if (phaseAnchorCount > 1 && denominator > 1e-12) {
                driftSlopeMsPerSecond =
                    (n * phaseDriftSumXY - phaseDriftSumX * phaseDriftSumY) /
                    denominator;
            }
            const double driftMs = driftSlopeMsPerSecond * driftSeconds;
            const double driftPpm = driftSlopeMsPerSecond * 1000.0;
            std::cout << std::fixed << std::setprecision(3)
                      << "phase: summary lock=" << (phaseLockApplied ? 1 : 0)
                      << " requested_offset_ms=" << options.startPhaseMs
                      << " anchor_ms=" << phaseLockAnchorMs
                      << " anchor_words=" << phaseLockAnchorWords
                      << " reset_ms=" << phaseLockResetMs
                      << " drift_ms=" << driftMs
                      << " drift_ppm=" << driftPpm
                      << " drift_abs_max_ms=" << phaseDriftMaxAbsMs
                      << " anchors=" << phaseAnchorCount
                      << " delta_hist=" << phaseDeltaHist[0] << ':'
                      << phaseDeltaHist[1] << ':' << phaseDeltaHist[2] << ':'
                      << phaseDeltaHist[3];
            if (phaseScanWidthCount > 0) {
                std::cout << " scan_width_ms_mean="
                          << phaseScanWidthSumMs /
                                 static_cast<double>(phaseScanWidthCount)
                          << " scan_width_ms_min=" << phaseScanWidthMinMs
                          << " scan_width_ms_max=" << phaseScanWidthMaxMs
                          << " scans=" << phaseScanWidthCount;
            }
            std::cout << std::defaultfloat << std::setprecision(6) << std::endl;
        }

        return 0;
    } catch (const std::exception& e) {
        std::cerr << "srplayer: " << e.what() << "\n";
        return 1;
    }
}
