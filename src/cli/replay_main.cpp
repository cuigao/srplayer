#include "core/chart.h"
#include "format/song_package.h"
#include "game/rhythm_judge.h"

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

void usage() {
    std::cout
        << "srreplay - deterministic rhythm judgement replay\n\n"
        << "usage:\n"
        << "  srreplay --song <dir> [--difficulty hard|normal|easy] [--input <csv>]\n\n"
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
        sr::Difficulty difficulty = sr::Difficulty::Hard;

        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--song" && i + 1 < argc) {
                songPath = argv[++i];
            } else if (arg == "--input" && i + 1 < argc) {
                inputPath = argv[++i];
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
