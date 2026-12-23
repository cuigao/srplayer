#include "app/option_state.h"

#include <algorithm>
#include <string>

namespace sr::app {

const std::vector<OptionButtonSpec>& optionButtons() {
    static const std::vector<OptionButtonSpec> buttons = {
        // System (left top)
        {"normal_set_system", 486, 79, 1, 3},
        {"display_window", 437, 243, 0, 1},
        {"display_full", 331, 243, 0, 0},
        // Music Action (right)
        {"normal_set_music", 1046, 79, 1, 3},
        {"auto_adv_on", 891, 214, 0, 4},
        {"auto_adv_off", 997, 214, 0, 5},
        {"auto_free_on", 891, 260, 0, 4},
        {"auto_free_off", 997, 260, 0, 5},
        {"rank_easy", 851, 348, 1, 0},
        {"rank_normal", 962, 348, 0, 2},
        {"rank_hard", 1073, 348, 1, 1},
        {"word_normal", 851, 435, 0, 2},
        {"word_high_quality", 962, 435, 1, 2},
        {"word_off", 1073, 435, 0, 5},
        {"anime_on", 891, 521, 0, 4},
        {"anime_off", 997, 521, 0, 5},
        // Adventure (left bottom)
        {"normal_set_adventure", 486, 351, 1, 3},
        {"effect_normal", 331, 568, 0, 2},
        {"effect_simple", 437, 568, 0, 3},
        {"place_on", 331, 615, 0, 4},
        {"place_off", 437, 615, 0, 5},
        // Back/return
        {"back", 1046, 629, 1, 4},
    };
    return buttons;
}

const std::vector<OptionSliderSpec>& optionSliders() {
    // All sliders share the original 163 px knob travel (base = trackX - 1,
    // floor(position * 163 / range)). The speed slider is inverted: its
    // display position is (100 - UserTextSpeed), as in 0x43DBF1 / 0x43ECE0.
    static const std::vector<OptionSliderSpec> sliders = {
        {"bgm", 335, 138, 163, 0, 100, 5, true, false, false},
        {"voice", 335, 164, 163, 0, 100, 5, true, false, false},
        {"se", 335, 190, 163, 0, 100, 5, true, false, false},
        {"rear", 335, 215, 163, 0, 100, 5, true, false, false},
        {"main", 895, 151, 163, 0, 100, 5, true, true, false},
        {"key", 895, 176, 163, 0, 100, 5, true, true, false},
        {"speed", 335, 408, 163, 0, 100, 5, false, false, true},
        {"transparency", 335, 493, 163, 0, 100, 5, true, false, false},
        {"autoplay", 335, 539, 163, 0, 5000, 100, true, false, false},
    };
    return sliders;
}

const OptionButtonSpec* findOptionButton(const std::string& id) {
    for (const auto& button : optionButtons()) {
        if (id == button.id) {
            return &button;
        }
    }
    return nullptr;
}

const OptionSliderSpec* findOptionSlider(const std::string& id) {
    for (const auto& slider : optionSliders()) {
        if (id == slider.id) {
            return &slider;
        }
    }
    return nullptr;
}

int optionSliderValue(const UserConfig& config, const OptionSliderSpec& spec) {
    const std::string id = spec.id;
    if (id == "bgm") return config.bgmVolume;
    if (id == "voice") return config.voiceVolume;
    if (id == "se") return config.seVolume;
    if (id == "rear") return config.rearVolume;
    if (id == "main") return config.mainVolume;
    if (id == "key") return config.keyVolume;
    if (id == "speed") return config.textSpeed;
    if (id == "transparency") return config.windowTransparency;
    if (id == "autoplay") return config.autoPlayWait;
    return spec.minValue;
}

void setOptionSliderValue(UserConfig& config, const OptionSliderSpec& spec, int value) {
    value = std::clamp(value, spec.minValue, spec.maxValue);
    const std::string id = spec.id;
    if (id == "bgm") config.bgmVolume = value;
    else if (id == "voice") config.voiceVolume = value;
    else if (id == "se") config.seVolume = value;
    else if (id == "rear") config.rearVolume = value;
    else if (id == "main") config.mainVolume = value;
    else if (id == "key") config.keyVolume = value;
    else if (id == "speed") config.textSpeed = value;
    else if (id == "transparency") config.windowTransparency = value;
    else if (id == "autoplay") config.autoPlayWait = value;
    syncOptionAudioVolumes(config);
}

int optionSliderKnobX(const OptionSliderSpec& spec, int value) {
    value = std::clamp(value, spec.minValue, spec.maxValue);
    const int range = std::max(1, spec.maxValue - spec.minValue);
    const int position = spec.inverted ? (spec.maxValue - value) : (value - spec.minValue);
    const int base = spec.trackX - 1;
    return base + position * spec.span / range;
}

int optionSliderValueFromX(const OptionSliderSpec& spec, int mouseX) {
    const int range = std::max(1, spec.maxValue - spec.minValue);
    const int local = std::clamp(mouseX - (spec.trackX - 1), 0, spec.span);
    const int position = local * range / spec.span;
    return spec.inverted ? spec.maxValue - position : spec.minValue + position;
}

void syncOptionAudioVolumes(UserConfig& config) {
    // Free Play has two audible layers: the song stream (Main Sound) and
    // Key.pak keyboard samples (KeyBoard). BGM/VOICE/SE/REAR belong to
    // menu/ADV/extra channels that this player does not mix.
    config.musicVolume = static_cast<float>(std::clamp(config.mainVolume, 0, 100)) / 100.0f;
    config.sampleVolume = static_cast<float>(std::clamp(config.keyVolume, 0, 100)) / 100.0f;
}

bool optionButtonActive(const UserConfig& config, const std::string& id) {
    if (id == "display_window") return config.windowMode;
    if (id == "display_full") return !config.windowMode;
    if (id == "auto_adv_on") return config.autoAdv;
    if (id == "auto_adv_off") return !config.autoAdv;
    if (id == "auto_free_on") return config.autoFree;
    if (id == "auto_free_off") return !config.autoFree;
    if (id == "rank_easy") return config.difficulty == Difficulty::Easy;
    if (id == "rank_normal") return config.difficulty == Difficulty::Normal;
    if (id == "rank_hard") return config.difficulty == Difficulty::Hard;
    if (id == "word_normal") return config.wordMode == 1;
    if (id == "word_high_quality") return config.wordMode == 2;
    if (id == "word_off") return config.wordMode == 0;
    if (id == "anime_on") return config.anime;
    if (id == "anime_off") return !config.anime;
    if (id == "effect_normal") return config.effectMode == 0;
    if (id == "effect_simple") return config.effectMode == 1;
    if (id == "place_on") return config.showPlaceName;
    if (id == "place_off") return !config.showPlaceName;
    return false;
}

void resetOptionGroup(UserConfig& config, int group) {
    if (group == 0) {
        config.bgmVolume = 70;
        config.voiceVolume = 100;
        config.seVolume = 100;
        config.rearVolume = 90;
        config.windowMode = true;
    } else if (group == 1) {
        config.mainVolume = 100;
        config.keyVolume = 100;
        config.autoAdv = false;
        config.autoFree = false;
        config.difficulty = Difficulty::Normal;
        config.wordMode = 1;
        config.anime = true;
    } else if (group == 2) {
        config.textSpeed = 100;
        config.windowTransparency = 25;
        config.autoPlayWait = 2000;
        config.effectMode = 0;
        config.showPlaceName = false;
    }
    syncOptionAudioVolumes(config);
}

bool optionButtonPressed(UserConfig& config, const std::string& id) {
    if (id == "normal_set_system") {
        resetOptionGroup(config, 0);
    } else if (id == "normal_set_music") {
        resetOptionGroup(config, 1);
    } else if (id == "normal_set_adventure") {
        resetOptionGroup(config, 2);
    } else if (id == "display_window") {
        config.windowMode = true;
    } else if (id == "display_full") {
        config.windowMode = false;
    } else if (id == "auto_adv_on") {
        config.autoAdv = true;
    } else if (id == "auto_adv_off") {
        config.autoAdv = false;
    } else if (id == "auto_free_on") {
        config.autoFree = true;
    } else if (id == "auto_free_off") {
        config.autoFree = false;
    } else if (id == "rank_easy") {
        config.difficulty = Difficulty::Easy;
    } else if (id == "rank_normal") {
        config.difficulty = Difficulty::Normal;
    } else if (id == "rank_hard") {
        config.difficulty = Difficulty::Hard;
    } else if (id == "word_normal") {
        config.wordMode = 1;
    } else if (id == "word_high_quality") {
        config.wordMode = 2;
    } else if (id == "word_off") {
        config.wordMode = 0;
    } else if (id == "anime_on") {
        config.anime = true;
    } else if (id == "anime_off") {
        config.anime = false;
    } else if (id == "effect_normal") {
        config.effectMode = 0;
    } else if (id == "effect_simple") {
        config.effectMode = 1;
    } else if (id == "place_on") {
        config.showPlaceName = true;
    } else if (id == "place_off") {
        config.showPlaceName = false;
    } else {
        return false;
    }
    return true;
}

bool optionSliderNudged(UserConfig& config, const std::string& id, int direction) {
    const OptionSliderSpec* spec = findOptionSlider(id);
    if (spec == nullptr) {
        return false;
    }
    const int current = optionSliderValue(config, *spec);
    // Inverted sliders (speed) move the knob left when the value grows.
    const int delta = direction * spec->step * (spec->inverted ? -1 : 1);
    setOptionSliderValue(config, *spec, current + delta);
    return true;
}

const char* optionWordArgument(int wordMode) {
    switch (wordMode) {
    case 0: return "off";
    case 1: return "normal";
    default: return "hq";
    }
}

int menuDifficultyIndex(Difficulty difficulty) {
    // Title/Song Select indices: 0 = Hard, 1 = Normal, 2 = Easy.
    switch (difficulty) {
    case Difficulty::Normal: return 1;
    case Difficulty::Easy: return 2;
    default: return 0;
    }
}

Difficulty menuDifficultyFromIndex(int index) {
    switch (index) {
    case 0: return Difficulty::Hard;
    case 1: return Difficulty::Normal;
    default: return Difficulty::Easy;
    }
}

} // namespace sr::app
