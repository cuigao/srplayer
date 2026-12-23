#include "app/song_catalog.h"

#include "core/json.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace sr::app {
namespace {

std::string readText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return {};
    }
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

std::string pickLocalized(const json::Value* value, const std::string& language) {
    if (value == nullptr || !value->isObject()) {
        return {};
    }
    for (const char* key : {language.c_str(), "en", "ja", "zh", "cn"}) {
        const json::Value* item = value->find(key);
        if (item != nullptr && item->isString() && !item->string.empty()) {
            return item->string;
        }
    }
    for (const auto& [key, item] : value->object) {
        (void)key;
        if (item.isString() && !item.string.empty()) {
            return item.string;
        }
    }
    return {};
}

std::string pickArtist(const json::Value* artist) {
    if (artist == nullptr || !artist->isObject()) {
        return {};
    }
    for (const char* key : {"composer", "vocal", "arranger", "lyricist"}) {
        const json::Value* item = artist->find(key);
        if (item != nullptr && item->isString() && !item->string.empty()) {
            return item->string;
        }
    }
    return {};
}

std::vector<std::string> menuArtSuffixes(const std::string& language) {
    std::vector<std::string> suffixes;
    auto add = [&](const std::string& value) {
        if (!value.empty() &&
            std::find(suffixes.begin(), suffixes.end(), value) == suffixes.end()) {
            suffixes.push_back(value);
        }
    };
    if (language == "zh") {
        add("cn");
    }
    add(language);
    add("cn");
    add("zh");
    add("en");
    add("ja");
    return suffixes;
}

std::string resolveMenuArt(const json::Value& manifest,
                           const std::filesystem::path& root,
                           const std::string& category, const char* fallbackPrefix,
                           const std::string& language) {
    const auto* menuArt = manifest.find("menu_art");
    const json::Value* artCategory = nullptr;
    if (menuArt != nullptr && menuArt->isObject()) {
        artCategory = menuArt->find(category);
    }
    for (const auto& suffix : menuArtSuffixes(language)) {
        std::string relative;
        if (artCategory != nullptr && artCategory->isObject()) {
            const auto* value = artCategory->find(suffix);
            if (value != nullptr && value->isString() && !value->string.empty()) {
                relative = value->string;
            }
        }
        if (relative.empty()) {
            relative = std::string("bg/") + fallbackPrefix + "_" + suffix + ".png";
        }
        if (std::filesystem::exists(root / relative)) {
            return relative;
        }
    }
    return {};
}

bool chartPresent(const json::Value* charts, const char* difficulty) {    if (charts == nullptr || !charts->isObject()) {
        return false;
    }
    const json::Value* item = charts->find(difficulty);
    return item != nullptr && item->isString() && !item->string.empty();
}

} // namespace

std::vector<SongEntry> scanSongCatalog(const std::filesystem::path& root,
                                       const std::string& language) {
    std::vector<SongEntry> songs;
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec)) {
        return songs;
    }

    for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
        if (ec || !entry.is_directory()) {
            continue;
        }
        const auto manifestPath = entry.path() / "song.json";
        if (!std::filesystem::exists(manifestPath, ec)) {
            continue;
        }
        try {
            const json::Value manifest = json::Value::parse(readText(manifestPath));
            if (!manifest.isObject()) {
                continue;
            }
            SongEntry song;
            song.dir = entry.path();
            const json::Value* id = manifest.find("id");
            song.id = (id != nullptr && id->isString()) ? id->string
                                                       : entry.path().filename().string();
            song.title = pickLocalized(manifest.find("title"), language);
            if (song.title.empty()) {
                song.title = song.id;
            }
            song.artist = pickArtist(manifest.find("artist"));
            song.menuTitle = resolveMenuArt(manifest, entry.path(), "title", "songtitle", language);
            song.menuData = resolveMenuArt(manifest, entry.path(), "data", "songdata", language);
            song.menuName = resolveMenuArt(manifest, entry.path(), "name", "songname", language);
            song.menuBackground =
                resolveMenuArt(manifest, entry.path(), "background", "songbg", language);
            const json::Value* charts = manifest.find("charts");
            song.hard = chartPresent(charts, "hard");
            // Original song packages only ship the hard chart; Normal/Easy
            // are produced from it by the engine's lane-collapse/Auto rules.
            // A null or missing entry therefore means "derived", not absent.
            const bool derivedFromHard = song.hard;
            song.normal = chartPresent(charts, "normal") || derivedFromHard;
            song.easy = chartPresent(charts, "easy") || derivedFromHard;
            songs.push_back(std::move(song));
        } catch (...) {
            // Skip malformed packages.
        }
    }

    std::sort(songs.begin(), songs.end(), [](const SongEntry& a, const SongEntry& b) {
        return a.id < b.id;
    });
    return songs;
}

} // namespace sr::app
