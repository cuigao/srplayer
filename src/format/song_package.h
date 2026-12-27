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
    int group = -1; // >= 0 for BGANIM
};

struct BackgroundFrameGroup {
    int id = 0;
    std::vector<std::string> images;
    // Extra BGANIM arguments are per-frame durations in 30Hz delta ticks
    // (SR09 group 3 `40, 30`: bg06 40 ticks, bg07 30 ticks, measured from
    // original framebuffer captures). Kept raw for groups/songs without it.
    std::vector<int> extra;
};

struct MouthFrame {
    int index = 0;
    double duration = 0.266;
};

struct MouthAnimation {
    int id = 0;
    std::string file;
    int cellW = 0;
    int cellH = 0;
    bool loop = true;
    std::vector<MouthFrame> frames;
};

struct CharacterCue {
    double time = 0.0;
    int group = 0;
    int transition = 0;
};

struct RandomBackground {
    // Image names relative to bg/ (same convention as groups[].images).
    std::vector<std::string> images;
    double intervalSeconds = 20.0; // 0 = pick one image for the whole song
    double fadeSeconds = 0.7;
    double alpha = 0.8;
    bool blur = true;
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
    std::vector<BackgroundFrameGroup> backgroundGroups;
    std::vector<MouthAnimation> mouths;
    std::vector<CharacterCue> characterCues;
    int characterX = 0;
    int characterY = 0;
    RandomBackground randomBackground;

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
