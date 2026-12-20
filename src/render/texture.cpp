#include "render/texture.h"

#include "render/gl_api.h"

#include <SDL_image.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace sr::render {
namespace {

std::uint32_t readBe32(const unsigned char* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

bool readImageSize(const std::filesystem::path& path, int* width, int* height) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    unsigned char header[32] = {};
    in.read(reinterpret_cast<char*>(header), sizeof(header));
    const auto bytes = static_cast<std::size_t>(in.gcount());
    static constexpr unsigned char kPng[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (bytes >= 24 && std::memcmp(header, kPng, 8) == 0) {
        *width = static_cast<int>(readBe32(header + 16));
        *height = static_cast<int>(readBe32(header + 20));
        return *width > 0 && *height > 0;
    }
    if (bytes >= 26 && header[0] == 'B' && header[1] == 'M') {
        std::uint32_t w = 0;
        std::uint32_t h = 0;
        in.clear();
        in.seekg(18, std::ios::beg);
        in.read(reinterpret_cast<char*>(&w), 4);
        in.read(reinterpret_cast<char*>(&h), 4);
        if (!in) {
            return false;
        }
        *width = static_cast<int>(static_cast<std::int32_t>(w));
        const auto sh = static_cast<std::int32_t>(h);
        *height = sh < 0 ? -sh : sh;
        return *width > 0 && *height > 0;
    }
    if (bytes >= 10 && header[0] == 'G' && header[1] == 'I' && header[2] == 'F') {
        *width = static_cast<int>(header[6] | (header[7] << 8));
        *height = static_cast<int>(header[8] | (header[9] << 8));
        return *width > 0 && *height > 0;
    }
    return false;
}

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
    headless_ = false;
    source_.clear();
}

Texture::~Texture() {
    release();
}

Texture::Texture(Texture&& other) noexcept
    : texture_(std::exchange(other.texture_, nullptr)),
      glTexture_(std::exchange(other.glTexture_, 0)),
      gl_(std::exchange(other.gl_, false)),
      headless_(std::exchange(other.headless_, false)),
      width_(std::exchange(other.width_, 0)),
      height_(std::exchange(other.height_, 0)),
      source_(std::move(other.source_)),
      pixels_(std::move(other.pixels_)) {}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        release();
        texture_ = std::exchange(other.texture_, nullptr);
        glTexture_ = std::exchange(other.glTexture_, 0);
        gl_ = std::exchange(other.gl_, false);
        headless_ = std::exchange(other.headless_, false);
        width_ = std::exchange(other.width_, 0);
        height_ = std::exchange(other.height_, 0);
        source_ = std::move(other.source_);
        pixels_ = std::move(other.pixels_);
    }
    return *this;
}

