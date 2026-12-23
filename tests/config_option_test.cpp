#include "app/config.h"
#include "app/menu_button_state.h"
#include "app/option_state.h"
#include "core/json.h"

#include <filesystem>
#include <fstream>
#include <cmath>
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
    expect(config.textSpeed == 100, "default text speed = 100");
    expect(config.windowTransparency == 25, "default transparency = 25");
    expect(config.autoPlayWait == 2000, "default auto play wait = 2000");
    expect(config.effectMode == 0, "default effect = Normal");
    expect(!config.showPlaceName, "default place name = OFF");
    expect(!config.autoAdv, "default AutoAdv = OFF");
    expect(!config.autoFree, "default AutoFree = OFF");
    expect(config.difficulty == sr::Difficulty::Normal, "default rank = Normal");
    expect(config.wordMode == 1, "default word mode = Normal");
    expect(config.anime, "default anime = ON");
    expect(std::abs(config.musicVolume - 1.0f) < 0.001f &&
               std::abs(config.sampleVolume - 1.0f) < 0.001f,
           "default freeplay gains match Main 100 / Key 100");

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
        else if (id == "speed") expected = 334;
        else if (id == "transparency") expected = 374;
        else if (id == "autoplay") expected = 399;
        expect(x == expected, "default knob x for " + id + " = " + std::to_string(expected) +
                                  " (got " + std::to_string(x) + ")");
    }
    const auto* speed = sr::app::findOptionSlider("speed");
    expect(speed != nullptr && speed->inverted, "speed slider is inverted");
    if (speed != nullptr) {
        config.textSpeed = 34;
        expect(sr::app::optionSliderKnobX(*speed, 34) == 441,
               "saved UserTextSpeed 34 -> knob x 441");
        config.textSpeed = 100;
        expect(sr::app::optionSliderKnobX(*speed, 100) == 334,
               "UserTextSpeed 100 -> knob x 334");
        expect(sr::app::optionSliderValueFromX(*speed, 334) == 100,
               "speed drag x 334 -> 100");
        expect(sr::app::optionSliderValueFromX(*speed, 497) == 0,
               "speed drag x 497 -> 0");
    }
    const auto* transparency = sr::app::findOptionSlider("transparency");
    if (transparency != nullptr) {
        expect(sr::app::optionSliderKnobX(*transparency, 65) == 439,
               "saved transparency 65 -> knob x 439");
        const int dragTransparency = sr::app::optionSliderValueFromX(*transparency, 439);
        expect(dragTransparency >= 64 && dragTransparency <= 65,
               "transparency drag x 439 maps to 64..65");
    }
    const auto* autoplay = sr::app::findOptionSlider("autoplay");
    if (autoplay != nullptr) {
        expect(sr::app::optionSliderKnobX(*autoplay, 1500) == 382,
               "saved autoplay 1500 -> knob x 382");
        expect(sr::app::optionSliderKnobX(*autoplay, 2000) == 399,
               "default autoplay 2000 -> knob x 399");
    }
    // Speed arrow semantics: left (-1) raises UserTextSpeed (knob moves left).
    sr::app::UserConfig speedConfig;
    expect(sr::app::optionSliderNudged(speedConfig, "speed", -1),
           "nudge speed left");
    expect(speedConfig.textSpeed == 100, "speed clamps at 100 on left arrow");
    sr::app::optionSliderNudged(speedConfig, "speed", 1);
    expect(speedConfig.textSpeed == 95, "speed right arrow decrements by 5");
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
    expect(sr::app::optionSliderNudged(config, "main", -1), "nudge main down");
    expect(config.mainVolume == 95, "main 100 - 5 = 95");
    expect(config.musicVolume > 0.949f && config.musicVolume < 0.951f,
           "musicVolume synced from Main Sound");
    expect(sr::app::optionSliderNudged(config, "bgm", -1), "nudge bgm down");
    expect(config.bgmVolume == 65, "bgm 70 - 5 = 65");
    expect(config.musicVolume > 0.949f && config.musicVolume < 0.951f,
           "BGM does not replace Free Play Main Sound gain");
    expect(sr::app::optionSliderNudged(config, "key", -1), "nudge key down");
    expect(config.keyVolume == 95, "key 100 - 5 = 95");
    expect(config.sampleVolume > 0.949f && config.sampleVolume < 0.951f,
           "sampleVolume synced from KeyBoard");
    for (int i = 0; i < 30; ++i) {
        sr::app::optionSliderNudged(config, "bgm", 1);
    }
    expect(config.bgmVolume == 100, "bgm clamps at 100");
    const auto* autoplaySpec = sr::app::findOptionSlider("autoplay");
    expect(autoplaySpec != nullptr, "autoplay slider present");
    if (autoplaySpec != nullptr) {
        sr::app::setOptionSliderValue(config, *autoplaySpec, 1500);
        sr::app::optionSliderNudged(config, "autoplay", 1);
        expect(config.autoPlayWait == 1600, "autoplay step 100");
    }
    expect(!sr::app::optionSliderNudged(config, "missing", 1), "unknown slider ignored");

    sr::app::optionButtonPressed(config, "rank_easy");
    sr::app::optionButtonPressed(config, "word_off");
    sr::app::optionButtonPressed(config, "anime_off");
    sr::app::optionButtonPressed(config, "auto_free_on");
    sr::app::optionButtonPressed(config, "normal_set_music");
    expect(config.difficulty == sr::Difficulty::Normal && config.wordMode == 1 &&
               config.anime && !config.autoFree && config.mainVolume == 100 &&
               config.keyVolume == 100 && !config.autoAdv,
           "Music normal set restores fresh defaults");
    expect(std::abs(config.musicVolume - 1.0f) < 0.001f &&
               std::abs(config.sampleVolume - 1.0f) < 0.001f,
           "Music normal set resets Free Play gains to 1.0");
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
    expect(config.textSpeed == 100 && config.windowTransparency == 25 &&
               config.autoPlayWait == 2000 && config.effectMode == 0 &&
               !config.showPlaceName,
           "Adventure normal set restores fresh defaults");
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
    // Deliberately mismatch legacy audio.* with option Main/Key: loading a
    // full option block derives the effective gains from Main/Key.
    original.musicVolume = 0.35f;
    original.sampleVolume = 0.70f;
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
    expect(loaded.musicVolume > 0.549f && loaded.musicVolume < 0.551f &&
               loaded.sampleVolume > 0.599f && loaded.sampleVolume < 0.601f,
           "roundtrip audio gains derive from Main Sound / KeyBoard");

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
    expect(old.bgmVolume == 70 && old.wordMode == 1 && old.anime && !old.autoFree &&
               !old.autoAdv && old.textSpeed == 100 && old.windowTransparency == 25 &&
               old.autoPlayWait == 2000 && old.difficulty == sr::Difficulty::Normal,
           "legacy file fills fresh option defaults");

    // Full option block is canonical for Free Play gains over audio.*.
    const fs::path canonical = path.parent_path() / "canonical.json";
    writeFile(canonical,
              "{\"format\":\"sr-config/1\",\"audio\":{\"music_volume\":0.1,"
              "\"sample_volume\":0.1},\"option\":{\"main_volume\":40,"
              "\"key_volume\":60}}");
    const sr::app::UserConfig canonicalLoaded = sr::app::loadUserConfig(canonical);
    expect(canonicalLoaded.mainVolume == 40 && canonicalLoaded.keyVolume == 60 &&
               canonicalLoaded.musicVolume > 0.399f &&
               canonicalLoaded.musicVolume < 0.401f &&
               canonicalLoaded.sampleVolume > 0.599f &&
               canonicalLoaded.sampleVolume < 0.601f,
           "option Main/Key override legacy audio gains");

    // Corrupt JSON: load falls back to factory defaults, save replaces it.
    const fs::path corrupt = path.parent_path() / "corrupt.json";
    writeFile(corrupt, "{ not valid json !!!");
    const sr::app::UserConfig corruptLoaded = sr::app::loadUserConfig(corrupt);
    expect(corruptLoaded.textSpeed == 100 && corruptLoaded.windowTransparency == 25 &&
               corruptLoaded.autoPlayWait == 2000 &&
               corruptLoaded.difficulty == sr::Difficulty::Normal &&
               corruptLoaded.wordMode == 1 && !corruptLoaded.autoAdv,
           "corrupt JSON loads factory defaults");
    expect(sr::app::saveUserConfig(corruptLoaded, corrupt),
           "save over corrupt JSON succeeds");
    const sr::app::UserConfig repaired = sr::app::loadUserConfig(corrupt);
    expect(repaired.textSpeed == 100 && repaired.autoPlayWait == 2000,
           "saved corrupt file reloads factory defaults");

    // Unknown top-level/nested keys survive load+save (Reader/Option share file).
    const fs::path unknown = path.parent_path() / "unknown.json";
    writeFile(unknown,
              "{\"format\":\"sr-config/1\",\"keep_root\":\"x\","
              "\"audio\":{\"music_volume\":0.5,\"keep_audio\":true},"
              "\"input\":{\"offset_ms\":1,\"difficulty\":\"easy\","
              "\"keep_input\":[1,2]},"
              "\"ui\":{\"pack\":\"default\",\"keep_ui\":\"k\"},"
              "\"option\":{\"bgm_volume\":40,\"keep_option\":7},"
              "\"unknown_object\":{\"a\":{\"b\":\"c\"}}}");
    sr::app::UserConfig withUnknown = sr::app::loadUserConfig(unknown);
    expect(withUnknown.bgmVolume == 40 && withUnknown.voiceVolume == 100 &&
               withUnknown.difficulty == sr::Difficulty::Easy,
           "unknown-field file keeps known values and fills defaults");
    expect(std::abs(withUnknown.musicVolume - 0.5f) < 0.001f,
           "partial option block preserves legacy audio gain");
    withUnknown.bgmVolume = 55;
    withUnknown.textSpeed = 10;
    withUnknown.mainVolume = 50;
    withUnknown.keyVolume = 60;
    sr::app::syncOptionAudioVolumes(withUnknown);
    expect(sr::app::saveUserConfig(withUnknown, unknown),
           "save unknown-field file");
    {
        std::ifstream in(unknown, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        const sr::json::Value root = sr::json::Value::parse(text);
        expect(root.find("keep_root") != nullptr &&
                   root.find("unknown_object") != nullptr,
               "unknown root keys preserved");
        const auto* audio = root.find("audio");
        const auto* input = root.find("input");
        const auto* ui = root.find("ui");
        const auto* option = root.find("option");
        expect(audio != nullptr && audio->find("keep_audio") != nullptr &&
                   input != nullptr && input->find("keep_input") != nullptr &&
                   ui != nullptr && ui->find("keep_ui") != nullptr &&
                   option != nullptr && option->find("keep_option") != nullptr,
               "unknown nested keys preserved");
        expect(option != nullptr && option->find("bgm_volume") != nullptr &&
                   option->find("text_speed") != nullptr &&
                   option->find("bgm_volume")->number == 55 &&
                   option->find("text_speed")->number == 10 &&
                   option->find("main_volume")->number == 50 &&
                   option->find("key_volume")->number == 60,
               "known option fields updated on save");
    }
    const sr::app::UserConfig reloadedUnknown = sr::app::loadUserConfig(unknown);
    expect(reloadedUnknown.bgmVolume == 55 && reloadedUnknown.textSpeed == 10 &&
               reloadedUnknown.difficulty == sr::Difficulty::Easy &&
               reloadedUnknown.musicVolume > 0.499f &&
               reloadedUnknown.musicVolume < 0.501f &&
               reloadedUnknown.sampleVolume > 0.599f &&
               reloadedUnknown.sampleVolume < 0.601f,
           "unknown-field file roundtrips updated values");

    // Invalid types/out-of-range values fall back or clamp.
    const fs::path invalid = path.parent_path() / "invalid.json";
    writeFile(invalid,
              "{\"format\":\"sr-config/1\","
              "\"audio\":{\"music_volume\":99,\"sample_volume\":-5},"
              "\"input\":{\"offset_ms\":\"bad\",\"difficulty\":\"nightmare\"},"
              "\"option\":{\"bgm_volume\":999,\"voice_volume\":-1,"
              "\"text_speed\":500,\"window_transparency\":-20,"
              "\"auto_play_wait\":999999,\"word_mode\":\"weird\","
              "\"effect_mode\":\"weird\",\"auto_adv\":1,\"window_mode\":0}}");
    const sr::app::UserConfig bad = sr::app::loadUserConfig(invalid);
    expect(bad.musicVolume > 1.999f && bad.sampleVolume == 0.0f,
           "audio gains clamp to 0..2");
    expect(bad.inputOffsetMs == 0.0 && bad.difficulty == sr::Difficulty::Normal,
           "invalid input fields fall back");
    expect(bad.bgmVolume == 100 && bad.voiceVolume == 0 && bad.textSpeed == 100 &&
               bad.windowTransparency == 0 && bad.autoPlayWait == 60000 &&
               bad.wordMode == 1 && bad.effectMode == 0 && bad.autoAdv &&
               !bad.windowMode && bad.mainVolume == 100 && bad.keyVolume == 100,
           "option values clamp/fall back");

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
    expect(kSongButtonFrameSpec.animeWaitTicks == 4,
           "song hover AnimeWait = 4 30Hz ticks");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, false, 0) == 1,
           "song hover tick 0 -> frame 1");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, false, 3) == 1,
           "song hover tick 3 -> frame 1 (wait boundary)");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, false, 4) == 2,
           "song hover tick 4 -> frame 2");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, false, 7) == 2,
           "song hover tick 7 -> frame 2 (wait boundary)");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, false, 8) == 3,
           "song hover tick 8 -> frame 3");
    expect(menuButtonFrame(6, kSongButtonFrameSpec, true, false, false, 11) == 3,
           "song hover tick 11 -> frame 3 (wait boundary)");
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
    expect(menuUiTick30(0) == 0, "30Hz tick conversion 0ms");
    expect(menuUiTick30(33) == 0, "30Hz tick conversion 33ms");
    expect(menuUiTick30(34) == 1, "30Hz tick conversion 34ms");
    expect(menuUiTick30(999) == 29, "30Hz tick conversion 999ms");
    expect(menuUiTick30(1000) == 30, "30Hz tick conversion 1000ms");
}

