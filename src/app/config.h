#pragma once

#include "core/chart.h"

#include <filesystem>
#include <string>

namespace sr::app {

struct UserConfig {
    float musicVolume = 1.0f;
    float sampleVolume = 1.0f;
    double inputOffsetMs = 0.0;
    Difficulty difficulty = Difficulty::Hard;
    std::string uiPack = "default";
};

std::filesystem::path userConfigPath();
UserConfig loadUserConfig();
bool saveUserConfig(const UserConfig& config);

} // namespace sr::app
