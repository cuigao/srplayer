#include "render/texture.h"

#include <SDL_image.h>

#include <mutex>
#include <stdexcept>
#include <utility>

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

Texture::~Texture() {
    if (texture_ != nullptr) {
        SDL_DestroyTexture(texture_);
    }
}

Texture::Texture(Texture&& other) noexcept
    : texture_(std::exchange(other.texture_, nullptr)),
      width_(std::exchange(other.width_, 0)),
      height_(std::exchange(other.height_, 0)) {}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        if (texture_ != nullptr) {
            SDL_DestroyTexture(texture_);
        }
        texture_ = std::exchange(other.texture_, nullptr);
        width_ = std::exchange(other.width_, 0);
        height_ = std::exchange(other.height_, 0);
    }
    return *this;
}

Texture Texture::load(SDL_Renderer* renderer, const std::filesystem::path& path) {
    if (renderer == nullptr) {
        throw std::runtime_error("texture: null renderer");
    }
    ensureImageSupport();

    SDL_Surface* surface = IMG_Load(path.string().c_str());
    if (surface == nullptr) {
        throw std::runtime_error("cannot load image " + path.string() + ": " + IMG_GetError());
    }

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    Texture result;
    result.width_ = surface->w;
    result.height_ = surface->h;
    SDL_FreeSurface(surface);

    if (texture == nullptr) {
        throw std::runtime_error("cannot create texture " + path.string() + ": " + SDL_GetError());
    }

    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    result.texture_ = texture;
    return result;
}

const Texture* TextureCache::get(const std::filesystem::path& path) {
    const std::string key = path.string();
    if (const auto it = cache_.find(key); it != cache_.end()) {
        return &it->second;
    }

    try {
        auto [it, inserted] = cache_.emplace(key, Texture::load(renderer_, path));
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
