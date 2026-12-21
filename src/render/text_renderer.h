#pragma once

#include "render/texture.h"

#include <SDL.h>

#include <map>
#include <memory>
#include <string>

namespace sr::render {

class Canvas;

// Small Canvas-based text rasterizer for game-owned fallback/status text.
// It never depends on ImGui: Windows uses GDI into an RGBA alpha texture;
// non-Windows (and Windows with SR_TEXT_RENDERER=stb) uses stb_truetype to
// rasterize configured/system TTF/TTC fonts into the same RGBA texture form.
class TextRenderer {
public:
    TextRenderer(Backend backend, SDL_Renderer* renderer);
    ~TextRenderer();

    TextRenderer(const TextRenderer&) = delete;
    TextRenderer& operator=(const TextRenderer&) = delete;

    void clear();
    void setFontPath(const std::string& path);

    // Width/height of the rasterized glyph box (0 if unsupported).
    bool measure(const std::string& text, int pixelSize, int* width, int* height);

    // Draw top-left anchored text with the given tint color.
    bool draw(Canvas& canvas, const std::string& text, int pixelSize,
              SDL_Color color, int x, int y);

    // Draw outlined text: outline copies at cardinal/diagonal offsets plus fill.
    bool drawOutlined(Canvas& canvas, const std::string& text, int pixelSize,
                      SDL_Color color, SDL_Color outline, int outlineRadius,
                      int x, int y);

    // Horizontally centered in rect, top at rect.y + topOffset.
    bool drawCentered(Canvas& canvas, const std::string& text, int pixelSize,
                      SDL_Color color, const SDL_Rect& rect, int topOffset);

    // Centered both horizontally and vertically in rect.
    bool drawCenteredBoth(Canvas& canvas, const std::string& text, int pixelSize,
                          SDL_Color color, const SDL_Rect& rect);

private:
    struct Entry {
        Texture texture;
        int width = 0;
        int height = 0;
        int pad = 0;
    };

    struct Key {
        std::string text;
        int pixelSize = 0;
        bool operator<(const Key& other) const {
            if (pixelSize != other.pixelSize) {
                return pixelSize < other.pixelSize;
            }
            return text < other.text;
        }
    };

    Entry* get(const std::string& text, int pixelSize);
    Entry* rasterizeGdi(const std::string& text, int pixelSize);
    Entry* rasterizeStb(const std::string& text, int pixelSize);
    Entry* store(const Key& key, int width, int height, int pad,
                 const std::vector<std::uint8_t>& rgba);

    struct FontState;
    Backend backend_ = Backend::Sdl;
    SDL_Renderer* renderer_ = nullptr;
    std::string fontPath_;
    std::unique_ptr<FontState> font_;
    std::map<Key, Entry> cache_;
};

} // namespace sr::render