void testTitleFocus() {
    using namespace sr::app;
    TitleFocusState focus;
    expect(focus.activeIndex == -1, "title focus starts with no highlight");
    focus.update(-1);
    expect(focus.activeIndex == -1, "mouse outside title leaves no highlight");

    focus.update(6);
    expect(focus.activeIndex == 6, "title hover highlights hovered item");
    focus.update(-1);
    expect(focus.activeIndex == -1,
           "leaving title items clears hover highlight (no sticky focus)");

    // A click sets no sticky key focus; only an explicit keyboard press does.
    focus.update(6);
    focus.reset();
    focus.update(-1);
    expect(focus.activeIndex == -1, "mode return clears old title focus");

    focus.onKeyDown(8);
    focus.update(-1);
    expect(focus.activeIndex == 0, "keyboard Down starts focus at item 0");
    focus.onKeyDown(8);
    focus.update(-1);
    expect(focus.activeIndex == 1, "keyboard Down moves title focus");
    focus.onKeyUp(8);
    focus.update(-1);
    expect(focus.activeIndex == 0, "keyboard Up moves title focus");
    focus.update(4);
    expect(focus.activeIndex == 4, "hover takes priority over keyboard focus");
    focus.update(-1);
    expect(focus.activeIndex == -1, "hover clears stale keyboard focus on leave");

    focus.onKeyUp(8);
    focus.update(-1);
    expect(focus.activeIndex == 7, "keyboard Up from none wraps to last item");
    focus.onMouseActivity();
    focus.update(-1);
    expect(focus.activeIndex == -1, "mouse activity clears keyboard title focus");
}

