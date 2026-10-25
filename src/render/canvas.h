#pragma once

#include <SDL.h>

#include <cstdint>

namespace sr::render {

class Texture;

// Minimal drawing surface used by the reader. The SDL implementation wraps
// SDL_Renderer; the OpenGL implementation batches textured quads.
class Canvas {
public:
    virtual ~Canvas() = default;

    virtual void fillRect(const SDL_Rect& rect, SDL_Color color) = 0;
    virtual void copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
                      SDL_Color color) = 0;
    virtual void setClipRect(const SDL_Rect* rect) = 0;

    // Flushes pending geometry. No-op for immediate backends.
    virtual void flush() {}
};

class SdlCanvas : public Canvas {
public:
    explicit SdlCanvas(SDL_Renderer* renderer) : renderer_(renderer) {}

    void fillRect(const SDL_Rect& rect, SDL_Color color) override;
    void copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
              SDL_Color color) override;
    void setClipRect(const SDL_Rect* rect) override;

    SDL_Renderer* renderer() const { return renderer_; }

private:
    SDL_Renderer* renderer_ = nullptr;
};

} // namespace sr::render
