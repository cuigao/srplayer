#pragma once

#include <filesystem>
#include <string>

namespace sr::import {

struct ImportOptions {
    std::filesystem::path gameDir;
    std::string songId;
    std::filesystem::path outDir;
    std::string language = "en";
};

struct ImportResult {
    std::filesystem::path songDir;
    std::size_t notes = 0;
    std::size_t lyrics = 0;
    std::size_t samples = 0;
    std::size_t images = 0;
    std::size_t sourceFiles = 0;
    std::size_t skipped = 0;
};

ImportResult importSong(const ImportOptions& options);

} // namespace sr::import
