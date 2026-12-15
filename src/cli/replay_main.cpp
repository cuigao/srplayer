#include "core/chart.h"
#include "format/song_package.h"
#include "game/freeplay_flow.h"
#include "game/rhythm_judge.h"
#include "game/timeline_clock.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

struct InputEvent {
    std::int64_t tick = 0;
    int lane = -1;
    bool hasWindow = false;
    std::int64_t loTick = 0;
};

struct FixtureFrame {
    std::int64_t audio = 0;
    int delta = 0;
    int state = 3;
};

struct FixtureInput {
    int index = 0;
    int dik = 0;
    int value = 0;
};

int laneForDik(int dik) {
    switch (dik) {
    case 0x1E: return 0;
    case 0x1F: return 1;
    case 0x20: return 2;
    case 0x21: return 3;
    case 0x22: return 8;
    case 0x23: return 9;
    case 0x24: return 4;
    case 0x25: return 5;
    case 0x26: return 6;
    case 0x27: return 7;
    case 0x10: return 10;
    case 0x11: return 11;
    case 0x12: return 12;
    case 0x13: return 13;
    case 0x14: return 18;
    case 0x15: return 19;
    case 0x16: return 14;
    case 0x17: return 15;
    case 0x18: return 16;
    case 0x19: return 17;
    case 0x2C: return 20;
    case 0x2D: return 21;
    case 0x2E: return 22;
    case 0x2F: return 23;
    case 0x30: return 28;
    case 0x31: return 29;
    case 0x32: return 24;
    default: return -1;
    }
}

std::vector<FixtureFrame> loadFixtureFrames(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("cannot open fixture frames " + path.string());
    }
    std::vector<FixtureFrame> frames;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> fields;
        std::string field;
        std::istringstream row(line);
        while (std::getline(row, field, ',')) {
            fields.push_back(field);
        }
        if (fields.size() < 3 || fields[0] == "index") {
            continue;
        }
        FixtureFrame frame;
        frame.audio = std::stoll(fields[1]);
        frame.delta = std::stoi(fields[2]);
        frame.state = fields.size() >= 4 ? std::stoi(fields[3]) : 3;
        frames.push_back(frame);
    }
    return frames;
}

std::vector<FixtureInput> loadFixtureInputs(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("cannot open fixture inputs " + path.string());
    }
    std::vector<FixtureInput> inputs;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> fields;
        std::string field;
        std::istringstream row(line);
        while (std::getline(row, field, ',')) {
            fields.push_back(field);
        }
        if (fields.size() < 3 || fields[0] == "index") {
            continue;
        }
        FixtureInput input;
        input.index = std::stoi(fields[0]);
        input.dik = std::stoi(fields[1]);
        input.value = std::stoi(fields[2]);
        if (input.dik >= 0 && input.dik < 0x100) {
            inputs.push_back(input);
        }
    }
    std::sort(inputs.begin(), inputs.end(),
              [](const FixtureInput& a, const FixtureInput& b) {
                  return a.index < b.index;
              });
    return inputs;
}

void usage() {
    std::cout
        << "srreplay - deterministic rhythm judgement replay\n\n"
        << "usage:\n"
        << "  srreplay --song <dir> [--difficulty hard|normal|easy] [--input <csv>]\n"
        << "  srreplay --song <dir> --frames <csv> [--fixture-inputs <csv>] [--auto-free 1]\n\n"
        << "input CSV:\n"
        << "  tick,key[,lo]\n"
        << "  1000,a\n"
        << "  1000,s\n"
        << "  12000,4,11000   ; Original window [lo, tick]\n\n"
        << "key is a US keyboard character; lane can be used instead of key.\n";
}

std::vector<InputEvent> loadInput(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("cannot open input " + path.string());
    }
    std::vector<InputEvent> events;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> fields;
        std::string field;
        std::istringstream row(line);
        while (std::getline(row, field, ',')) {
            fields.push_back(field);
        }
        if (fields.size() < 2 || fields[0] == "tick") {
            continue;
        }
        InputEvent event;
        event.tick = std::stoll(fields[0]);
        if (!fields[1].empty() && std::isdigit(static_cast<unsigned char>(fields[1][0]))) {
            event.lane = std::stoi(fields[1]);
        } else if (!fields[1].empty()) {
            event.lane = sr::laneForChar(fields[1][0]);
        }
        if (fields.size() >= 3 && !fields[2].empty()) {
            event.hasWindow = true;
            event.loTick = std::stoll(fields[2]);
        }
        if (event.lane >= 0) {
            events.push_back(event);
        }
    }
    std::sort(events.begin(), events.end(),
              [](const InputEvent& a, const InputEvent& b) { return a.tick < b.tick; });
    return events;
}

} // namespace

