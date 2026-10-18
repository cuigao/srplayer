#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace sr {

struct SongId {
    std::string version;
    std::string code;
    std::string classInfo;
    std::map<std::string, std::vector<std::string>> sections;

    std::string title(const std::string& language) const;
};

SongId parseSongId(const std::vector<std::uint8_t>& bytes);

struct AnimeEvent {
    std::string section;
    bool hasTime = false;
    double time = 0.0;
    std::string command;
    std::vector<std::string> args;
};

std::vector<AnimeEvent> parseAnime(const std::vector<std::uint8_t>& bytes);

class SampleTable {
public:
    static SampleTable fromHyPack(const std::filesystem::path& keyPak);

    int resolve(const std::string& sample) const;
    std::size_t size() const { return names_.size(); }
    const std::vector<std::string>& names() const { return names_; }

private:
    std::vector<std::string> names_;
    std::unordered_map<std::string, int> index_;
};

struct SongAssets {
    SongId id;
    std::vector<AnimeEvent> anime;
    SampleTable samples;
};

SongAssets loadSongAssets(const std::filesystem::path& songDir, const std::string& language);

} // namespace sr
