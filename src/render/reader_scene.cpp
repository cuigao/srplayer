#include "render/reader_scene.h"

#include "render/canvas.h"
#include "render/lyrics.h"

#include "core/chart.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <string>

namespace sr::render {
namespace {

SDL_Rect toRect(const ui::Rect& rect) {
    return SDL_Rect{rect.x, rect.y, rect.w, rect.h};
}

SDL_Color parseHexColor(const std::string& text, SDL_Color fallback) {
    if (text.size() != 7 || text.front() != '#') {
        return fallback;
    }
    char* end = nullptr;
    const long value = std::strtol(text.c_str() + 1, &end, 16);
    if (end == nullptr || *end != '\0') {
        return fallback;
    }
    return SDL_Color{static_cast<Uint8>((value >> 16) & 0xFF),
                     static_cast<Uint8>((value >> 8) & 0xFF),
                     static_cast<Uint8>(value & 0xFF), 255};
}

void fillRect(Canvas& canvas, const SDL_Rect& rect, SDL_Color color) {
    canvas.fillRect(rect, color);
}

void drawTexture(Canvas& canvas, const Texture* texture, const SDL_Rect& dst,
                 const SDL_Rect* src = nullptr, SDL_Color color = SDL_Color{255, 255, 255, 255}) {
    if (texture == nullptr) {
        return;
    }
    canvas.copy(*texture, src, dst, color);
}

const Texture* spriteTexture(const ReaderView& view, const std::string& name) {
    if (view.ui == nullptr || view.textures == nullptr) {
        return nullptr;
    }
    const auto it = view.ui->sprites.find(name);
    if (it == view.ui->sprites.end()) {
        return nullptr;
    }
    return view.textures->get(view.ui->root / it->second.file);
}

void drawNamed(Canvas& canvas, const ReaderView& view, const std::string& name,
               const SDL_Rect& dst, SDL_Color color = SDL_Color{255, 255, 255, 255}) {
    drawTexture(canvas, spriteTexture(view, name), dst, nullptr, color);
}

void drawCell(Canvas& canvas, const ReaderView& view, const std::string& name,
              int cell, const SDL_Rect& dst, SDL_Color color = SDL_Color{255, 255, 255, 255},
              bool grayscale = false, bool transparentBlack = false,
              bool maskPanelBackground = false) {
    if (view.ui == nullptr) {
        return;
    }
    const auto it = view.ui->sprites.find(name);
    if (it == view.ui->sprites.end()) {
        return;
    }
    const ui::Sprite& sprite = it->second;
    if (sprite.cellW <= 0 || sprite.cellH <= 0 || sprite.cols <= 0 || sprite.rows <= 0) {
        drawNamed(canvas, view, name, dst, color);
        return;
    }
    const int count = sprite.cols * sprite.rows;
    if (cell < 0 || cell >= count) {
        return;
    }
    const int col = cell % sprite.cols;
    const int row = cell / sprite.cols;
    const SDL_Rect src{col * sprite.cellW, row * sprite.cellH, sprite.cellW, sprite.cellH};
    drawTexture(canvas,
                view.textures->get(view.ui->root / sprite.file, grayscale, transparentBlack,
                                   maskPanelBackground),
                dst, &src, color);
}

std::filesystem::path backgroundImageForCue(const ReaderView& view, const format::AnimeCue& cue,
                                            double elapsed, int frameOverride = -1) {
    if (cue.group >= 0) {
        const auto group = std::find_if(
            view.song->backgroundGroups.begin(), view.song->backgroundGroups.end(),
            [&](const format::BackgroundFrameGroup& item) { return item.id == cue.group; });
        if (group != view.song->backgroundGroups.end() && !group->images.empty()) {
            std::size_t index = 0;
            if (view.anime && frameOverride >= 0 && group->images.size() > 1) {
                index = static_cast<std::size_t>(frameOverride) % group->images.size();
            } else if (view.anime && view.bganimFrameMs > 0.0 && group->images.size() > 1) {
                const double step = std::floor(elapsed * 1000.0 / view.bganimFrameMs);
                if (step > 0.0) {
                    index = static_cast<std::size_t>(step) % group->images.size();
                }
            }
            return view.song->root / "bg" / group->images[index];
        }
    } else if (!cue.image.empty()) {
        try {
            std::filesystem::path path = format::resolveInside(view.song->root, cue.image);
            if (!std::filesystem::exists(path)) {
                path = view.song->root / "bg" / cue.image;
            }
            return path;
        } catch (const std::exception&) {
            return {};
        }
    }
    return {};
}

// Transition timing measured from the SR03 reference recording (see
// specs/05-rendering-and-layout.md). Types that were not measured stay instant.
struct CueFade {
    double seconds = 0.0;
    int steps = 0; // 0 = smooth ramp, > 0 = discrete steps
    // Transition 3 advances one step every 3 update ticks (30 Hz), i.e. it is
    // driven by the integer delta accumulator rather than a wall clock.
    bool tickSteps = false;
};

CueFade fadeForTransition(int transition) {
    switch (transition) {
    case 1:
        return CueFade{0.50, 0, false};
    case 3:
        return CueFade{1.6, 16, true};
    case 4:
        return CueFade{2.133, 16, false};
    default:
        return CueFade{0.0, 0, false};
    }
}

double cueAlpha(const ReaderView& view, const format::AnimeCue& cue, double elapsed) {
    CueFade fade = fadeForTransition(cue.transition);
    if (view.bganimFadeSeconds > 0.0) {
        fade = CueFade{view.bganimFadeSeconds, 0, false};
    }
    if (fade.seconds <= 0.0 || elapsed >= fade.seconds) {
        return 1.0;
    }
    if (elapsed <= 0.0) {
        return 0.0;
    }
    if (fade.tickSteps && fade.steps > 0) {
        // Measured from SR01 original framebuffer captures: transition 3 has
        // 16 steps, each lasting 3 ticks at 30 Hz (1.6 s total):
        //   alpha = min(16, floor(round(elapsed*30) / 3)) / 16
        const long ticks = std::lround(elapsed * 30.0);
        const int step = std::clamp(static_cast<int>(ticks / 3), 0, fade.steps);
        return static_cast<double>(step) / static_cast<double>(fade.steps);
    }
    if (fade.steps > 0) {
        const double step = fade.seconds / fade.steps;
        return std::min(1.0, std::floor(elapsed / step) / fade.steps);
    }
    return elapsed / fade.seconds;
}

bool backgroundCueReached(const ReaderView& view, const format::AnimeCue& cue) {
    if (cue.group >= 0 && view.backgroundGroupTicksValid) {
        if (cue.transition == 0) {
            return cue.time <= view.sceneTimeSeconds + 1e-9;
        }
        // BGANIM groups with a transition gate on the current raw audio time.
        // Their 16-step fade still consumes delta ticks; only the entry gate
        // is unquantized (SR09 1.001/11.45/35.62/51/83.575/135.5 captures).
        return cue.time <= view.timeSeconds + 1e-9;
    }
    return cue.time <= view.visualTimeSeconds + 1e-9;
}

std::uint64_t mixRandomSeed(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

std::size_t randomBackgroundIndex(const format::RandomBackground& rb,
                                  std::uint32_t seed, std::uint64_t slot) {
    const std::size_t count = rb.images.size();
    if (count <= 1) {
        return 0;
    }
    const std::uint64_t base =
        mixRandomSeed(static_cast<std::uint64_t>(seed) ^ 0x1234ULL) % count;
    const std::uint64_t step =
        1 + mixRandomSeed(static_cast<std::uint64_t>(seed) ^ 0xabcdefULL) % (count - 1);
    return static_cast<std::size_t>(
        (base + (slot % count) * step) % count);
}

bool drawRandomBackground(Canvas& canvas, const ReaderView& view) {
    if (view.song == nullptr || view.song->randomBackground.images.empty()) {
        return false;
    }
    const auto& rb = view.song->randomBackground;
    const double visualTime = std::max(0.0, view.visualTimeSeconds);
    std::uint64_t slot = 0;
    double fade = 1.0;
    if (view.anime && rb.intervalSeconds > 0.0) {
        const double position = visualTime / rb.intervalSeconds;
        slot = static_cast<std::uint64_t>(std::floor(position));
        if (slot > 0 && rb.fadeSeconds > 0.0) {
            const double fraction = position - static_cast<double>(slot);
            fade = std::clamp(fraction * rb.intervalSeconds / rb.fadeSeconds,
                              0.0, 1.0);
        }
    }
    const auto drawOne = [&](std::size_t index, double alpha) {
        if (index >= rb.images.size() || view.textures == nullptr) {
            return;
        }
        const std::filesystem::path path =
            view.song->root / "bg" / rb.images[index];
        const Texture* texture = view.textures->get(path);
        if (texture == nullptr || texture->width() <= 0 || texture->height() <= 0) {
            return;
        }
        const double canvasW = static_cast<double>(ui::kCanvasWidth);
        const double canvasH = static_cast<double>(ui::kCanvasHeight);
        const double scale = std::min(canvasW / texture->width(),
                                      canvasH / texture->height());
        const int w = std::max(1, static_cast<int>(std::lround(texture->width() * scale)));
        const int h = std::max(1, static_cast<int>(std::lround(texture->height() * scale)));
        const SDL_Rect dst{(ui::kCanvasWidth - w) / 2, (ui::kCanvasHeight - h) / 2, w, h};
        const Uint8 level = static_cast<Uint8>(
            std::clamp(alpha, 0.0, 1.0) * 255.0);
        drawTexture(canvas, texture, dst, nullptr,
                    SDL_Color{255, 255, 255, level});
    };
    const std::uint32_t seed = view.randomBackgroundSeed;
    const double baseAlpha = std::clamp(rb.alpha, 0.0, 1.0);
    const std::size_t current = randomBackgroundIndex(rb, seed, slot);
    if (slot > 0 && fade < 1.0) {
        const std::size_t previous = randomBackgroundIndex(rb, seed, slot - 1);
        drawOne(previous, baseAlpha);
        drawOne(current, baseAlpha * fade);
    } else {
        drawOne(current, baseAlpha);
    }
    return true;
}

void drawBackground(Canvas& canvas, const ReaderView& view) {
    if (view.song == nullptr) {
        return;
    }
    if (view.backgroundPath.empty() && drawRandomBackground(canvas, view)) {
        return;
    }

    std::filesystem::path path = view.backgroundPath;
    double alpha = 1.0;
    int explicitStep = -1;
    const format::AnimeCue* active = nullptr;
    const format::AnimeCue* previous = nullptr;
    if (path.empty() && !view.song->anime.empty()) {
        for (const auto& cue : view.song->anime) {
            // BGANIM/character layers are driven by the 30Hz scene delta
            // accumulator; BGPIC transitions stay on the visual clock.
            // transition0 BGANIM uses the scene tick clock; transitioned
            // BGANIM uses current audio time to gate group entry.
            if (backgroundCueReached(view, cue)) {
                previous = active;
                active = &cue;
            }
        }
        if (active != nullptr) {
            const double elapsed = view.visualTimeSeconds - active->time;
            // Tick-based transitions (types 1..4) are driven by the integer
            // delta accumulator; character animation still uses the visual
            // clock.
            const double fadeElapsed = view.timeSeconds - active->time;
            path = backgroundImageForCue(
                view, *active, view.anime ? elapsed : 0.0,
                active->group >= 0 && view.backgroundGroupTicksValid
                    ? view.backgroundGroupFrame
                    : -1);
            const bool tickDriven =
                view.anime && view.backgroundTransitionTicksValid &&
                view.bganimFadeSeconds <= 0.0 &&
                active->transition >= 1 && active->transition <= 4;
            const double fade =
                !view.anime ? 1.0
                            : tickDriven
                                  ? static_cast<double>(view.backgroundTransitionStep) / 16.0
                                  : cueAlpha(view, *active, fadeElapsed);
            if (view.anime && previous != nullptr && fade < 1.0) {
                const std::filesystem::path previousPath =
                    backgroundImageForCue(view, *previous, view.visualTimeSeconds - previous->time);
                const Texture* previousTexture = view.textures->get(previousPath);
                if (previousTexture != nullptr) {
                    drawTexture(canvas, previousTexture,
                                SDL_Rect{0, 0, previousTexture->width(), previousTexture->height()});
                }
            }
            alpha = fade;
            explicitStep =
                tickDriven ? view.backgroundTransitionStep : -1;
        }
    }
    if (path.empty() && !view.song->backgroundBase.empty()) {
        try {
            path = format::resolveInside(view.song->root, view.song->backgroundBase);
        } catch (const std::exception&) {
            return;
        }
    }
    if (path.empty()) {
        return;
    }

    const Texture* texture = view.textures->get(path);
    if (texture != nullptr) {
        // Stepped transitions (3/4) store alpha as step*16 (clamped to 255),
        // matching the original /256 software blend exactly. Continuous
        // transitions keep the byte ramp.
        const bool stepped =
            view.bganimFadeSeconds <= 0.0 && active != nullptr &&
            (explicitStep >= 0 || active->transition == 3 || active->transition == 4);
        Uint8 level = static_cast<Uint8>(std::clamp(alpha, 0.0, 1.0) * 255.0);
        if (stepped) {
            if (explicitStep >= 0) {
                level = static_cast<Uint8>(
                    std::clamp(explicitStep * 16, 0, 255));
            } else if (alpha >= 1.0) {
                level = 255;
            } else {
                const int step = std::clamp(
                    static_cast<int>(std::lround(std::clamp(alpha, 0.0, 1.0) * 16.0)),
                    0, 16);
                level = static_cast<Uint8>(std::clamp(step * 16, 0, 255));
            }
        }
        drawTexture(canvas, texture, SDL_Rect{0, 0, texture->width(), texture->height()},
                    nullptr, SDL_Color{255, 255, 255, level});
    }
}

void drawCharacter(Canvas& canvas, const ReaderView& view) {
    if (view.song == nullptr || view.song->characterCues.empty() ||
        view.song->mouths.empty()) {
        return;
    }

    const double characterTime = view.characterTimeSeconds;
    const format::CharacterCue* active = nullptr;
    for (const auto& cue : view.song->characterCues) {
        if (cue.time < characterTime) {
            active = &cue;
        }
    }
    if (active == nullptr) {
        return;
    }

    const auto mouth = std::find_if(
        view.song->mouths.begin(), view.song->mouths.end(),
        [&](const format::MouthAnimation& item) { return item.id == active->group; });
    if (mouth == view.song->mouths.end() || mouth->frames.empty() ||
        mouth->cellW <= 0 || mouth->cellH <= 0) {
        return;
    }

    const auto durationOf = [&](const format::MouthFrame& frame) {
        return std::max(0.001, view.mouthUnitMs > 0.0 ? view.mouthUnitMs / 1000.0
                                                      : frame.duration);
    };

    const double elapsed = std::max(
        0.0, view.characterVisualTimeSeconds - active->time +
                 view.mouthStartOffsetMs / 1000.0);
    std::size_t frameIndex = 0;
    if (view.anime) {
        if (mouth->loop) {
            double total = 0.0;
            for (const auto& frame : mouth->frames) {
                total += durationOf(frame);
            }
            double position = std::fmod(elapsed, total);
            for (std::size_t i = 0; i < mouth->frames.size(); ++i) {
                const double duration = durationOf(mouth->frames[i]);
                if (position < duration) {
                    frameIndex = i;
                    break;
                }
                position -= duration;
            }
        } else {
            double position = elapsed;
            for (std::size_t i = 0; i < mouth->frames.size(); ++i) {
                const double duration = durationOf(mouth->frames[i]);
                if (position < duration) {
                    frameIndex = i;
                    break;
                }
                position -= duration;
                frameIndex = i;
            }
        }
    }

    const format::MouthFrame& frame = mouth->frames[frameIndex];
    const Texture* texture = view.textures->get(
        view.song->root / mouth->file, false, false, false, true);
    if (texture == nullptr) {
        return;
    }
    const int cols = std::max(1, texture->width() / mouth->cellW);
    const int rows = std::max(1, texture->height() / mouth->cellH);
    const int cell = frame.index;
    if (cell < 0 || cell >= cols * rows) {
        return;
    }
    const SDL_Rect src{(cell % cols) * mouth->cellW, (cell / cols) * mouth->cellH,
                       mouth->cellW, mouth->cellH};
    const SDL_Rect dst{view.song->characterX, view.song->characterY,
                       mouth->cellW, mouth->cellH};
    drawTexture(canvas, texture, dst, &src);
}

// Opening curtain. Only draws while the clock is negative (pre-roll); at song
// time >= 0 it is fully open and this returns immediately, so normal playback is
// unaffected.
//
// Measured from the SR03 capture: the opening starts at song -0.721 s, hides one
// 24 px strip every 1/30 s, and is done at song -0.188 s.
void drawCurtain(Canvas& canvas, const ReaderView& view) {
    if (view.song == nullptr || view.ui == nullptr || view.introSeconds <= 0.0 ||
        view.timeSeconds >= 0.0) {
        return;
    }
    const auto strip = view.ui->sprites.find("curtain");
    if (strip == view.ui->sprites.end()) {
        return;
    }

    // Engine state machine (SR.exe 0x44E8B2). Sub-state 0 holds the closed curtain
    // for 0x3C = 60 ticks. Sub-state 1 then hides curtain[18 - t] at 30 Hz; the
    // update counter is incremented before the branch, so the first opening tick
    // already has t = 1. It hands over at t = 0x15 = 21, which is when the music
    // starts. The title uses y = 0x71 - 24 * t, i.e. it starts one tick earlier
    // than the visible strip movement.
    const double elapsed = view.timeSeconds + view.introSeconds;
    const double step = 1.0 / 30.0;
    const double openStart = view.introSeconds - 20.0 * step;
    const int tickIndex = static_cast<int>(std::floor((elapsed - openStart) / step));
    const int hidden = std::clamp(tickIndex, 0, 19);
    if (hidden >= 19) {
        return;
    }

    const Texture* curtain = view.textures->get(view.ui->root / strip->second.file);
    if (curtain == nullptr) {
        return;
    }

    const SDL_Rect bgRect{0, 0, 1280, 450};
    const int bottom = std::min(450, (19 - hidden) * 24);
    canvas.setClipRect(&bgRect);
    // The 1280x72 texture is three 24 px frames. Frame 0 is the plain velvet
    // strip and repeats vertically; frame 2 carries the scalloped gold trim.
    // Reference frame 12.00 matches frame 0 tiled every 24 px (mean diff 3.4),
    // so do not stretch it. Overlay the trim (rows 20..71, 52 px) at the bottom.
    for (int y = 0; y < bottom - 52; y += 24) {
        const int height = std::min(24, bottom - 52 - y);
        const SDL_Rect bodySrc{0, 0, 1280, height};
        const SDL_Rect bodyDst{0, y, 1280, height};
        canvas.copy(*curtain, &bodySrc, bodyDst, SDL_Color{255, 255, 255, 255});
    }
    const SDL_Rect edgeSrc{0, 20, 1280, 52};
    const SDL_Rect edgeDst{0, bottom - 52, 1280, 52};
    canvas.copy(*curtain, &edgeSrc, edgeDst, SDL_Color{255, 255, 255, 255});
    canvas.setClipRect(nullptr);

    // The localized curtain logo (`curtain_xx.png`, the `title` widget at
    // 361,137 562x220) starts two ticks earlier than the strips and then rides
    // up at the same 24 px per tick. Captured ellipse top: 251 (closed), 203
    // (-48 px while still closed), then 179/155/131/107 at the first four
    // strips, i.e. offset = 24 * (hidden + 2).
    const Texture* titleSprite = view.textures->get(
        view.song->root / "bg" / ("curtain_" + view.language + ".png"));
    if (titleSprite != nullptr) {
        const int width = titleSprite->width();
        const int height = titleSprite->height();
        const int x = view.ui->titlePanel.x + (view.ui->titlePanel.w - width) / 2;
        const int offset = std::clamp((tickIndex + 2) * 24, 0, 480);
        const int y = view.ui->titlePanel.y - offset;
        if (y + height > 0) {
            canvas.setClipRect(&bgRect);
            canvas.copy(*titleSprite, nullptr, SDL_Rect{x, y, width, height},
                        SDL_Color{255, 255, 255, 255});
            canvas.setClipRect(nullptr);
        }
    }
}

// State-5 closing curtain: mirror of the opening animation. Each fade tick
// closes one 24 px strip from the top; the trim edge follows one strip behind.
void drawFadeCurtain(Canvas& canvas, const ReaderView& view) {
    if (!view.fadeCurtain || view.fadeTicks <= 0 || view.song == nullptr ||
        view.ui == nullptr) {
        return;
    }
    const auto strip = view.ui->sprites.find("curtain");
    if (strip == view.ui->sprites.end()) {
        return;
    }
    const Texture* curtain = view.textures->get(view.ui->root / strip->second.file);
    if (curtain == nullptr) {
        return;
    }
    const SDL_Rect bgRect{0, 0, 1280, 450};
    // Original state-5 curtain keeps advancing beyond the 450px background
    // clip; the canvas clip trims it. Clamping the bottom at 450 would place
    // the scalloped bottom edge on-screen at the end of the fade instead of
    // letting the solid body fill the last rows.
    const int bottom = view.fadeTicks * 24;
    canvas.setClipRect(&bgRect);
    for (int y = 0; y < bottom - 52; y += 24) {
        const int height = std::min(24, bottom - 52 - y);
        const SDL_Rect bodySrc{0, 0, 1280, height};
        const SDL_Rect bodyDst{0, y, 1280, height};
        canvas.copy(*curtain, &bodySrc, bodyDst, SDL_Color{255, 255, 255, 255});
    }
    const SDL_Rect edgeSrc{0, 20, 1280, 52};
    const SDL_Rect edgeDst{0, bottom - 52, 1280, 52};
    canvas.copy(*curtain, &edgeSrc, edgeDst, SDL_Color{255, 255, 255, 255});
    canvas.setClipRect(nullptr);
}

void drawScore(Canvas& canvas, const ReaderView& view) {
    if (!view.drawScore || view.ui == nullptr) {
        return;
    }

    const int score = std::clamp(view.score, 0, 999999999);
    int remaining = score;
    int significant = 1;
    for (int value = score; value >= 10; value /= 10) {
        ++significant;
    }
    // SongScoreFrame.png already carries the dim leading-zero placeholders;
    // the engine only draws digits from the least significant up to the first
    // significant digit (opaque key-color cells, no tint).
    for (std::size_t i = 0;
         i < view.ui->scoreDigits.size() && i < 9 &&
         static_cast<int>(i) < significant;
         ++i) {
        const ui::Point& point = view.ui->scoreDigits[i];
        const SDL_Rect dst{view.ui->scoreFrame.x + point.x,
                           view.ui->scoreFrame.y + point.y, 18, 29};
        drawCell(canvas, view, "score_digits", remaining % 10, dst);
        remaining /= 10;
    }

    const int gauge = std::clamp(view.gauge, 0, 59);
    const int big = gauge / 10;
    const int small = gauge % 10;
    // 0x4516AF..0x4516DB: when gauge < 40 lit slots use frames 1/2; at
    // >= 40 the big gauge loops through 3 animation frames (1,3,5 for slots
    // 0..2 and 2,4,6 for slots 3..4). State 3 maps to 1 (0x4516BE).
    const int effAnim = view.gaugeAnim == 3 ? 1 : view.gaugeAnim;
    for (int i = 0; i < static_cast<int>(view.ui->gaugeBig.size()); ++i) {
        const ui::Point& point = view.ui->gaugeBig[i];
        const SDL_Rect dst{view.ui->scoreFrame.x + point.x,
                           view.ui->scoreFrame.y + point.y, 34, 38};
        const int base = i >= 3 ? 2 : 1;
        const int frame = i < big ? (gauge >= 40 ? base + effAnim * 2 : base) : 0;
        drawCell(canvas, view, "gauge_big", frame, dst);
    }
    for (int i = 0; i < static_cast<int>(view.ui->gaugeSmall.size()); ++i) {
        const ui::Point& point = view.ui->gaugeSmall[i];
        const SDL_Rect dst{view.ui->scoreFrame.x + point.x,
                           view.ui->scoreFrame.y + point.y, 15, 17};
        drawCell(canvas, view, "gauge_small", i <= small ? 1 : 0, dst);
    }
}

void drawNotes(Canvas& canvas, const ReaderView& view) {
    if (!view.showNotes || view.song == nullptr || view.ui == nullptr) {
        return;
    }

    // Re-declare vector include friendliness: noteTimers is parallel to
    // view.song->notes (package note order).
    const SDL_Rect sheet = toRect(view.ui->sheet);
    // Original 0x44F370 intersects note sprites with the local playfield
    // rect {11, 0, 1013, 270}, i.e. the sheet's 11px left border is not
    // part of the note viewport (0x483F10 intersection, then 0x493AA0).
    const SDL_Rect noteClip{sheet.x + 11, sheet.y, std::max(0, sheet.w - 11),
                            sheet.h};
    canvas.setClipRect(&noteClip);

    // The retail 0x4518C2 path snapshots the stream position as integer
    // milliseconds (floor(words*1000/88200)) before computing the note x.
    // Compare note seconds on that same millisecond grid in integer-scaled
    // form to avoid binary-float values like 347.999999 flooring to 347.
    const double currentMs = std::floor(view.timeSeconds * 1000.0);
    const SDL_Color autoTint = parseHexColor(view.ui->autoTint, SDL_Color{138, 138, 138, 255});

    struct VisibleNote {
        int x = 0;
        int y = 0;
        int lane = 0;
        int displayLane = 0;
        int spriteIndex = 0;
        SDL_Color color{255, 255, 255, 255};
    };
    std::vector<VisibleNote> visible;
    visible.reserve(16);
    std::size_t noteIndex = 0;
    for (const format::PackageNote& note : view.song->notes) {
        const int timer =
            noteIndex < view.noteTimers.size() ? view.noteTimers[noteIndex] : 1;
        ++noteIndex;
        int lane = note.lane;
        if (lane < 0 && !note.key.empty()) {
            lane = sr::laneForChar(note.key.front());
        }
        if (lane < 0) {
            continue;
        }
        // Hard charts use the full 30-key lane index; note geometry repeats
        // every 10 lanes. Normal/Easy collapse to the shared 0..7 lanes.
        const int displayLane = collapseLane(lane, view.difficulty);
        if (displayLane < 0) {
            continue;
        }
        const int laneIndex = displayLane % static_cast<int>(view.ui->noteY.size());

        const double offset =
            ((note.time * 1000.0 - currentMs) * 3.0) / 10.0;
        // Original engine truncates toward -inf: notes at positive
        // fractional offsets sit one pixel further left than lround would put them.
        const int x = view.ui->sheet.x + view.ui->hitLineX +
                      static_cast<int>(std::floor(offset));
        if (x > view.ui->sheet.x + view.ui->sheet.w || x + 41 < view.ui->sheet.x) {
            continue;
        }

        const int hitOffsetY = timer > 1 ? (timer - 1) * 4 : 0;
        const int y = view.ui->sheet.y + view.ui->noteY[laneIndex] + hitOffsetY;
        const int spriteIndex = view.ui->noteSprite[laneIndex];
        const bool autoNote = note.autoPlay ||
                              (view.difficulty == Difficulty::Easy &&
                               (displayLane < 2 || displayLane > 5));
        const SDL_Color color = autoNote ? autoTint : SDL_Color{255, 255, 255, 255};
        visible.push_back(VisibleNote{x, y, lane, displayLane, spriteIndex, color});
    }
    // Retail draws the complete stem/head pass first and the alphabet pass
    // second. For overlapping chord notes this matters where a following
    // note's semi-transparent edge crosses the previous note's letter
    // (SR09 137.003 U + D chord; 4 pixels differ if interleaved per note).
    for (const auto& item : visible) {
        drawCell(canvas, view, "note", item.spriteIndex,
                 SDL_Rect{item.x, item.y, 41, 99}, item.color);
    }
    for (const auto& item : visible) {
        // Atlas rows are two note orientations: 0..4 head at the bottom,
        // 5..9 head at the top. The letter follows the head, not the stem.
        const int letterY = item.spriteIndex >= 5 ? 0 : 64;
        const int alphabetLane =
            view.difficulty == Difficulty::Hard ? item.lane : item.displayLane;
        drawCell(canvas, view, "alphabet", alphabetLane,
                 SDL_Rect{item.x, item.y + letterY, 41, 35});
    }

    canvas.setClipRect(nullptr);
}

void drawFrames(Canvas& canvas, const ReaderView& view) {
    drawNamed(canvas, view, "frame_top", toRect(view.ui->frameTop));
    drawNamed(canvas, view, "frame_left", toRect(view.ui->frameLeft));
    drawNamed(canvas, view, "frame_right", toRect(view.ui->frameRight));
    // The original UI pack has no separate bottom-frame texture and the
    // framebuffer shows the background there (D-2026-10-18-10). Only draw it
    // when a UI pack actually provides one (e.g. assets/ui/default).
    if (view.ui->frameBottom.w > 0 && view.ui->frameBottom.h > 0 &&
        view.ui->sprites.find("frame_bottom") != view.ui->sprites.end()) {
        drawNamed(canvas, view, "frame_bottom", toRect(view.ui->frameBottom));
    }
}

void drawCaption(Canvas& canvas, const ReaderView& view) {
    if (view.captionMode == 0) {
        return;
    }
    drawCell(canvas, view,
             view.captionMode == 1 ? "caption_auto" : "caption_demo",
             view.captionFrame, toRect(view.ui->captionPanel));
}

void drawLyricsLayer(Canvas& canvas, const ReaderView& view) {
    if (view.wordMode == 0 || view.song == nullptr || view.ui == nullptr) {
        return;
    }
    LyricOverlay overlay;
    if (!buildLyricOverlay(*view.song, view.language, view.visualTimeSeconds,
                           view.wordMode, &overlay)) {
        return;
    }
    // The 1152x38 WordP surface sits 12px below the neutral layout panel top
    // (original screen y=387 for layout y=375) and is vertically flipped.
    overlay.x = view.ui->wordPanel.x;
    overlay.y = view.ui->wordPanel.y + 12;
    canvas.drawLyricOverlay(overlay.base.data(), overlay.outline.data(),
                            overlay.width, overlay.height, overlay.x, overlay.y, true);
}

void drawContinueOverlay(Canvas& canvas, const ReaderView& view) {
    if (!view.overlayVisible || view.overlayFrame < 0) {
        return;
    }
    drawCell(canvas, view, "continue_count", view.overlayFrame,
             toRect(view.ui->continueCount));
    drawNamed(canvas, view, "continue_info", toRect(view.ui->continueInfo));
}

} // namespace

void drawReader(Canvas& canvas, const ReaderView& view,
                const game::ClefAnimation& clef) {
    if (view.ui == nullptr || view.textures == nullptr) {
        return;
    }

    drawBackground(canvas, view);
    drawCharacter(canvas, view);
    drawFadeCurtain(canvas, view);
    drawCurtain(canvas, view);
    drawLyricsLayer(canvas, view);

    drawNamed(canvas, view, "sheet", toRect(view.ui->sheet));
    drawNamed(canvas, view, "score_frame", toRect(view.ui->scoreFrame));
    drawScore(canvas, view);
    drawNotes(canvas, view);

    const game::ClefSize clefSize = clef.size();
    const game::ClefPoint clefPos = clef.topLeft();
    drawNamed(canvas, view, "clef",
              SDL_Rect{clefPos.x, clefPos.y, clefSize.width, clefSize.height});

    if (view.lampVisible) {
        drawNamed(canvas, view, "hit_lamp", toRect(view.ui->hitLamp));
    }
    drawFrames(canvas, view);
    drawCaption(canvas, view);
    drawContinueOverlay(canvas, view);
}

} // namespace sr::render
