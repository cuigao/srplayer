#include "core/chart.h"

#include "core/songmeta.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace sr {
namespace {

std::string trim(std::string value) {
    auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    value.erase(value.begin(), std::find_if_not(value.begin(), value.end(), isSpace));
    value.erase(std::find_if_not(value.rbegin(), value.rend(), isSpace).base(), value.end());
    return value;
}

std::vector<std::string> splitCsv(const std::string& line) {
    std::vector<std::string> fields;
    std::string current;
    for (char c : line) {
        if (c == ',') {
            fields.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    fields.push_back(current);
    return fields;
}

std::uint64_t parseU64(const std::string& text) {
    const std::string value = trim(text);
    std::uint64_t result = 0;
    const auto* begin = value.data();
    const auto* end = value.data() + value.size();
    const auto parsed = std::from_chars(begin, end, result);
    if (parsed.ec != std::errc() || parsed.ptr != end) {
        throw std::runtime_error("chart: bad integer field: " + value);
    }
    return result;
}

double parseDouble(const std::string& text) {
    const std::string value = trim(text);
    std::size_t used = 0;
    const double result = std::stod(value, &used);
    if (used != value.size()) {
        throw std::runtime_error("chart: bad float field: " + value);
    }
    return result;
}

std::string csvEscape(const std::string& value) {
    if (value.find_first_of(",\"\r\n") == std::string::npos) {
        return value;
    }
    std::string out;
    out.push_back('"');
    for (char c : value) {
        if (c == '"') {
            out.push_back('"');
        }
        out.push_back(c);
    }
    out.push_back('"');
    return out;
}

std::string removeBom(std::string text) {
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }
    return text;
}

} // namespace

int laneForChar(char c) {
    const unsigned char u = static_cast<unsigned char>(c);
    switch (u) {
    case 'a': case 'A': return 0;
    case 's': case 'S': return 1;
    case 'd': case 'D': return 2;
    case 'f': case 'F': return 3;
    case 'g': case 'G': return 8;
    case 'h': case 'H': return 9;
    case 'j': case 'J': return 4;
    case 'k': case 'K': return 5;
    case 'l': case 'L': return 6;
    case ';': case '+': return 7;
    case 'q': case 'Q': return 10;
    case 'w': case 'W': return 11;
    case 'e': case 'E': return 12;
    case 'r': case 'R': return 13;
    case 't': case 'T': return 18;
    case 'y': case 'Y': return 19;
    case 'u': case 'U': return 14;
    case 'i': case 'I': return 15;
    case 'o': case 'O': return 16;
    case 'p': case 'P': return 17;
    case 'z': case 'Z': return 20;
    case 'x': case 'X': return 21;
    case 'c': case 'C': return 22;
    case 'v': case 'V': return 23;
    case 'b': case 'B': return 28;
    case 'n': case 'N': return 29;
    case 'm': case 'M': return 24;
    case ',': case '<': return 25;
    case '.': case '>': return 26;
    case '/': case '?': return 27;
    default: return -1;
    }
}

int collapseLane(int lane, Difficulty difficulty) {
    if (difficulty == Difficulty::Hard) {
        return lane;
    }
    lane %= 10;
    if (lane > 7) {
        lane -= 5;
    }
    return lane;
}

std::string difficultyName(Difficulty difficulty) {
    switch (difficulty) {
    case Difficulty::Normal: return "normal";
    case Difficulty::Hard: return "hard";
    case Difficulty::Easy: return "easy";
    }
    return "unknown";
}

bool parseDifficulty(const std::string& text, Difficulty& out) {
    std::string value = text;
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (value == "normal" || value == "0") {
        out = Difficulty::Normal;
        return true;
    }
    if (value == "hard" || value == "1") {
        out = Difficulty::Hard;
        return true;
    }
    if (value == "easy" || value == "2") {
        out = Difficulty::Easy;
        return true;
    }
    return false;
}

Chart parseChart(const std::vector<std::uint8_t>& bytes, Difficulty difficulty, bool autoMode) {
    std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    text = removeBom(std::move(text));

    Chart chart;
    chart.difficulty = difficulty;

    std::istringstream stream(text);
    std::string line;
    int lyricIndex = 0;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }

        const auto fields = splitCsv(line);
        if (fields.size() < 4) {
            continue;
        }
        if (trim(fields[0]).empty()) {
            continue;
        }

        ChartNote note;
        note.timeWords = parseU64(fields[0]);
        note.seconds = parseDouble(fields[1]);
        note.sample = trim(fields[2]);
        note.key = trim(fields[3]);

