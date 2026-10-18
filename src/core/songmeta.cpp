#include "core/songmeta.h"

#include "core/hypack.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sr {
namespace {

std::string trim(std::string value) {
    auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    value.erase(value.begin(), std::find_if_not(value.begin(), value.end(), isSpace));
    value.erase(std::find_if_not(value.rbegin(), value.rend(), isSpace).base(), value.end());
    return value;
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

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::vector<std::string> splitCsv(const std::string& line) {
    std::vector<std::string> fields;
    std::string current;
    for (char c : line) {
        if (c == ',') {
            fields.push_back(trim(current));
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    fields.push_back(trim(current));
    return fields;
}

} // namespace

std::string SongId::title(const std::string& language) const {
    std::string key = language;
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    const auto it = sections.find(key);
    if (it != sections.end() && !it->second.empty()) {
        return it->second.front();
    }
    const auto en = sections.find("EN");
    if (en != sections.end() && !en->second.empty()) {
        return en->second.front();
    }
    return code;
}

SongId parseSongId(const std::vector<std::uint8_t>& bytes) {
    SongId result;
    std::string text = removeBom(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    std::istringstream stream(text);
    std::string line;
    std::string section;
    bool headerDone = false;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        line = trim(line);
        if (line.empty()) {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            headerDone = true;
            continue;
        }
        if (!headerDone) {
            if (result.version.empty()) {
                result.version = line;
            } else if (result.code.empty()) {
                result.code = line;
            } else if (result.classInfo.empty() && line.rfind("CLASS=", 0) == 0) {
                result.classInfo = line.substr(6);
            }
            continue;
        }
        if (!section.empty()) {
            result.sections[section].push_back(line);
        }
    }
    return result;
}

std::vector<AnimeEvent> parseAnime(const std::vector<std::uint8_t>& bytes) {
    std::vector<AnimeEvent> events;
    std::string text = removeBom(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    std::istringstream stream(text);
    std::string line;
    std::string section;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const auto comment = line.find("//");
        if (comment != std::string::npos) {
            line.erase(comment);
        }
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }

        auto fields = splitCsv(line);
        if (fields.empty()) {
            continue;
        }

        AnimeEvent event;
        event.section = section;
        std::string first = fields.front();
        if (first.size() > 1 && (first[0] == 'T' || first[0] == 't')) {
            try {
                std::size_t used = 0;
                event.time = std::stod(first.substr(1), &used);
                event.hasTime = (used == first.size() - 1);
            } catch (...) {
                event.hasTime = false;
            }
        }
        if (event.hasTime) {
            fields.erase(fields.begin());
        }
        if (fields.empty()) {
            continue;
        }
        event.command = trim(fields.front());
        fields.erase(fields.begin());
        event.args = std::move(fields);
        events.push_back(std::move(event));
    }
    return events;
}

SampleTable SampleTable::fromHyPack(const std::filesystem::path& keyPak) {
    SampleTable table;
    const HyPack pack = HyPack::open(keyPak);
    for (const auto& entry : pack.entries()) {
        std::string name = entry.name;
        const auto dot = name.find_last_of('.');
        if (dot != std::string::npos) {
            name.erase(dot);
        }
        const std::string key = lower(name);
        if (table.index_.find(key) == table.index_.end()) {
            const int index = static_cast<int>(table.names_.size());
            table.index_[key] = index;
            table.names_.push_back(name);
        }
    }
    return table;
}

int SampleTable::resolve(const std::string& sample) const {
    if (sample.empty() || sample.front() == '@') {
        return -1;
    }
    std::string key = sample;
    const auto dot = key.find_last_of('.');
    if (dot != std::string::npos) {
        key.erase(dot);
    }
    const auto it = index_.find(lower(key));
    if (it == index_.end()) {
        return -1;
    }
    return it->second;
}

SongAssets loadSongAssets(const std::filesystem::path& songDir, const std::string& language) {
    SongAssets assets;
    const auto songPakPath = songDir / "Song.pak";
    const auto keyPakPath = songDir / "Key.pak";
    if (!std::filesystem::exists(songPakPath)) {
        throw std::runtime_error("missing Song.pak: " + songPakPath.string());
    }

    const HyPack songPak = HyPack::open(songPakPath);
    if (songPak.find("Song.ID") != nullptr) {
        assets.id = parseSongId(songPak.read("Song.ID"));
    }

    std::string animeName = "Anime_" + language + ".txt";
    if (songPak.find(animeName) == nullptr) {
        animeName = "Anime_en.txt";
    }
    if (songPak.find(animeName) == nullptr) {
        animeName = "Anime_ja.txt";
    }
    if (songPak.find(animeName) != nullptr) {
        assets.anime = parseAnime(songPak.read(animeName));
    }

    if (std::filesystem::exists(keyPakPath)) {
        assets.samples = SampleTable::fromHyPack(keyPakPath);
    }
    return assets;
}

} // namespace sr
