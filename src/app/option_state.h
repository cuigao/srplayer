#pragma once

#include "app/config.h"

#include <string>
#include <vector>

namespace sr::app {

// One button on the original ConfigMenu screen. Coordinates are the top-left
// of the 96x40 cell in the 576x340 CfgParts-style atlas (visible pixels occupy
// the first 95x39/40). group 0 maps to atlas rows 0..3 (blue/orange/grey),
// group 1 maps to rows 4..7.
struct OptionButtonSpec {
    const char* id;
    int x;
    int y;
    int group;
    int col;
};

// One slider: the dark track is baked into the CfgBack background at
// (trackX, trackY..trackY+2). Knobs travel `span` pixels; arrows sit 16 px
// left and 3 px right of the track.
struct OptionSliderSpec {
    const char* id;
    int trackX;
    int trackY;
    int span;
    int minValue;
    int maxValue;
    int step;
    bool showValue;
    bool rightSide;
    bool inverted;
};

const std::vector<OptionButtonSpec>& optionButtons();
const std::vector<OptionSliderSpec>& optionSliders();
const OptionButtonSpec* findOptionButton(const std::string& id);
const OptionSliderSpec* findOptionSlider(const std::string& id);

int optionSliderValue(const UserConfig& config, const OptionSliderSpec& spec);
void setOptionSliderValue(UserConfig& config, const OptionSliderSpec& spec, int value);
int optionSliderKnobX(const OptionSliderSpec& spec, int value);
int optionSliderValueFromX(const OptionSliderSpec& spec, int mouseX);

// Selected/current value highlight for a button.
bool optionButtonActive(const UserConfig& config, const std::string& id);

// Applies a button press (toggle, option selection, normal-set reset).
// Back/exit is handled by the UI and returns false here.
bool optionButtonPressed(UserConfig& config, const std::string& id);

// Arrow click nudge (direction -1/+1), clamped to the slider range.
bool optionSliderNudged(UserConfig& config, const std::string& id, int direction);

// Resets the System (0), Music Action (1) or Adventure (2) group to defaults.
void resetOptionGroup(UserConfig& config, int group);

// Keeps the reader's effective gains in sync with the Option Main Sound and
// KeyBoard sliders (musicVolume = mainVolume/100, sampleVolume = keyVolume/100).
void syncOptionAudioVolumes(UserConfig& config);

const char* optionWordArgument(int wordMode);
int menuDifficultyIndex(Difficulty difficulty);
Difficulty menuDifficultyFromIndex(int index);

} // namespace sr::app
