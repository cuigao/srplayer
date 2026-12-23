#include "render/mask_transition.h"

#include <SDL_image.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sr::render {

bool loadFadeMask(const std::filesystem::path& path, int expectedWidth,
                  int expectedHeight, FadeMask& out) {
    out = FadeMask{};
    if (expectedWidth <= 0 || expectedHeight <= 0) {
        return false;
    }
    IMG_Init(IMG_INIT_PNG);
    SDL_Surface* loaded = IMG_Load(path.string().c_str());
    if (loaded == nullptr) {
        return false;
    }
    SDL_Surface* rgba = SDL_ConvertSurfaceFormat(loaded, SDL_PIXELFORMAT_ABGR8888, 0);
    SDL_FreeSurface(loaded);
    if (rgba == nullptr) {
        return false;
    }
    if (rgba->w != expectedWidth || rgba->h != expectedHeight) {
        SDL_FreeSurface(rgba);
        return false;
    }
    FadeMask mask;
    mask.width = rgba->w;
    mask.height = rgba->h;
    mask.values.resize(static_cast<std::size_t>(mask.width) *
                       static_cast<std::size_t>(mask.height));
    for (int y = 0; y < mask.height; ++y) {
        const auto* row = reinterpret_cast<const std::uint8_t*>(rgba->pixels) +
                          static_cast<std::size_t>(y) * static_cast<std::size_t>(rgba->pitch);
        for (int x = 0; x < mask.width; ++x) {
            const std::uint8_t* p = row + static_cast<std::size_t>(x) * 4u;
            // Memory order for ABGR8888 on little-endian is R,G,B,A.
            mask.values[static_cast<std::size_t>(y) *
                            static_cast<std::size_t>(mask.width) +
                        static_cast<std::size_t>(x)] =
                static_cast<std::uint8_t>(
                    (static_cast<int>(p[0]) * 30 + static_cast<int>(p[1]) * 59 +
                     static_cast<int>(p[2]) * 11 + 50) /
                    100);
        }
    }
    SDL_FreeSurface(rgba);
    out = std::move(mask);
    return out.valid();
}

bool MaskTransition::begin(const FadeMask& mask,
                           const std::vector<std::uint8_t>* fromRgba,
                           bool blackFrom) {
    reset();
    if (!mask.valid()) {
        return false;
    }
    width_ = mask.width;
    height_ = mask.height;
    mask_ = mask.values;
    const std::size_t pixels = static_cast<std::size_t>(width_) *
                               static_cast<std::size_t>(height_);
    const std::size_t bytes = pixels * 4u;
    if (blackFrom || fromRgba == nullptr || fromRgba->size() < bytes) {
        from_.assign(bytes, 0);
        // RGB is black; alpha is overwritten by buildOverlay().
        for (std::size_t i = 3; i < bytes; i += 4) {
            from_[i] = 255;
        }
    } else {
        from_.assign(fromRgba->begin(),
                     fromRgba->begin() + static_cast<std::ptrdiff_t>(bytes));
    }
    overlay_.clear();
    progress_ = 0;
    active_ = true;
    return true;
}

void MaskTransition::reset() {
    active_ = false;
    width_ = 0;
    height_ = 0;
    progress_ = 0;
    mask_.clear();
    from_.clear();
    overlay_.clear();
}

void MaskTransition::setProgress(int ticks) {
    progress_ = std::clamp(ticks, 0, kMaxProgress);
    if (progress_ >= kMaxProgress) {
        active_ = false;
    }
}

bool MaskTransition::buildOverlay() {
    if (!active_ || width_ <= 0 || height_ <= 0) {
        return false;
    }
    const std::size_t pixels = static_cast<std::size_t>(width_) *
                               static_cast<std::size_t>(height_);
    if (mask_.size() != pixels || from_.size() != pixels * 4u) {
        return false;
    }
    overlay_.resize(pixels * 4u);
    const int threshold = progress_ * 8;
    for (std::size_t i = 0; i < pixels; ++i) {
        const bool revealed =
            static_cast<int>(mask_[i]) > 255 - threshold;
        std::uint8_t* dst = overlay_.data() + i * 4u;
        const std::uint8_t* src = from_.data() + i * 4u;
        dst[0] = src[0];
        dst[1] = src[1];
        dst[2] = src[2];
        dst[3] = revealed ? 0 : 255;
    }
    return true;
}

} // namespace sr::render
