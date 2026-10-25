#include "render/reader_scene.h"

#include "core/chart.h"

#include <algorithm>
#include <cmath>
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

void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderFillRect(renderer, &rect);
}

void drawTexture(SDL_Renderer* renderer, const Texture* texture, const SDL_Rect& dst,
                 const SDL_Rect* src = nullptr, SDL_Color color = SDL_Color{255, 255, 255, 255}) {
    if (texture == nullptr || texture->get() == nullptr) {
        return;
    }
    SDL_SetTextureColorMod(texture->get(), color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(texture->get(), color.a);
    SDL_RenderCopy(renderer, texture->get(), src, &dst);
    SDL_SetTextureColorMod(texture->get(), 255, 255, 255);
    SDL_SetTextureAlphaMod(texture->get(), 255);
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

void drawNamed(SDL_Renderer* renderer, const ReaderView& view, const std::string& name,
               const SDL_Rect& dst, SDL_Color color = SDL_Color{255, 255, 255, 255}) {
    drawTexture(renderer, spriteTexture(view, name), dst, nullptr, color);
}

void drawCell(SDL_Renderer* renderer, const ReaderView& view, const std::string& name,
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
        drawNamed(renderer, view, name, dst, color);
        return;
    }
    const int count = sprite.cols * sprite.rows;
    if (cell < 0 || cell >= count) {
        return;
    }
    const int col = cell % sprite.cols;
    const int row = cell / sprite.cols;
    const SDL_Rect src{col * sprite.cellW, row * sprite.cellH, sprite.cellW, sprite.cellH};
    drawTexture(renderer,
                view.textures->get(view.ui->root / sprite.file, grayscale, transparentBlack,
                                   maskPanelBackground),
                dst, &src, color);
}

std::filesystem::path backgroundImageForCue(const ReaderView& view, const format::AnimeCue& cue,
                                            double elapsed) {
    if (cue.group >= 0) {
        const auto group = std::find_if(
            view.song->backgroundGroups.begin(), view.song->backgroundGroups.end(),
            [&](const format::BackgroundFrameGroup& item) { return item.id == cue.group; });
        if (group != view.song->backgroundGroups.end() && !group->images.empty()) {
            std::size_t index = 0;
            if (view.bganimFrameMs > 0.0 && group->images.size() > 1) {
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
};

CueFade fadeForTransition(int transition) {
    switch (transition) {
    case 1:
        return CueFade{0.50, 0};
    case 4:
        return CueFade{2.133, 16};
    default:
        return CueFade{0.0, 0};
    }
}

double cueAlpha(const ReaderView& view, const format::AnimeCue& cue, double elapsed) {
    CueFade fade = fadeForTransition(cue.transition);
    if (view.bganimFadeSeconds > 0.0) {
        fade = CueFade{view.bganimFadeSeconds, 0};
    }
    if (fade.seconds <= 0.0 || elapsed >= fade.seconds) {
        return 1.0;
    }
    if (elapsed <= 0.0) {
        return 0.0;
    }
    if (fade.steps > 0) {
        const double step = fade.seconds / fade.steps;
        return std::min(1.0, std::floor(elapsed / step) / fade.steps);
    }
    return elapsed / fade.seconds;
}

void drawBackground(SDL_Renderer* renderer, const ReaderView& view) {
    if (view.song == nullptr) {
        return;
    }

    std::filesystem::path path = view.backgroundPath;
    double alpha = 1.0;
    if (path.empty() && !view.song->anime.empty()) {
        const format::AnimeCue* active = nullptr;
        const format::AnimeCue* previous = nullptr;
        for (const auto& cue : view.song->anime) {
            if (cue.time <= view.timeSeconds) {
                previous = active;
                active = &cue;
            }
        }
        if (active != nullptr) {
            const double elapsed = view.timeSeconds - active->time;
            path = backgroundImageForCue(view, *active, elapsed);
            const double fade = cueAlpha(view, *active, elapsed);
            if (previous != nullptr && fade < 1.0) {
                const std::filesystem::path previousPath =
                    backgroundImageForCue(view, *previous, view.timeSeconds - previous->time);
                const Texture* previousTexture = view.textures->get(previousPath);
                if (previousTexture != nullptr) {
                    drawTexture(renderer, previousTexture,
                                SDL_Rect{0, 0, previousTexture->width(), previousTexture->height()});
                }
                alpha = fade;
            }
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
        const auto level = static_cast<Uint8>(std::clamp(alpha, 0.0, 1.0) * 255.0);
        drawTexture(renderer, texture, SDL_Rect{0, 0, texture->width(), texture->height()},
                    nullptr, SDL_Color{255, 255, 255, level});
    }
}

void drawCharacter(SDL_Renderer* renderer, const ReaderView& view) {
    if (view.song == nullptr || view.song->characterCues.empty() ||
        view.song->mouths.empty()) {
        return;
    }

    const format::CharacterCue* active = nullptr;
    for (const auto& cue : view.song->characterCues) {
        if (cue.time <= view.timeSeconds) {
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
        0.0, view.timeSeconds - active->time + view.mouthStartOffsetMs / 1000.0);
    std::size_t frameIndex = 0;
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
    drawTexture(renderer, texture, dst, &src);
}

void drawScore(SDL_Renderer* renderer, const ReaderView& view) {
    if (!view.drawScore || view.ui == nullptr) {
        return;
    }

    const int score = std::clamp(view.score, 0, 999999999);
    int remaining = score;
    int significant = 1;
    for (int value = score; value >= 10; value /= 10) {
        ++significant;
    }
    const SDL_Color dim = SDL_Color{110, 110, 110, 255};
    for (std::size_t i = 0; i < view.ui->scoreDigits.size() && i < 9; ++i) {
        const ui::Point& point = view.ui->scoreDigits[i];
        const SDL_Rect dst{view.ui->scoreFrame.x + point.x,
                           view.ui->scoreFrame.y + point.y, 18, 29};
        const bool leading = static_cast<int>(i) >= significant;
        drawCell(renderer, view, "score_digits", remaining % 10, dst,
                 leading ? dim : SDL_Color{255, 255, 255, 255}, leading, false, true);
        remaining /= 10;
    }

    const int gauge = std::clamp(view.gauge, 0, 59);
    const int big = gauge / 10;
    const int small = gauge % 10;
    for (int i = 0; i < static_cast<int>(view.ui->gaugeBig.size()); ++i) {
        const ui::Point& point = view.ui->gaugeBig[i];
        const SDL_Rect dst{view.ui->scoreFrame.x + point.x,
                           view.ui->scoreFrame.y + point.y, 34, 38};
        drawCell(renderer, view, "gauge_big", i < big ? 1 : 0, dst);
    }
    for (int i = 0; i < static_cast<int>(view.ui->gaugeSmall.size()); ++i) {
        const ui::Point& point = view.ui->gaugeSmall[i];
        const SDL_Rect dst{view.ui->scoreFrame.x + point.x,
                           view.ui->scoreFrame.y + point.y, 15, 17};
        drawCell(renderer, view, "gauge_small", i < small ? 1 : 0, dst);
    }
}

void drawNotes(SDL_Renderer* renderer, const ReaderView& view) {
    if (!view.showNotes || view.song == nullptr || view.ui == nullptr) {
        return;
    }

    const SDL_Rect sheet = toRect(view.ui->sheet);
    SDL_RenderSetClipRect(renderer, &sheet);

    const double currentTick = view.timeSeconds * static_cast<double>(view.song->tickRate);
    const SDL_Color autoTint = parseHexColor(view.ui->autoTint, SDL_Color{138, 138, 138, 255});

    for (const format::PackageNote& note : view.song->notes) {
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

        const double offset = (static_cast<double>(note.tick) - currentTick) / 294.0;
        const int x = view.ui->sheet.x + view.ui->hitLineX + static_cast<int>(std::lround(offset));
        if (x > view.ui->sheet.x + view.ui->sheet.w || x + 41 < view.ui->sheet.x) {
            continue;
        }

        const int y = view.ui->sheet.y + view.ui->noteY[laneIndex];
        const SDL_Rect dst{x, y, 41, 99};
        const int spriteIndex = view.ui->noteSprite[laneIndex];
        const bool autoNote = note.autoPlay ||
                              (view.difficulty == Difficulty::Easy &&
                               (displayLane < 2 || displayLane > 5));
        const SDL_Color color = autoNote ? autoTint : SDL_Color{255, 255, 255, 255};
        drawCell(renderer, view, "note", spriteIndex, dst, color);

        // Atlas rows are two note orientations: 0..4 head at the bottom,
        // 5..9 head at the top. The letter follows the head, not the stem.
        const int letterY = spriteIndex >= 5 ? 0 : 59;
        const int alphabetLane =
            view.difficulty == Difficulty::Hard ? lane : displayLane;
        drawCell(renderer, view, "alphabet", alphabetLane,
                 SDL_Rect{x, y + letterY, 41, 35});
    }

    SDL_RenderSetClipRect(renderer, nullptr);
}

void drawFrames(SDL_Renderer* renderer, const ReaderView& view) {
    drawNamed(renderer, view, "frame_top", toRect(view.ui->frameTop));
    drawNamed(renderer, view, "frame_left", toRect(view.ui->frameLeft));
    drawNamed(renderer, view, "frame_right", toRect(view.ui->frameRight));
    if (view.ui->frameBottom.w > 0 && view.ui->frameBottom.h > 0) {
        drawNamed(renderer, view, "frame_bottom", toRect(view.ui->frameBottom));
    }
}

} // namespace

void drawReader(SDL_Renderer* renderer, const ReaderView& view,
                const game::ClefAnimation& clef) {
    if (renderer == nullptr || view.ui == nullptr || view.textures == nullptr) {
        return;
    }

    drawBackground(renderer, view);
    drawCharacter(renderer, view);

    drawNamed(renderer, view, "sheet", toRect(view.ui->sheet));
    drawNamed(renderer, view, "score_frame", toRect(view.ui->scoreFrame));
    drawScore(renderer, view);
    drawNotes(renderer, view);

    const game::ClefSize clefSize = clef.size();
    const game::ClefPoint clefPos = clef.topLeft();
    drawNamed(renderer, view, "clef",
              SDL_Rect{clefPos.x, clefPos.y, clefSize.width, clefSize.height});

    if (view.lampVisible) {
        drawNamed(renderer, view, "hit_lamp", toRect(view.ui->hitLamp));
    }
    drawFrames(renderer, view);
}

} // namespace sr::render
