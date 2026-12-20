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
    Difficulty difficulty = Difficulty::Hard;
    std::string uiPack = "default";

    // Option / ConfigMenu values. Defaults mirror the original ConfigMenu
    // screen (SR.exe 1.0.0.3) and are stored under "option" in config.json.
    int bgmVolume = 70;
    int voiceVolume = 100;
    int seVolume = 100;
    int rearVolume = 90;
    int mainVolume = 100;
    int keyVolume = 100;
    bool windowMode = true;      // true = Window, false = Full
    int textSpeed = 65;
    int windowTransparency = 65;
    int autoPlayWait = 1500;
    int effectMode = 0;          // 0 = Normal, 1 = Simple
    bool showPlaceName = false;  // false = OFF, true = ON
    bool autoAdv = true;
    bool autoFree = false;
    int wordMode = 2;            // 0 = OFF, 1 = Normal, 2 = Hi-Quality
    bool anime = true;
};

std::filesystem::path userConfigPath();
UserConfig loadUserConfig();
UserConfig loadUserConfig(const std::filesystem::path& path);
bool saveUserConfig(const UserConfig& config);
bool saveUserConfig(const UserConfig& config, const std::filesystem::path& path);

} // namespace sr::app
