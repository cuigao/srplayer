#pragma once

#include "ui/ui_pack.h"

#include <filesystem>
#include <string>

// Bridges the neutral layout (sr-layout/1) into the UI pack's widget rectangles.
//
// The UI pack still owns sprites, fonts and colours; layout.json owns geometry.
// When layout.json is missing the pack keeps the rectangles from ui.json.
namespace sr::ui {

// Applies the layout at `path`. Returns false (and sets `error`) on parse errors.
bool applyLayoutFile(UiPack& pack, const std::filesystem::path& path,
                     std::string* error = nullptr);

// Convenience: applies `<pack.root>/layout.json` if it exists.
bool applyLayoutIfPresent(UiPack& pack, std::string* error = nullptr);

} // namespace sr::ui