        if (!note.sample.empty() && note.sample[0] == '@') {
            note.isLyric = true;
            note.key.clear();
            // Retail song.txt lyric rows are:
            //   time_words,seconds,@LANG,text,
            // where `text` itself contains arbitrary commas. splitCsv() splits
            // the whole line, so fields[3] only holds the text up to its first
            // comma. Recover the remainder after the third comma and strip
            // only the single trailing field delimiter.
            std::size_t pos = 0;
            std::size_t third = std::string::npos;
            for (int i = 0; i < 3; ++i) {
                pos = line.find(',', pos);
                if (pos == std::string::npos) {
                    break;
                }
                ++pos;
                if (i == 2) {
                    third = pos;
                }
            }
            std::string lyric =
                third == std::string::npos ? std::string{} : line.substr(third);
            if (!lyric.empty() && lyric.back() == ',') {
                lyric.pop_back();
            }
            note.lyric = std::move(lyric);
            note.lyricIndex = lyricIndex++;
            note.lane = -1;
            note.autoPlay = false;
            note.colored = false;
            chart.events.push_back(std::move(note));
            continue;
        }

        if (note.key.empty()) {
            note.lane = -1;
        } else {
            note.lane = laneForChar(note.key[0]);
        }

        if (note.lane >= 0) {
            note.lane = collapseLane(note.lane, difficulty);
        }

        note.autoPlay = autoMode ||
                        (difficulty == Difficulty::Easy && (note.lane < 2 || note.lane > 5));
        note.colored = !note.autoPlay;
        chart.events.push_back(std::move(note));
    }

    return chart;
}

std::size_t resolveSamples(Chart& chart, const SampleTable& samples) {
    std::size_t missing = 0;
    for (auto& event : chart.events) {
        if (event.isLyric) {
            event.sampleIndex = -1;
            continue;
        }
        event.sampleIndex = samples.resolve(event.sample);
        if (event.sampleIndex < 0) {
            ++missing;
        }
    }
    return missing;
}

ChartStats computeStats(const Chart& chart) {
    ChartStats stats;
    std::map<std::uint64_t, std::size_t> timeCounts;
    std::set<std::string> keys;

    for (const auto& event : chart.events) {
        if (event.isLyric) {
            ++stats.lyricCount;
            continue;
        }
        ++stats.noteCount;
        if (event.autoPlay) {
            ++stats.autoCount;
        }
        if (event.sampleIndex < 0) {
            ++stats.missingSamples;
        }
        if (event.lane >= 0) {
            ++stats.laneCounts[event.lane];
        }
        if (!event.key.empty()) {
            ++stats.keyCounts[event.key];
            keys.insert(event.key);
        }
        ++timeCounts[event.timeWords];
    }

    for (const auto& [time, count] : timeCounts) {
        (void)time;
        if (count > 1) {
            ++stats.chordGroups;
            stats.maxChord = std::max(stats.maxChord, count);
        }
    }

    return stats;
}

std::string chartToCsv(const Chart& chart) {
    std::ostringstream out;
    out << "kind,time_words,seconds,sample,sample_index,key,lane,auto,colored,text\n";
    for (const auto& event : chart.events) {
        out << (event.isLyric ? "lyric" : "note") << ','
            << event.timeWords << ','
            << event.seconds << ','
            << csvEscape(event.sample) << ','
            << event.sampleIndex << ','
            << csvEscape(event.key) << ','
            << event.lane << ','
            << (event.autoPlay ? 1 : 0) << ','
            << (event.colored ? 1 : 0) << ','
            << csvEscape(event.lyric) << '\n';
    }
    return out.str();
}

std::string chartSummary(const Chart& chart) {
    const ChartStats stats = computeStats(chart);
    std::ostringstream out;
    out << "difficulty=" << difficultyName(chart.difficulty) << '\n';
    out << "notes=" << stats.noteCount << '\n';
    out << "lyrics=" << stats.lyricCount << '\n';
    out << "auto=" << stats.autoCount << '\n';
    out << "missing_samples=" << stats.missingSamples << '\n';
    out << "chord_groups=" << stats.chordGroups << '\n';
    out << "max_chord=" << stats.maxChord << '\n';
    out << "keys=" << stats.keyCounts.size() << '\n';
    out << "lanes=";
    bool first = true;
    for (const auto& [lane, count] : stats.laneCounts) {
        if (!first) {
            out << ',';
        }
        first = false;
        out << lane << ':' << count;
    }
    out << '\n';
    return out.str();
}

} // namespace sr