void testTitlePress() {
    using namespace sr::app;
    TitlePressState press;
    expect(!press.isPressed(), "title press starts idle");
    press.press(4);
    expect(press.isPressed() && press.visualIndex(4) == 4,
           "title down presses hovered item");
    expect(press.pressedForVisual(4), "pressed title item draws green frame 2");
    expect(press.visualIndex(-1) == 4,
           "title pressed item stays green after cursor leaves while held");
    expect(press.release(-1) == -1 && !press.isPressed(),
           "release outside cancels title action and clears green");
    expect(press.visualIndex(-1) == -1, "canceled title press returns to hover rules");

    press.press(4);
    expect(press.release(4) == 4 && !press.isPressed(),
           "release over pressed title item triggers action");
    expect(press.visualIndex(4) == 4,
           "after release hover still highlights item (blue frame 1)");
    expect(!press.pressedForVisual(4), "after release green frame is cleared");

    press.press(-1);
    expect(!press.isPressed(), "press outside title items does not latch");
    expect(press.release(4) == -1, "release over item without press does not activate");

    press.press(6);
    press.cancel();
    expect(!press.isPressed() && press.release(6) == -1,
           "focus loss cancels title press");
}

} // namespace

int main() {
    testDefaults();
    testOptionButtons();
    testSlidersAndReset();
    testConfigRoundTrip();
    testMenuButtonFrames();
    testTitleFocus();
    testTitlePress();
    if (failures == 0) {
        std::cout << "config_option_test: ok\n";
    }
    return failures == 0 ? 0 : 1;
}
