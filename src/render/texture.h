#pragma once

#include <SDL.h>

#include <filesystem>
#include <map>
#include <string>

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

    SDL_Texture* get() const { return texture_; }
    unsigned int glId() const { return glTexture_; }
    bool isGl() const { return gl_; }
    bool isHeadless() const { return headless_; }
    const std::string& source() const { return source_; }
    int width() const { return width_; }
    int height() const { return height_; }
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
