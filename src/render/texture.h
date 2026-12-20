#pragma once

#include <SDL.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace sr::render {

enum class Backend { Sdl, Gl, Headless };

class Texture {
public:
    Texture() = default;
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;

    static Texture load(Backend backend, SDL_Renderer* renderer,
                        const std::filesystem::path& path, bool grayscale = false,
                        bool transparentBlack = false, bool maskPanelBackground = false,
                        bool transparentGreen = false);
    // Decode an in-memory PNG/BMP into an SDL or GL texture (menu card art).
    static Texture loadFromMemory(Backend backend, SDL_Renderer* renderer,
                                  const std::vector<std::uint8_t>& bytes);
    // Upload tightly packed RGBA8 pixels (straight alpha) as a texture.
    static Texture loadFromRgba(Backend backend, SDL_Renderer* renderer,
                                int width, int height,
                                const std::vector<std::uint8_t>& rgba);

    SDL_Texture* get() const { return texture_; }
    unsigned int glId() const { return glTexture_; }
    bool isGl() const { return gl_; }
    bool isHeadless() const { return headless_; }
    const std::string& source() const { return source_; }
    int width() const { return width_; }
    int height() const { return height_; }
    // RGBA8 pixels (R,G,B,A byte order) are only populated by the Headless
    // backend so PixelCanvas can reproduce UI-pack blits without a renderer.
    bool hasPixels() const { return !pixels_.empty(); }
    const std::vector<std::uint8_t>& pixels() const { return pixels_; }
    explicit operator bool() const {
        return texture_ != nullptr || glTexture_ != 0 || headless_;
    }

private:
    void release();

    SDL_Texture* texture_ = nullptr;
    unsigned int glTexture_ = 0;
    bool gl_ = false;
    bool headless_ = false;
    int width_ = 0;
    int height_ = 0;
    std::string source_;
    std::vector<std::uint8_t> pixels_;
};

class TextureCache {
public:
    TextureCache(Backend backend, SDL_Renderer* renderer)
        : backend_(backend), renderer_(renderer) {}

    const Texture* get(const std::filesystem::path& path, bool grayscale = false,
                       bool transparentBlack = false, bool maskPanelBackground = false,
                       bool transparentGreen = false);
    void clear();

private:
    Backend backend_ = Backend::Sdl;
    SDL_Renderer* renderer_ = nullptr;
    std::map<std::string, Texture> cache_;
};

} // namespace sr::render
