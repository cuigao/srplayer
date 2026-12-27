#pragma once

#include <filesystem>
#include <string>

namespace sr::import {

struct ImportOptions {
    std::filesystem::path gameDir;
    std::string songId;
    std::filesystem::path outDir;
    std::string language = "en";
    // When non-empty, import a LinOuyang song-editor export directory or zip
    // (loose song.txt/song.ogg/Key/Song/Bg) instead of a retail HyPack.
    std::filesystem::path editorSongPath;
    std::string editorId;
};

struct ImportResult {
    std::filesystem::path songDir;
    std::size_t notes = 0;
    std::size_t lyrics = 0;
    std::size_t samples = 0;
    std::size_t images = 0;
    std::size_t sourceFiles = 0;
    std::size_t skipped = 0;
    std::size_t randomBackgroundImages = 0;
};

ImportResult importSong(const ImportOptions& options);
ImportResult importEditorSong(const ImportOptions& options);

} // namespace sr::import
