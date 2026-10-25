#include "render/texture.h"

#include "render/gl_api.h"

#include <SDL_image.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace sr::render {
namespace {

void ensureImageSupport() {
    static std::once_flag once;
    std::call_once(once, [] {
        const int flags = IMG_INIT_PNG;
        if ((IMG_Init(flags) & flags) != flags) {
            throw std::runtime_error(std::string("IMG_Init failed: ") + IMG_GetError());
        }
    });
}

} // namespace

void Texture::release() {
    if (texture_ != nullptr) {
        SDL_DestroyTexture(texture_);
        texture_ = nullptr;
    }
    if (glTexture_ != 0) {
        if (gl::Api* api = gl::api(); api != nullptr) {
            api->DeleteTextures(1, &glTexture_);
        }
        glTexture_ = 0;
    }
    gl_ = false;
}

Texture::~Texture() {
    release();
}

Texture::Texture(Texture&& other) noexcept
    : texture_(std::exchange(other.texture_, nullptr)),
      glTexture_(std::exchange(other.glTexture_, 0)),
      gl_(std::exchange(other.gl_, false)),
      width_(std::exchange(other.width_, 0)),
      height_(std::exchange(other.height_, 0)) {}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        release();
        texture_ = std::exchange(other.texture_, nullptr);
        glTexture_ = std::exchange(other.glTexture_, 0);
        gl_ = std::exchange(other.gl_, false);
        width_ = std::exchange(other.width_, 0);
        height_ = std::exchange(other.height_, 0);
    }
    return *this;
}

