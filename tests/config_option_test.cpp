#include "app/config.h"
#include "app/menu_button_state.h"
#include "app/option_state.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

void writeFile(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}

void testDefaults() {
    sr::app::UserConfig config;
    expect(config.bgmVolume == 70, "default BGM = 70");
    expect(config.voiceVolume == 100, "default VOICE = 100");
    expect(config.seVolume == 100, "default SE = 100");
    expect(config.rearVolume == 90, "default REAR = 90");
    expect(config.mainVolume == 100, "default Main Sound = 100");
    expect(config.keyVolume == 100, "default KeyBoard = 100");
    expect(config.windowMode, "default display = Window");
    expect(config.textSpeed == 65, "default text speed = 65");
    expect(config.windowTransparency == 65, "default transparency = 65");
    expect(config.autoPlayWait == 1500, "default auto play wait = 1500");
    expect(config.effectMode == 0, "default effect = Normal");
    expect(!config.showPlaceName, "default place name = OFF");
    expect(config.autoAdv, "default AutoAdv = ON");
    expect(!config.autoFree, "default AutoFree = OFF");
    expect(config.difficulty == sr::Difficulty::Hard, "default rank = Hard");
    expect(config.wordMode == 2, "default word mode = Hi-Quality");
    expect(config.anime, "default anime = ON");

    // Knob positions observed in the original ConfigMenu default screen.
    const auto& sliders = sr::app::optionSliders();
    for (const auto& slider : sliders) {
        const int value = sr::app::optionSliderValue(config, slider);
        const int x = sr::app::optionSliderKnobX(slider, value);
        int expected = 0;
        const std::string id = slider.id;
        if (id == "bgm") expected = 448;
        else if (id == "voice" || id == "se") expected = 497;
        else if (id == "rear") expected = 480;
        else if (id == "main" || id == "key") expected = 1057;
        else if (id == "speed") expected = 441;
        else if (id == "transparency") expected = 439;
        else if (id == "autoplay") expected = 382;
        expect(x == expected, "default knob x for " + id + " = " + std::to_string(expected) +
                                  " (got " + std::to_string(x) + ")");
    }
}

void testOptionButtons() {
    sr::app::UserConfig config;

    expect(sr::app::optionButtonActive(config, "display_window"), "Window active");
    expect(!sr::app::optionButtonActive(config, "display_full"), "Full inactive");
    expect(sr::app::optionButtonPressed(config, "display_full"), "click Full");
    expect(!config.windowMode, "Full sets windowMode false");
    expect(sr::app::optionButtonActive(config, "display_full"), "Full active");

    expect(sr::app::optionButtonPressed(config, "rank_easy"), "click RankEasy");
    expect(config.difficulty == sr::Difficulty::Easy, "RankEasy sets Easy");
    expect(sr::app::menuDifficultyIndex(config.difficulty) == 2, "Easy menu index = 2");
    expect(sr::app::optionButtonPressed(config, "rank_normal"), "click RankNormal");
    expect(config.difficulty == sr::Difficulty::Normal, "RankNormal sets Normal");
    expect(sr::app::optionButtonPressed(config, "rank_hard"), "click RankHard");
    expect(config.difficulty == sr::Difficulty::Hard, "RankHard sets Hard");
    expect(sr::app::menuDifficultyIndex(config.difficulty) == 0, "Hard menu index = 0");

    expect(sr::app::optionButtonPressed(config, "word_off"), "click WordOFF");
    expect(config.wordMode == 0, "WordOFF sets 0");
    expect(std::string(sr::app::optionWordArgument(config.wordMode)) == "off",
           "WordOFF reader flag");
    expect(sr::app::optionButtonPressed(config, "word_normal"), "click WordNormal");
    expect(config.wordMode == 1 && std::string(sr::app::optionWordArgument(1)) == "normal",
           "WordNormal sets 1/normal");
    expect(sr::app::optionButtonPressed(config, "word_high_quality"), "click WordHQ");
    expect(config.wordMode == 2 && std::string(sr::app::optionWordArgument(2)) == "hq",
           "WordHQ sets 2/hq");

    expect(sr::app::optionButtonPressed(config, "anime_off"), "click AnimeOFF");
    expect(!config.anime, "AnimeOFF disables anime");
    expect(sr::app::optionButtonPressed(config, "anime_on"), "click AnimeON");
    expect(config.anime, "AnimeON enables anime");

    expect(sr::app::optionButtonPressed(config, "auto_adv_off"), "click AutoAdvOFF");
    expect(!config.autoAdv, "AutoAdvOFF disables autoAdv");
    expect(sr::app::optionButtonPressed(config, "auto_free_on"), "click AutoFreeON");
    expect(config.autoFree, "AutoFreeON enables autoFree");
    expect(sr::app::optionButtonPressed(config, "auto_free_off"), "click AutoFreeOFF");
    expect(!config.autoFree, "AutoFreeOFF disables autoFree");

    expect(sr::app::optionButtonPressed(config, "effect_simple"), "click Simple");
    expect(config.effectMode == 1, "Simple sets effectMode 1");
    expect(sr::app::optionButtonPressed(config, "place_on"), "click PlaceON");
    expect(config.showPlaceName, "PlaceON sets true");
}

