#pragma once

#include "core/chart.h"

#include <filesystem>
#include <string>

namespace sr::app {

struct UserConfig {
    // Legacy/effective values consumed by the reader.
    float musicVolume = 1.0f;
    float sampleVolume = 1.0f;
    double inputOffsetMs = 0.0;
    Difficulty difficulty = Difficulty::Normal;
    std::string uiPack = "default";

    // Option / ConfigMenu factory defaults observed with no SR.ini present
    // (fresh original ConfigMenu screen; SR.exe 1.0.0.3) and stored under
    // "option" in config.json.
    int bgmVolume = 70;
    int voiceVolume = 100;
    int seVolume = 100;
    int rearVolume = 90;
    int mainVolume = 100;
    int keyVolume = 100;
    bool windowMode = true;      // true = Window, false = Full
    int textSpeed = 100;
    int windowTransparency = 25;
    int autoPlayWait = 2000;
    int effectMode = 0;          // 0 = Normal, 1 = Simple
    bool showPlaceName = false;  // false = OFF, true = ON
    bool autoAdv = false;
    bool autoFree = false;
    int wordMode = 1;            // 0 = OFF, 1 = Normal, 2 = Hi-Quality
    bool anime = true;
};

std::filesystem::path userConfigPath();
UserConfig loadUserConfig();
UserConfig loadUserConfig(const std::filesystem::path& path);
bool saveUserConfig(const UserConfig& config);
bool saveUserConfig(const UserConfig& config, const std::filesystem::path& path);

} // namespace sr::app
