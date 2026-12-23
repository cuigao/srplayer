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

int intOr(const json::Value& object, const std::string& key, int fallback) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isNumber()) {
        return fallback;
    }
    return static_cast<int>(value->number);
}

bool boolOr(const json::Value& object, const std::string& key, bool fallback) {
    const auto* value = object.find(key);
    if (value == nullptr) {
        return fallback;
    }
    if (value->isBool()) {
        return value->boolean;
    }
    if (value->isNumber()) {
        return value->number != 0.0;
    }
    return fallback;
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

int wordModeOr(const json::Value& option) {
    const auto* value = option.find("word_mode");
    if (value == nullptr) {
        return 1;
    }
    if (value->isNumber()) {
        return std::clamp(static_cast<int>(value->number), 0, 2);
    }
    if (!value->isString()) {
        return 1;
    }
    const std::string& mode = value->string;
    if (mode == "off" || mode == "OFF" || mode == "nothing") {
        return 0;
    }
    if (mode == "normal" || mode == "NORMAL") {
        return 1;
    }
    if (mode == "high_quality" || mode == "HIGHQUALITY" || mode == "hq") {
        return 2;
    }
    return 1;
}

int effectModeOr(const json::Value& option) {
    const auto* value = option.find("effect_mode");
    if (value == nullptr) {
        return 0;
    }
    if (value->isNumber()) {
        return std::clamp(static_cast<int>(value->number), 0, 1);
    }
    if (value->isString() && (value->string == "simple" || value->string == "Simple" ||
                              value->string == "SIMPLE")) {
        return 1;
    }
    return 0;
}

const char* wordModeJson(int mode) {
    switch (mode) {
    case 0: return "off";
    case 1: return "normal";
    default: return "high_quality";
    }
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

UserConfig loadUserConfig(const std::filesystem::path& path) {
    UserConfig config;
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
            config.difficulty = difficultyOr(*input, "difficulty", Difficulty::Normal);
        } else if (const auto* legacyOffset = root.find("input_offset_ms");
                   legacyOffset != nullptr && legacyOffset->isNumber()) {
            config.inputOffsetMs = legacyOffset->number;
        }
        if (const auto* ui = root.find("ui"); ui != nullptr && ui->isObject()) {
            config.uiPack = stringOr(*ui, "pack", "default");
        }
        if (const auto* option = root.find("option"); option != nullptr && option->isObject()) {
            config.bgmVolume = std::clamp(intOr(*option, "bgm_volume", 70), 0, 100);
            config.voiceVolume = std::clamp(intOr(*option, "voice_volume", 100), 0, 100);
            config.seVolume = std::clamp(intOr(*option, "se_volume", 100), 0, 100);
            config.rearVolume = std::clamp(intOr(*option, "rear_volume", 90), 0, 100);
            config.mainVolume = std::clamp(intOr(*option, "main_volume", 100), 0, 100);
            config.keyVolume = std::clamp(intOr(*option, "key_volume", 100), 0, 100);
            config.windowMode = boolOr(*option, "window_mode", true);
            config.textSpeed = std::clamp(intOr(*option, "text_speed", 100), 0, 100);
            config.windowTransparency =
                std::clamp(intOr(*option, "window_transparency", 25), 0, 100);
            config.autoPlayWait =
                std::clamp(intOr(*option, "auto_play_wait", 2000), 0, 60000);
            config.effectMode = effectModeOr(*option);
            config.showPlaceName = boolOr(*option, "show_place_name", false);
            config.autoAdv = boolOr(*option, "auto_adv", false);
            config.autoFree = boolOr(*option, "auto_free", false);
            config.wordMode = wordModeOr(*option);
            config.anime = boolOr(*option, "anime", true);
            // Music Action Main Sound / KeyBoard are the canonical Free Play
            // gains. Legacy files without these fields keep audio.music_volume
            // and audio.sample_volume untouched.
            if (const auto* main = option->find("main_volume");
                main != nullptr && main->isNumber()) {
                config.musicVolume =
                    static_cast<float>(std::clamp(config.mainVolume, 0, 100)) / 100.0f;
            }
            if (const auto* key = option->find("key_volume");
                key != nullptr && key->isNumber()) {
                config.sampleVolume =
                    static_cast<float>(std::clamp(config.keyVolume, 0, 100)) / 100.0f;
            }
        }
    } catch (const std::exception&) {
        return UserConfig{};
    }
    return config;
}

UserConfig loadUserConfig() {
    std::filesystem::path path = userConfigPath();
    if (!std::filesystem::exists(path)) {
        path = legacyConfigPath();
    }
    return loadUserConfig(path);
}

bool saveUserConfig(const UserConfig& config, const std::filesystem::path& path) {
    std::filesystem::create_directories(path.parent_path());

    // Start from the existing document when it is valid JSON so unknown
    // top-level and nested keys survive a save (Reader and Option writes share
    // this file). A corrupt/unreadable file is replaced by a fresh document.
    json::Value root = json::Value::makeObject();
    if (std::filesystem::exists(path)) {
        try {
            json::Value existing = json::Value::parse(readText(path));
            if (existing.isObject()) {
                root = std::move(existing);
            }
        } catch (const std::exception&) {
            root = json::Value::makeObject();
        }
    }
    const auto ensureObject = [&root](const char* key) -> json::Value& {
        json::Value& value = root[key];
        if (!value.isObject()) {
            value = json::Value::makeObject();
        }
        return value;
    };

    root["format"] = json::Value::makeString("sr-config/1");

    json::Value& audio = ensureObject("audio");
    audio["music_volume"] = json::Value::makeNumber(config.musicVolume);
    audio["sample_volume"] = json::Value::makeNumber(config.sampleVolume);

    json::Value& input = ensureObject("input");
    input["offset_ms"] = json::Value::makeNumber(config.inputOffsetMs);
    input["difficulty"] = json::Value::makeString(difficultyName(config.difficulty));

    json::Value& ui = ensureObject("ui");
    ui["pack"] = json::Value::makeString(config.uiPack);

    json::Value& option = ensureObject("option");
    option["bgm_volume"] = json::Value::makeNumber(config.bgmVolume);
    option["voice_volume"] = json::Value::makeNumber(config.voiceVolume);
    option["se_volume"] = json::Value::makeNumber(config.seVolume);
    option["rear_volume"] = json::Value::makeNumber(config.rearVolume);
    option["main_volume"] = json::Value::makeNumber(config.mainVolume);
    option["key_volume"] = json::Value::makeNumber(config.keyVolume);
    option["window_mode"] = json::Value::makeBool(config.windowMode);
    option["text_speed"] = json::Value::makeNumber(config.textSpeed);
    option["window_transparency"] = json::Value::makeNumber(config.windowTransparency);
    option["auto_play_wait"] = json::Value::makeNumber(config.autoPlayWait);
    option["effect_mode"] = json::Value::makeString(config.effectMode == 0 ? "normal" : "simple");
    option["show_place_name"] = json::Value::makeBool(config.showPlaceName);
    option["auto_adv"] = json::Value::makeBool(config.autoAdv);
    option["auto_free"] = json::Value::makeBool(config.autoFree);
    option["word_mode"] = json::Value::makeString(wordModeJson(config.wordMode));
    option["anime"] = json::Value::makeBool(config.anime);

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }
    out << root.dump(2) << "\n";
    return true;
}

bool saveUserConfig(const UserConfig& config) {
    return saveUserConfig(config, userConfigPath());
}

} // namespace sr::app