int main(int argc, char** argv) {
    try {
        std::filesystem::path songPath = "data/songs/demo";
        std::filesystem::path inputPath;
        std::filesystem::path framesPath;
        std::filesystem::path fixtureInputsPath;
        int autoFree = 0;
        sr::Difficulty difficulty = sr::Difficulty::Hard;

        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--song" && i + 1 < argc) {
                songPath = argv[++i];
            } else if (arg == "--input" && i + 1 < argc) {
                inputPath = argv[++i];
            } else if (arg == "--frames" && i + 1 < argc) {
                framesPath = argv[++i];
            } else if (arg == "--fixture-inputs" && i + 1 < argc) {
                fixtureInputsPath = argv[++i];
            } else if (arg == "--auto-free" && i + 1 < argc) {
                autoFree = std::clamp(std::stoi(argv[++i]), 0, 2);
            } else if (arg == "--difficulty" && i + 1 < argc) {
                if (!sr::parseDifficulty(argv[++i], difficulty)) {
                    throw std::runtime_error("invalid difficulty");
                }
            } else if (arg == "--help" || arg == "-h") {
                usage();
                return 0;
            } else {
                throw std::runtime_error("unknown argument: " + arg);
            }
        }

        const sr::format::SongPackage package = sr::format::loadSongPackage(songPath);
        sr::game::RhythmJudge judge;
        judge.load(package, difficulty);

        if (!framesPath.empty()) {
            const auto frames = loadFixtureFrames(framesPath);
            const auto fixtureInputs = fixtureInputsPath.empty()
                ? std::vector<FixtureInput>{}
                : loadFixtureInputs(fixtureInputsPath);
            if (autoFree != 0) {
                judge.setAllAuto(true);
            }
            sr::game::FreePlayConfig config;
            config.autoFree = autoFree;
            config.clock = sr::game::ClockMode::Original;
            sr::game::FreePlayFlow flow;
            flow.startAtPlay(config);
            sr::game::TimelineClock timeline;
            timeline.setMode(sr::game::ClockMode::Original);
            timeline.reset();

            std::size_t inputPos = 0;
            std::vector<int> pending;
            bool escHeld = false;
            std::map<sr::game::Grade, int> counts;
            std::cout << "index,phase,overlay,result,gauge,score,now,delta,skip\n";
            for (std::size_t i = 0; i < frames.size(); ++i) {
                const auto window = timeline.window();
                const auto raw = frames[i].audio;
                const int delta = frames[i].delta;
                const auto before = flow.status();
                std::cout << i << ',' << sr::game::phaseName(before.phase) << ','
                          << before.overlayFrame << ',' << before.resultCode << ','
                          << judge.gauge() << ',' << judge.score() << ','
                          << window.nowWords << ',' << delta << ','
                          << (before.skip ? 1 : 0) << '\n';

                while (inputPos < fixtureInputs.size() &&
                       fixtureInputs[inputPos].index == static_cast<int>(i)) {
                    const int dik = fixtureInputs[inputPos].dik;
                    const bool down = (fixtureInputs[inputPos].value & 0x80) != 0;
                    if (dik == 0x01) {
                        escHeld = down;
                    }
                    if (down) {
                        if (before.phase == sr::game::FreePlayPhase::RetryWait) {
                            if (dik == 0x1C || dik == 0x15 || dik == 0x39) {
                                flow.queueAction(sr::game::FreePlayAction::Retry);
                            } else if (dik == 0x31 || dik == 0x01) {
                                flow.queueAction(sr::game::FreePlayAction::Continue);
                            }
                        } else if (before.phase == sr::game::FreePlayPhase::Play) {
                            const int lane = laneForDik(dik);
                            if (lane >= 0) {
                                pending.push_back(lane);
                            }
                        }
                    }
                    ++inputPos;
                }
                const bool judgeActive =
                    before.phase == sr::game::FreePlayPhase::Play;
                if (judgeActive && timeline.needsUpdate(raw, delta)) {
                    if (delta > 0) {
                        for (const int lane : pending) {
                            const auto result =
                                judge.handleKeyWindow(lane, window.loWords, raw);
                            if (result.has_value()) {
                                ++counts[result->grade];
                                const auto& rec = judge.hitRecords().back();
                                std::cout << "hit," << i << ',' << rec.lane << ','
                                          << rec.noteTick << ','
                                          << sr::game::gradeName(rec.grade) << '\n';
                            }
                        }
                    }
                    // Retail drains DInput on every executed update; a key
                    // consumed on a delta==0 update is not judged later.
                    pending.clear();
                    for (const auto& result : judge.update(window.nowWords)) {
                        if (!result.autoPlay) {
                            ++counts[result.grade];
                        }
                    }
                    timeline.advance(raw, delta);
                } else if (!judgeActive) {
                    pending.clear();
                    if (timeline.needsUpdate(raw, delta)) {
                        timeline.advance(raw, delta);
                    }
                }
                sr::game::FreePlayTickInput tick;
                tick.deltaTicks = delta;
                tick.judgeWords = window.nowWords;
                tick.gauge = judge.gauge();
                tick.streamEnded =
                    frames[i].state == 4 &&
                    before.phase == sr::game::FreePlayPhase::Play;
                tick.escHeld = escHeld;
                flow.tick(tick);
                if (flow.takeRetryRequested()) {
                    judge.load(package, difficulty);
                    judge.setInitial(0, 20);
                    timeline.reset();
                    pending.clear();
                }
            }
            const auto& finalStatus = flow.status();
            std::cout << "final," << sr::game::phaseName(finalStatus.phase) << ','
                      << finalStatus.overlayFrame << ',' << finalStatus.resultCode << ','
                      << judge.gauge() << ',' << judge.score() << ','
                      << (finalStatus.skip ? 1 : 0) << '\n';
            std::cout << "summary,notes=" << judge.noteCount()
                      << ",judged=" << judge.judgedCount()
                      << ",score=" << judge.score()
                      << ",gauge=" << judge.gauge()
                      << ",perfect=" << counts[sr::game::Grade::Perfect]
                      << ",great=" << counts[sr::game::Grade::Great]
                      << ",good=" << counts[sr::game::Grade::Good]
                      << ",miss=" << counts[sr::game::Grade::Miss] << '\n';
            return 0;
        }

        const std::vector<InputEvent> input = inputPath.empty()
            ? std::vector<InputEvent>{}
            : loadInput(inputPath);

        std::map<sr::game::Grade, int> counts;
        int autoCount = 0;
        std::int64_t lastTick = 0;

        for (const InputEvent& event : input) {
            lastTick = event.tick;
            for (const auto& result : judge.update(event.tick)) {
                if (result.autoPlay) {
                    ++autoCount;
                } else {
                    ++counts[result.grade];
                }
            }
            const auto result = event.hasWindow
                ? judge.handleKeyWindow(event.lane, event.loTick, event.tick)
                : judge.handleKey(event.lane, event.tick);
            if (result.has_value()) {
                ++counts[result->grade];
                std::cout << event.tick << ',' << event.lane << ','
                          << sr::game::gradeName(result->grade) << ','
                          << result->sample << '\n';
            }
        }

        std::int64_t endTick = lastTick;
        for (const auto& note : package.notes) {
            endTick = std::max(endTick, note.tick);
        }
        for (const auto& result : judge.update(endTick + 9409)) {
            if (result.autoPlay) {
                ++autoCount;
            } else {
                ++counts[result.grade];
            }
        }

        std::cout << "notes=" << judge.noteCount()
                  << " judged=" << judge.judgedCount()
                  << " score=" << judge.score()
                  << " gauge=" << judge.gauge()
                  << " streak=" << judge.perfectStreak()
                  << " auto=" << autoCount
                  << " perfect=" << counts[sr::game::Grade::Perfect]
                  << " great=" << counts[sr::game::Grade::Great]
                  << " good=" << counts[sr::game::Grade::Good]
                  << " miss=" << counts[sr::game::Grade::Miss]
                  << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "srreplay: " << e.what() << '\n';
        return 1;
    }
}
