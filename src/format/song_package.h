#pragma once

#include "core/json.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace sr::format {

inline constexpr std::int64_t kTickRate = 88200;

struct PackageNote {
    std::int64_t tick = 0;
    double time = 0.0;
    std::string sample;
    std::string key;
    int lane = -1;
    bool hasAuto = false;
    bool autoPlay = false;
};

struct LyricLine {
    std::int64_t tick = 0;
    double time = 0.0;
    std::string text;
};

struct AnimeCue {
    double time = 0.0;
    std::string image;
    int transition = 0;
};

struct SongPackage {
    std::filesystem::path root;
    json::Value manifest;

    std::string id;
    std::map<std::string, std::string> titles;
    std::map<std::string, std::string> subtitles;
    std::map<std::string, std::string> artists;

    std::string audioFile;
    std::int64_t tickRate = kTickRate;
    std::int64_t offsetTicks = 0;

    std::string hardChart;
    std::map<std::string, std::string> charts;

    std::string samplesDir;
    std::map<std::string, std::string> lyricsFiles;
    std::map<std::string, std::vector<LyricLine>> lyrics;

    std::string backgroundBase;
    std::string animeFile;
    std::vector<AnimeCue> anime;

    std::string uiPack;

    std::vector<PackageNote> notes;
};

struct Issue {
    bool error = false;
    std::string message;
};

struct ValidationReport {
    std::vector<Issue> issues;

    bool ok() const {
        for (const auto& issue : issues) {
            if (issue.error) {
                return false;
            }
        }
        return true;
    }

    std::size_t errorCount() const;
    std::size_t warningCount() const;
};

SongPackage loadSongPackage(const std::filesystem::path& root, const std::string& language = "en");
ValidationReport validateSongPackage(const SongPackage& package);
ValidationReport validateSongDirectory(const std::filesystem::path& root, const std::string& language = "en");

std::filesystem::path resolveInside(const std::filesystem::path& root, const std::string& relative);

} // namespace sr::format
