#include "app/config.h"

#include "core/json.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace sr::app {
namespace {

std::string readText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return {};
    }
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }
    return text;
}

float numberOr(const json::Value& object, const std::string& key, float fallback) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isNumber()) {
        return fallback;
    }
    return static_cast<float>(value->number);
}

Difficulty difficultyOr(const json::Value& object, const std::string& key,
                        Difficulty fallback) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isString()) {
        return fallback;
    }
    Difficulty parsed = fallback;
    if (parseDifficulty(value->string, parsed)) {
        return parsed;
    }
    return fallback;
}

std::string stringOr(const json::Value& object, const std::string& key,
                     const std::string& fallback) {
    const auto* value = object.find(key);
    return value != nullptr && value->isString() ? value->string : fallback;
}

std::filesystem::path legacyConfigPath() {
    return std::filesystem::current_path() / "local" / "config.json";
}

} // namespace

std::filesystem::path userConfigPath() {
#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA"); appdata != nullptr && *appdata != '\0') {
        return std::filesystem::path(appdata) / "srplayer" / "config.json";
    }
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return std::filesystem::path(home) / "Library" / "Application Support" /
               "srplayer" / "config.json";
    }
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg != nullptr && *xdg != '\0') {
        return std::filesystem::path(xdg) / "srplayer" / "config.json";
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return std::filesystem::path(home) / ".config" / "srplayer" / "config.json";
    }
#endif
    return legacyConfigPath();
}

UserConfig loadUserConfig() {
    UserConfig config;
    std::filesystem::path path = userConfigPath();
    if (!std::filesystem::exists(path)) {
        path = legacyConfigPath();
    }
    if (!std::filesystem::exists(path)) {
        return config;
    }

    try {
        const json::Value root = json::Value::parse(readText(path));
        if (const auto* audio = root.find("audio"); audio != nullptr && audio->isObject()) {
            config.musicVolume = std::clamp(numberOr(*audio, "music_volume", 1.0f), 0.0f, 2.0f);
            config.sampleVolume = std::clamp(numberOr(*audio, "sample_volume", 1.0f), 0.0f, 2.0f);
        }
        if (const auto* input = root.find("input"); input != nullptr && input->isObject()) {
            config.inputOffsetMs = numberOr(*input, "offset_ms", 0.0f);
            config.difficulty = difficultyOr(*input, "difficulty", Difficulty::Hard);
        } else if (const auto* legacyOffset = root.find("input_offset_ms");
                   legacyOffset != nullptr && legacyOffset->isNumber()) {
            config.inputOffsetMs = legacyOffset->number;
        }
        if (const auto* ui = root.find("ui"); ui != nullptr && ui->isObject()) {
            config.uiPack = stringOr(*ui, "pack", "default");
        }
    } catch (const std::exception&) {
        return UserConfig{};
    }
    return config;
}

bool saveUserConfig(const UserConfig& config) {
    const auto path = userConfigPath();
    std::filesystem::create_directories(path.parent_path());

    json::Value root = json::Value::makeObject();
    root["format"] = json::Value::makeString("sr-config/1");

    json::Value audio = json::Value::makeObject();
    audio["music_volume"] = json::Value::makeNumber(config.musicVolume);
    audio["sample_volume"] = json::Value::makeNumber(config.sampleVolume);
    root["audio"] = std::move(audio);

    json::Value input = json::Value::makeObject();
    input["offset_ms"] = json::Value::makeNumber(config.inputOffsetMs);
    input["difficulty"] = json::Value::makeString(difficultyName(config.difficulty));
    root["input"] = std::move(input);

    json::Value ui = json::Value::makeObject();
    ui["pack"] = json::Value::makeString(config.uiPack);
    root["ui"] = std::move(ui);

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }
    out << root.dump(2) << "\n";
    return true;
}

} // namespace sr::app
