#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace sr::import {

struct UiImportOptions {
    std::filesystem::path gameDir;
    std::filesystem::path outDir;
    std::string language = "en";
};

struct UiImportResult {
    std::filesystem::path uiDir;
    std::size_t textures = 0;
    std::vector<std::string> missing;
};

UiImportResult importUi(const UiImportOptions& options);

} // namespace sr::import