Texture Texture::load(Backend backend, SDL_Renderer* renderer,
                      const std::filesystem::path& path, bool grayscale,
                      bool transparentBlack, bool maskPanelBackground,
                      bool transparentGreen) {
    if (backend == Backend::Sdl && renderer == nullptr) {
        throw std::runtime_error("texture: null renderer");
    }
    ensureImageSupport();

    SDL_Surface* surface = IMG_Load(path.string().c_str());
    if (surface == nullptr) {
        throw std::runtime_error("cannot load image " + path.string() + ": " + IMG_GetError());
    }

    SDL_Surface* source = surface;
    SDL_Surface* convertedSurface = nullptr;
    if (grayscale || transparentBlack || maskPanelBackground || transparentGreen) {
        convertedSurface = SDL_ConvertSurfaceFormat(surface, SDL_PIXELFORMAT_ARGB8888, 0);
        if (convertedSurface == nullptr) {
            SDL_FreeSurface(surface);
            throw std::runtime_error("cannot convert image " + path.string() + ": " +
                                     SDL_GetError());
        }
        if (SDL_LockSurface(convertedSurface) != 0) {
            SDL_FreeSurface(convertedSurface);
            SDL_FreeSurface(surface);
            throw std::runtime_error("cannot lock image " + path.string() + ": " +
                                     SDL_GetError());
        }
        auto* pixels = static_cast<std::uint32_t*>(convertedSurface->pixels);
        const int count = convertedSurface->w * convertedSurface->h;
        const std::uint32_t keyPixel = count > 0 ? pixels[0] : 0;
        const int keyR = static_cast<int>((keyPixel >> 16) & 0xFF);
        const int keyG = static_cast<int>((keyPixel >> 8) & 0xFF);
        const int keyB = static_cast<int>(keyPixel & 0xFF);
        for (int i = 0; i < count; ++i) {
            const std::uint32_t pixel = pixels[i];
            const std::uint8_t r = static_cast<std::uint8_t>((pixel >> 16) & 0xFF);
            const std::uint8_t g = static_cast<std::uint8_t>((pixel >> 8) & 0xFF);
            const std::uint8_t b = static_cast<std::uint8_t>(pixel & 0xFF);
            std::uint8_t outR = r;
            std::uint8_t outG = g;
            std::uint8_t outB = b;
            if (grayscale) {
                const std::uint8_t y = static_cast<std::uint8_t>(
                    (static_cast<int>(r) * 30 + static_cast<int>(g) * 59 +
                     static_cast<int>(b) * 11) / 100);
                outR = y;
                outG = y;
                outB = y;
            }
            std::uint32_t alpha = pixel & 0xFF000000U;
            if (transparentBlack && outR == 0 && outG == 0 && outB == 0) {
                alpha = 0;
            }
            if (maskPanelBackground) {
                const int diff = std::max({std::abs(static_cast<int>(outR) - keyR),
                                           std::abs(static_cast<int>(outG) - keyG),
                                           std::abs(static_cast<int>(outB) - keyB)});
                const std::uint8_t maskAlpha =
                    static_cast<std::uint8_t>(std::clamp(diff * 4, 0, 255));
                alpha = static_cast<std::uint32_t>(maskAlpha) << 24;
            }
            if (transparentGreen && outG > 200 && outR < 60 && outB < 60) {
                alpha = 0;
            }
            pixels[i] = alpha |
                        (static_cast<std::uint32_t>(outR) << 16) |
                        (static_cast<std::uint32_t>(outG) << 8) |
                        static_cast<std::uint32_t>(outB);
        }
        SDL_UnlockSurface(convertedSurface);
        source = convertedSurface;
    }

    Texture result;
    result.width_ = surface->w;
    result.height_ = surface->h;

    if (backend == Backend::Gl) {
        gl::Api* api = gl::api();
        if (api == nullptr) {
            if (convertedSurface != nullptr) {
                SDL_FreeSurface(convertedSurface);
            }
            SDL_FreeSurface(surface);
            throw std::runtime_error("texture: GL API not loaded");
        }
        SDL_Surface* rgba = SDL_ConvertSurfaceFormat(source, SDL_PIXELFORMAT_ABGR8888, 0);
        if (convertedSurface != nullptr) {
            SDL_FreeSurface(convertedSurface);
        }
        SDL_FreeSurface(surface);
        if (rgba == nullptr) {
            throw std::runtime_error("cannot convert image for GL " + path.string() + ": " +
                                     SDL_GetError());
        }

        api->GenTextures(1, &result.glTexture_);
        api->BindTexture(GL_TEXTURE_2D, result.glTexture_);
        api->PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        if (static_cast<int>(rgba->pitch) == rgba->w * 4) {
            api->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rgba->w, rgba->h, 0, GL_RGBA,
                            GL_UNSIGNED_BYTE, rgba->pixels);
        } else {
            std::vector<std::uint8_t> tight(static_cast<std::size_t>(rgba->w) * rgba->h * 4);
            for (int y = 0; y < rgba->h; ++y) {
                std::memcpy(tight.data() + static_cast<std::size_t>(y) * rgba->w * 4,
                            static_cast<const std::uint8_t*>(rgba->pixels) +
                                static_cast<std::size_t>(y) * rgba->pitch,
                            static_cast<std::size_t>(rgba->w) * 4);
            }
            api->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rgba->w, rgba->h, 0, GL_RGBA,
                            GL_UNSIGNED_BYTE, tight.data());
        }
        api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        SDL_FreeSurface(rgba);
        result.gl_ = true;
        return result;
    }

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, source);
    if (convertedSurface != nullptr) {
        SDL_FreeSurface(convertedSurface);
    }
    SDL_FreeSurface(surface);

    if (texture == nullptr) {
        throw std::runtime_error("cannot create texture " + path.string() + ": " + SDL_GetError());
    }

    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    result.texture_ = texture;
    return result;
}

const Texture* TextureCache::get(const std::filesystem::path& path, bool grayscale,
                                 bool transparentBlack, bool maskPanelBackground,
                                 bool transparentGreen) {
    const std::string key = path.string() + (grayscale ? "#gray" : "") +
                           (transparentBlack ? "#key" : "") +
                           (maskPanelBackground ? "#panel" : "") +
                           (transparentGreen ? "#green" : "");
    if (const auto it = cache_.find(key); it != cache_.end()) {
        return &it->second;
    }

    try {
        auto [it, inserted] = cache_.emplace(
            key, Texture::load(backend_, renderer_, path, grayscale, transparentBlack,
                               maskPanelBackground, transparentGreen));
        (void)inserted;
        return &it->second;
    } catch (const std::exception& e) {
        SDL_Log("texture load failed: %s", e.what());
        return nullptr;
    }
}

void TextureCache::clear() {
    cache_.clear();
}

} // namespace sr::render
