#pragma once

#include "core/chart.h"
#include "game/clef_animation.h"
#include "format/song_package.h"
#include "render/texture.h"
#include "ui/ui_pack.h"

#include <SDL.h>

#include <filesystem>

namespace sr::render {

class Canvas;

struct ReaderView {
    const format::SongPackage* song = nullptr;
    const ui::UiPack* ui = nullptr;
    TextureCache* textures = nullptr;

    std::filesystem::path backgroundPath;
    double timeSeconds = 0.0;
    // Visual-only clock for BGA/character/lyrics. In smooth30 mode it is
    // quantized to 1/30s; note positions still use timeSeconds.
    double visualTimeSeconds = 0.0;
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
    int score = 0;
    int gauge = 20;
    // Free Play result overlay (continue_count/continue_info) and Auto/Demo caption.
    bool overlayVisible = false;
    int overlayFrame = -1;
    int captionMode = 0;  // 0=off, 1=AUTO, 2=DEMO
    int captionFrame = 0; // 0/1 blink
};

// Draws one reader frame in 1280x720 logical coordinates.
void drawReader(Canvas& canvas, const ReaderView& view, const game::ClefAnimation& clef);

} // namespace sr::render
