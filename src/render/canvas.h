#pragma once

#include <SDL.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sr::render {

// Backdrop clear color used by every Reader rendering backend (SDL / GL).
inline constexpr std::uint8_t kReaderClearR = 12;
inline constexpr std::uint8_t kReaderClearG = 12;
inline constexpr std::uint8_t kReaderClearB = 18;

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

    // Original lyric band compositing:
    //   dst = sat_add(sat_sub(dst, outline), base)
    // applied per pixel; base/outline are w*h bottom-up 8-bit surfaces and are
    // flipped vertically when flipY is true. Backends without exact support
    // may leave this as a no-op.
    virtual void drawLyricOverlay(const std::uint8_t* base,
                                  const std::uint8_t* outline,
                                  int width, int height, int x, int y, bool flipY) {
        (void)base; (void)outline; (void)width; (void)height;
        (void)x; (void)y; (void)flipY;
    }

    // Flushes pending geometry. No-op for immediate backends.
    virtual void flush() {}
};

class SdlCanvas : public Canvas {
public:
    explicit SdlCanvas(SDL_Renderer* renderer) : renderer_(renderer) {}
    ~SdlCanvas() override;

    void fillRect(const SDL_Rect& rect, SDL_Color color) override;
    void copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
              SDL_Color color) override;
    void setClipRect(const SDL_Rect* rect) override;
    void drawLyricOverlay(const std::uint8_t* base, const std::uint8_t* outline,
                          int width, int height, int x, int y, bool flipY) override;

    SDL_Renderer* renderer() const { return renderer_; }

    // Smooth magnification of the 1280x720 logical scene (same source
    // resolution as the original framebuffer -> D3D9 quad); 1:1 keeps
    // nearest sampling so windowed pixel baselines stay exact.
    void setLinearScaling(bool linear) { linearScaling_ = linear; }
    bool linearScaling() const { return linearScaling_; }

private:
    SDL_Renderer* renderer_ = nullptr;
    bool linearScaling_ = false;
    SDL_Texture* lyricTexture_ = nullptr;
    int lyricTexW_ = 0;
    int lyricTexH_ = 0;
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

// Software 1280x720 pixel surface used for headless visual verification. It
// mirrors the clone's drawReader path with integer pixel compositing and
// produces BGRA frames in the same byte layout as the original framebuffer
// dump (SRHOOK_FB_DUMP). Alpha in the exported buffer is forced to 0, matching
// the original A8R8G8B8 scene texture which is consumed as X8R8G8B8.
class PixelCanvas : public Canvas {
public:
    PixelCanvas(int width = 1280, int height = 720);

    void fillRect(const SDL_Rect& rect, SDL_Color color) override;
    void copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
              SDL_Color color) override;
    void setClipRect(const SDL_Rect* rect) override;
    void drawLyricOverlay(const std::uint8_t* base, const std::uint8_t* outline,
                          int width, int height, int x, int y, bool flipY) override;

    void clear();
    int width() const { return width_; }
    int height() const { return height_; }
    const std::vector<std::uint8_t>& bgra() const { return pixels_; }
    void saveRaw(const std::string& path) const;

private:
    void blendPixel(int x, int y, std::uint8_t r, std::uint8_t g, std::uint8_t b,
                    std::uint8_t a);

    int width_ = 1280;
    int height_ = 720;
    std::vector<std::uint8_t> pixels_;
    bool hasClip_ = false;
    SDL_Rect clip_{0, 0, 0, 0};
};

// Post-scale filter used when the output drawable differs from 1280x720.
enum class ScaleFilter {
    Bilinear,
    Fsr1,
    Bicubic,
    Sharp,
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
    void setScaleFilter(ScaleFilter filter);

    // Called once per frame; computes the letterboxed viewport and clears.
    void beginFrame(int drawableWidth, int drawableHeight,
                    SDL_Color clear = SDL_Color{12, 12, 18, 255});
    void endFrame();

    void fillRect(const SDL_Rect& rect, SDL_Color color) override;
    void copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
              SDL_Color color) override;
    void setClipRect(const SDL_Rect* rect) override;
    void drawLyricOverlay(const std::uint8_t* base, const std::uint8_t* outline,
                          int width, int height, int x, int y, bool flipY) override;
    void flush() override;

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace sr::render
