#pragma once

#include "core/chart.h"
#include "game/clef_animation.h"
#include "format/song_package.h"
#include "render/texture.h"
#include "ui/ui_pack.h"

#include <SDL.h>

#include <cstdint>
#include <filesystem>

namespace sr::render {

class Canvas;

struct ReaderView {
    const format::SongPackage* song = nullptr;
    const ui::UiPack* ui = nullptr;
    TextureCache* textures = nullptr;

    std::filesystem::path backgroundPath;
    // Visual-only random background picker seed (deterministic modes use 0).
    std::uint32_t randomBackgroundSeed = 0;
    double timeSeconds = 0.0;
    // Visual-only clock for BGA/character/lyrics. In smooth30 mode it is
    // quantized to 1/30s; note positions still use timeSeconds.
    double visualTimeSeconds = 0.0;
    // Character cue clock: the commercial build's scene/character update runs
    // before the music update refreshes the stored stream clock, so character
    // groups select against the previous update's raw audio time, while mouth
    // frame phase uses that previous time quantized to 30Hz.
    double characterTimeSeconds = 0.0;
    double characterVisualTimeSeconds = 0.0;
    double mouthUnitMs = 233.333;
    double mouthStartOffsetMs = 30.0;
    // BGANIM group playback. Zero keeps the first frame / instant switch, which
    // is the documented baseline until the original timing is measured.
    double bganimFrameMs = 0.0;
    double bganimFadeSeconds = 0.0;
    // Opening curtain: active only while timeSeconds is negative (pre-roll).
    double introSeconds = 0.0;
    // State-5 closing curtain (Free Play Fade).
    bool fadeCurtain = false;
    int fadeTicks = 0;
    std::string language = "en";
    Difficulty difficulty = Difficulty::Hard;
    bool anime = true;
    bool showNotes = true;
    bool drawScore = true;
    bool lampVisible = false;
    int wordMode = 1; // 0=off, 1=normal, 2=hq (software WordP layer)
    int score = 0;
    int gauge = 20;
    // Gauge-big animation state from original [music+0x2b50] (0..3; 3 is
    // displayed as 1). Only advances while gauge >= 40.
    int gaugeAnim = 0;
    // Retail BGA transition driver: transition kinds 1..4 are 16-level
    // staircases advancing every 1/2/3/4 delta ticks. Main updates this tick
    // accumulator; -1 keeps the time-based fallback (e.g. screenshot mode).
    bool backgroundTransitionTicksValid = false;
    int backgroundTransitionStep = 16;
    // Scene tick clock (30Hz delta accumulator) used by BGANIM/character
    // layers; the retail engine updates these on delta>0 scene ticks while
    // BGPIC transitions use the visual clock.
    double sceneTimeSeconds = 0.0;
    bool backgroundGroupTicksValid = false;
    int backgroundGroupFrame = 0;
    // Free Play result overlay (continue_count/continue_info) and Auto/Demo caption.
    bool overlayVisible = false;
    int overlayFrame = -1;
    int captionMode = 0;  // 0=off, 1=AUTO, 2=DEMO
    int captionFrame = 0; // 0/1 blink
    // Per-note hit feedback timer (parallel to song->notes). Original note
    // struct has a timer set to 5 on hit / 1 on miss, decremented by delta and
    // clamped at 1; while >1 the note+letter are shifted down (timer-1)*4 px.
    std::vector<int> noteTimers;
};

// Draws one reader frame in 1280x720 logical coordinates.
void drawReader(Canvas& canvas, const ReaderView& view, const game::ClefAnimation& clef);

} // namespace sr::render