Texture Texture::load(Backend backend, SDL_Renderer* renderer,
                      const std::filesystem::path& path, bool grayscale,
                      bool transparentBlack, bool maskPanelBackground,
                      bool transparentGreen) {
    if (backend == Backend::Headless) {
        ensureImageSupport();
        SDL_Surface* loaded = IMG_Load(path.string().c_str());
        if (loaded == nullptr) {
            throw std::runtime_error("cannot load image " + path.string() + ": " +
                                     IMG_GetError());
        }
        SDL_Surface* rgba = SDL_ConvertSurfaceFormat(loaded, SDL_PIXELFORMAT_ABGR8888, 0);
        SDL_FreeSurface(loaded);
        if (rgba == nullptr) {
            throw std::runtime_error("cannot convert image " + path.string() + ": " +
                                     SDL_GetError());
        }
        Texture result;
        result.width_ = rgba->w;
        result.height_ = rgba->h;
        result.headless_ = true;
        result.source_ = path.generic_string();
        result.pixels_.resize(static_cast<std::size_t>(rgba->w) * rgba->h * 4);
        for (int y = 0; y < rgba->h; ++y) {
            std::memcpy(result.pixels_.data() + static_cast<std::size_t>(y) * rgba->w * 4,
                        static_cast<const std::uint8_t*>(rgba->pixels) +
                            static_cast<std::size_t>(y) * rgba->pitch,
                        static_cast<std::size_t>(rgba->w) * 4);
        }
        SDL_FreeSurface(rgba);
        if (grayscale || transparentBlack || maskPanelBackground || transparentGreen) {
            std::uint8_t keyR = 0;
            std::uint8_t keyG = 0;
            std::uint8_t keyB = 0;
            if (!result.pixels_.empty()) {
                keyR = result.pixels_[0];
                keyG = result.pixels_[1];
                keyB = result.pixels_[2];
            }
            for (std::size_t i = 0; i + 3 < result.pixels_.size(); i += 4) {
                std::uint8_t& r = result.pixels_[i + 0];
                std::uint8_t& g = result.pixels_[i + 1];
                std::uint8_t& b = result.pixels_[i + 2];
                std::uint8_t& a = result.pixels_[i + 3];
                std::uint8_t outR = r;
                std::uint8_t outG = g;
                std::uint8_t outB = b;
                if (grayscale) {
                    const std::uint8_t y8 = static_cast<std::uint8_t>(
                        (static_cast<int>(r) * 30 + static_cast<int>(g) * 59 +
                         static_cast<int>(b) * 11) / 100);
                    outR = y8;
                    outG = y8;
                    outB = y8;
                }
                if (transparentBlack && outR == 0 && outG == 0 && outB == 0) {
                    a = 0;
                }
                if (maskPanelBackground) {
                    const int diff = std::max({std::abs(static_cast<int>(outR) - keyR),
                                               std::abs(static_cast<int>(outG) - keyG),
                                               std::abs(static_cast<int>(outB) - keyB)});
                    a = static_cast<std::uint8_t>(std::clamp(diff * 4, 0, 255));
                }
                if (transparentGreen &&
                    ((outR == keyR && outG == keyG && outB == keyB) ||
                     (outG >= 200 && outR < 60 && outB < 60))) {
                    a = 0;
                }
                r = outR;
                g = outG;
                b = outB;
            }
        }
        return result;
    }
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
            if (transparentGreen &&
                ((static_cast<int>(outR) == keyR && static_cast<int>(outG) == keyG &&
                  static_cast<int>(outB) == keyB) ||
                 (outG >= 200 && outR < 60 && outB < 60))) {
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
    result.source_ = path.generic_string();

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

Texture Texture::loadFromMemory(Backend backend, SDL_Renderer* renderer,
                                const std::vector<std::uint8_t>& bytes) {
    if (backend == Backend::Headless) {
        throw std::runtime_error("texture: in-memory load requires a display backend");
    }
    if (backend == Backend::Sdl && renderer == nullptr) {
        throw std::runtime_error("texture: null renderer");
    }
    if (bytes.empty()) {
        throw std::runtime_error("texture: empty image data");
    }
    ensureImageSupport();
    SDL_RWops* rw = SDL_RWFromConstMem(bytes.data(), static_cast<int>(bytes.size()));
    if (rw == nullptr) {
        throw std::runtime_error(std::string("cannot open image memory: ") + SDL_GetError());
    }
    SDL_Surface* surface = IMG_Load_RW(rw, 1);
    if (surface == nullptr) {
        throw std::runtime_error(std::string("cannot decode image data: ") + IMG_GetError());
    }

    Texture result;
    result.width_ = surface->w;
    result.height_ = surface->h;
    result.source_ = "<memory>";

    if (backend == Backend::Gl) {
        gl::Api* api = gl::api();
        if (api == nullptr) {
            SDL_FreeSurface(surface);
            throw std::runtime_error("texture: GL API not loaded");
        }
        SDL_Surface* rgba = SDL_ConvertSurfaceFormat(surface, SDL_PIXELFORMAT_ABGR8888, 0);
        SDL_FreeSurface(surface);
        if (rgba == nullptr) {
            throw std::runtime_error(std::string("cannot convert image data: ") + SDL_GetError());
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

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    if (texture == nullptr) {
        throw std::runtime_error(std::string("cannot create texture from memory: ") +
                                 SDL_GetError());
    }
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    result.texture_ = texture;
    return result;
}

Texture Texture::loadFromRgba(Backend backend, SDL_Renderer* renderer,
                              int width, int height,
                              const std::vector<std::uint8_t>& rgba) {
    if (width <= 0 || height <= 0 ||
        rgba.size() < static_cast<std::size_t>(width) * height * 4) {
        throw std::runtime_error("texture: invalid RGBA dimensions");
    }
    Texture result;
    result.width_ = width;
    result.height_ = height;
    result.source_ = "<rgba>";
    if (backend == Backend::Headless) {
        result.headless_ = true;
        result.pixels_ = rgba;
        return result;
    }
    if (backend == Backend::Gl) {
        gl::Api* api = gl::api();
        if (api == nullptr) {
            throw std::runtime_error("texture: GL API not loaded");
        }
        api->GenTextures(1, &result.glTexture_);
        api->BindTexture(GL_TEXTURE_2D, result.glTexture_);
        api->PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        api->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                        GL_UNSIGNED_BYTE, rgba.data());
        api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        result.gl_ = true;
        return result;
    }
    if (renderer == nullptr) {
        throw std::runtime_error("texture: null renderer");
    }
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(
        const_cast<std::uint8_t*>(rgba.data()), width, height, 32, width * 4,
        SDL_PIXELFORMAT_ABGR8888);
    if (surface == nullptr) {
        throw std::runtime_error(std::string("cannot wrap RGBA image: ") + SDL_GetError());
    }
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    if (texture == nullptr) {
        throw std::runtime_error(std::string("cannot create RGBA texture: ") + SDL_GetError());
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