void testSlidersAndReset() {
    sr::app::UserConfig config;
    expect(sr::app::optionSliderNudged(config, "bgm", -1), "nudge bgm down");
    expect(config.bgmVolume == 65, "bgm 70 - 5 = 65");
    expect(config.musicVolume > 0.649f && config.musicVolume < 0.651f,
           "musicVolume synced from BGM");
    for (int i = 0; i < 30; ++i) {
        sr::app::optionSliderNudged(config, "bgm", 1);
    }
    expect(config.bgmVolume == 100, "bgm clamps at 100");
    sr::app::optionSliderNudged(config, "autoplay", 1);
    expect(config.autoPlayWait == 1600, "autoplay step 100");
    expect(!sr::app::optionSliderNudged(config, "missing", 1), "unknown slider ignored");

    sr::app::optionButtonPressed(config, "rank_easy");
    sr::app::optionButtonPressed(config, "word_off");
    sr::app::optionButtonPressed(config, "anime_off");
    sr::app::optionButtonPressed(config, "auto_free_on");
    sr::app::optionButtonPressed(config, "normal_set_music");
    expect(config.difficulty == sr::Difficulty::Hard && config.wordMode == 2 &&
               config.anime && !config.autoFree && config.mainVolume == 100 &&
               config.keyVolume == 100 && config.autoAdv,
           "Music normal set restores defaults");
    expect(config.bgmVolume == 100, "Music normal set leaves System group untouched");

    sr::app::optionButtonPressed(config, "normal_set_system");
    expect(config.bgmVolume == 70 && config.voiceVolume == 100 &&
               config.seVolume == 100 && config.rearVolume == 90 && config.windowMode,
           "System normal set restores defaults");

    config.textSpeed = 10;
    config.windowTransparency = 20;
    config.autoPlayWait = 100;
    config.effectMode = 1;
    config.showPlaceName = true;
    sr::app::optionButtonPressed(config, "normal_set_adventure");
    expect(config.textSpeed == 65 && config.windowTransparency == 65 &&
               config.autoPlayWait == 1500 && config.effectMode == 0 &&
               !config.showPlaceName,
           "Adventure normal set restores defaults");
}

