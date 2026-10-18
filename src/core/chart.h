#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sr {

class SampleTable;

enum class Difficulty {
    Normal = 0,
    Hard = 1,
    Easy = 2,
};

struct ChartNote {
    std::uint64_t timeWords = 0;
    double seconds = 0.0;
    std::string sample;
    std::string key;
    std::string lyric;
    int sampleIndex = -1;
    int lane = -1;
    int lyricIndex = -1;
    bool autoPlay = false;
    bool colored = false;
    bool isLyric = false;
};

struct ChartStats {
    std::size_t noteCount = 0;
    std::size_t lyricCount = 0;
    std::size_t autoCount = 0;
    std::size_t missingSamples = 0;
    std::size_t chordGroups = 0;
    std::size_t maxChord = 0;
    std::map<int, std::size_t> laneCounts;
    std::map<std::string, std::size_t> keyCounts;
};

struct Chart {
    std::vector<ChartNote> events;
    Difficulty difficulty = Difficulty::Hard;
};

Chart parseChart(const std::vector<std::uint8_t>& bytes, Difficulty difficulty, bool autoMode = false);
std::size_t resolveSamples(Chart& chart, const SampleTable& samples);
ChartStats computeStats(const Chart& chart);
std::string chartToCsv(const Chart& chart);
std::string chartSummary(const Chart& chart);
std::string difficultyName(Difficulty difficulty);
bool parseDifficulty(const std::string& text, Difficulty& out);

int laneForChar(char c);
int collapseLane(int lane, Difficulty difficulty);

} // namespace sr
