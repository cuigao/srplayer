#pragma once

#include <SDL.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sr::render {

class Texture;

enum class DrawOpKind {
    FillRect,
    Copy,
};

struct DrawOp {
    std::uint64_t sequence = 0;
    DrawOpKind kind = DrawOpKind::FillRect;
    std::string texture;
    bool hasSrc = false;
    SDL_Rect src{0, 0, 0, 0};
    SDL_Rect dst{0, 0, 0, 0};
    SDL_Color color{255, 255, 255, 255};
    bool hasClip = false;
    SDL_Rect clip{0, 0, 0, 0};
};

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

// Records draw calls without touching SDL or OpenGL. Used by the headless
// fixture reader to execute the real drawReader path and emit draw cues.
class HeadlessCanvas : public Canvas {
public:
    void fillRect(const SDL_Rect& rect, SDL_Color color) override;
    void copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
              SDL_Color color) override;
    void setClipRect(const SDL_Rect* rect) override;
    void flush() override {}

    const std::vector<DrawOp>& ops() const { return ops_; }
    void clear();

private:
    std::vector<DrawOp> ops_;
    std::uint64_t nextSequence_ = 0;
    bool hasClip_ = false;
    SDL_Rect clip_{0, 0, 0, 0};
};

// OpenGL 3.3 sprite batch. Logical coordinates are 1280x720 with the origin at
// the top left, matching SDL_RenderSetLogicalSize.
class GlCanvas : public Canvas {
public:
    GlCanvas();
    ~GlCanvas() override;

    GlCanvas(const GlCanvas&) = delete;
    GlCanvas& operator=(const GlCanvas&) = delete;

    bool init(std::string* error = nullptr);

    // Called once per frame; computes the letterboxed viewport and clears.
    void beginFrame(int drawableWidth, int drawableHeight);
    void endFrame();

    void fillRect(const SDL_Rect& rect, SDL_Color color) override;
    void copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
              SDL_Color color) override;
    void setClipRect(const SDL_Rect* rect) override;
    void flush() override;

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace sr::render