void testConfigRoundTrip() {
    namespace fs = std::filesystem;
    const fs::path path = fs::temp_directory_path() / "srplayer_config_test" /
                          "config.json";
    std::error_code ec;
    fs::remove_all(path.parent_path(), ec);

    sr::app::UserConfig original = sr::app::loadUserConfig(path);
    expect(original.bgmVolume == 70, "missing file returns defaults");
    original.difficulty = sr::Difficulty::Easy;
    original.bgmVolume = 35;
    original.voiceVolume = 40;
    original.seVolume = 45;
    original.rearVolume = 50;
    original.mainVolume = 55;
    original.keyVolume = 60;
    original.windowMode = false;
    original.textSpeed = 20;
    original.windowTransparency = 30;
    original.autoPlayWait = 2400;
    original.effectMode = 1;
    original.showPlaceName = true;
    original.autoAdv = false;
    original.autoFree = true;
    original.wordMode = 0;
    original.anime = false;
    original.musicVolume = 0.35f;
    original.sampleVolume = 0.60f;
    expect(sr::app::saveUserConfig(original, path), "save config option block");

    const sr::app::UserConfig loaded = sr::app::loadUserConfig(path);
    expect(loaded.difficulty == sr::Difficulty::Easy, "roundtrip difficulty");
    expect(loaded.bgmVolume == 35 && loaded.voiceVolume == 40 &&
               loaded.seVolume == 45 && loaded.rearVolume == 50 &&
               loaded.mainVolume == 55 && loaded.keyVolume == 60,
           "roundtrip volumes");
    expect(!loaded.windowMode && loaded.textSpeed == 20 &&
               loaded.windowTransparency == 30 && loaded.autoPlayWait == 2400 &&
               loaded.effectMode == 1 && loaded.showPlaceName,
           "roundtrip adventure options");
    expect(!loaded.autoAdv && loaded.autoFree && loaded.wordMode == 0 && !loaded.anime,
           "roundtrip music action options");
    expect(loaded.musicVolume > 0.349f && loaded.musicVolume < 0.351f &&
               loaded.sampleVolume > 0.599f && loaded.sampleVolume < 0.601f,
           "roundtrip audio gains");

    // Legacy file without "option" keeps old fields and uses new defaults.
    const fs::path legacy = path.parent_path() / "legacy.json";
    writeFile(legacy,
              "{\"format\":\"sr-config/1\",\"audio\":{\"music_volume\":0.8,"
              "\"sample_volume\":0.9},\"input\":{\"offset_ms\":12.5,"
              "\"difficulty\":\"normal\"}}");
    const sr::app::UserConfig old = sr::app::loadUserConfig(legacy);
    expect(old.musicVolume > 0.799f && old.sampleVolume > 0.899f,
           "legacy audio gains");
    expect(old.inputOffsetMs > 12.49 && old.inputOffsetMs < 12.51, "legacy offset");
    expect(old.difficulty == sr::Difficulty::Normal, "legacy difficulty");
    expect(old.bgmVolume == 70 && old.wordMode == 2 && old.anime && !old.autoFree,
           "legacy file fills option defaults");

    fs::remove_all(path.parent_path(), ec);
}

void testMenuButtonFrames() {
    using namespace sr::app;
    // Title: 3 frames (normal / focus / down), no disabled frame.
    expect(menuButtonFrame(3, kTitleButtonFrameSpec, false, false, false, 0) == 0,
           "title normal frame 0");
    expect(menuButtonFrame(3, kTitleButtonFrameSpec, true, false, false, 0) == 1,
           "title hover frame 1");
    expect(menuButtonFrame(3, kTitleButtonFrameSpec, true, true, false, 0) == 2,
           "title pressed frame 2");
    // Song Select 6 frames: 0 normal, 1..3 focus sweep loop, 4 down, 5 disabled.
    expect(menuButtonFrame(6, kSongButtonFrameSpec, false, false, false, 0) == 0,
           "song normal frame 0");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, false, 0) == 1,
           "song hover tick 0 -> frame 1");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, false, 4) == 2,
           "song hover tick 4 -> frame 2");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, false, 8) == 3,
           "song hover tick 8 -> frame 3");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, false, 12) == 1,
           "song hover tick 12 -> frame 1 (loop)");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, true, false, 8) == 4,
           "song pressed frame 4");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, true, 8) == 5,
           "song disabled frame 5");
    // Exit 4 frames: 0 normal, 1 focus, 2 down, 3 disabled.
    expect(menuButtonFrame(4, kSongExitFrameSpec, true, false, false, 100) == 1,
           "exit focus frame 1");
    expect(menuButtonFrame(4, kSongExitFrameSpec, true, true, false, 0) == 2,
           "exit pressed frame 2");
    expect(menuButtonFrame(4, kSongExitFrameSpec, true, false, true, 0) == 3,
           "exit disabled frame 3");
    expect(menuUiTick30(999) == 29, "30Hz tick conversion 999ms");
    expect(menuUiTick30(1000) == 30, "30Hz tick conversion 1000ms");
}

} // namespace

int main() {
    testDefaults();
    testOptionButtons();
    testSlidersAndReset();
    testConfigRoundTrip();
    testMenuButtonFrames();
    if (failures == 0) {
        std::cout << "config_option_test: ok\n";
    }
    return failures == 0 ? 0 : 1;
}
