#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace sr::app {

struct SongEntry {
    std::filesystem::path dir;
    std::string id;
    std::string title;
    std::string artist;
    bool hard = false;
    bool normal = false;
    bool easy = false;
    std::string menuTitle;
    std::string menuData;
    std::string menuName;
    std::string menuBackground;

    bool playable() const { return hard || normal || easy; }
};

// Scans <root>/*/song.json. Malformed packages are skipped.
std::vector<SongEntry> scanSongCatalog(const std::filesystem::path& root,
                                       const std::string& language = "en");

} // namespace sr::app
