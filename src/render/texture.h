#pragma once

#include <SDL.h>

#include <filesystem>
#include <map>
#include <string>

namespace sr::render {

class Texture {
public:
    Texture() = default;
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;

    static Texture load(SDL_Renderer* renderer, const std::filesystem::path& path,
                        bool grayscale = false, bool transparentBlack = false,
                        bool maskPanelBackground = false, bool transparentGreen = false);

    SDL_Texture* get() const { return texture_; }
    int width() const { return width_; }
    int height() const { return height_; }
    explicit operator bool() const { return texture_ != nullptr; }

private:
    SDL_Texture* texture_ = nullptr;
    int width_ = 0;
    int height_ = 0;
};

class TextureCache {
public:
    explicit TextureCache(SDL_Renderer* renderer) : renderer_(renderer) {}

    const Texture* get(const std::filesystem::path& path, bool grayscale = false,
                       bool transparentBlack = false, bool maskPanelBackground = false,
                       bool transparentGreen = false);
    void clear();

private:
    SDL_Renderer* renderer_ = nullptr;
    std::map<std::string, Texture> cache_;
};

} // namespace sr::render
