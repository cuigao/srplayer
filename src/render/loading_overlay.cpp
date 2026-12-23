#include "render/loading_overlay.h"

#include <SDL_image.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sr::render {

bool loadLoadingOverlay(const std::filesystem::path& cardPath,
                        int canvasWidth, int canvasHeight,
                        LoadingOverlayFrame& out) {
    out = LoadingOverlayFrame{};
    if (cardPath.empty() || canvasWidth <= 0 || canvasHeight <= 0) {
        return false;
    }
    IMG_Init(IMG_INIT_PNG);
    SDL_Surface* loaded = IMG_Load(cardPath.string().c_str());
    if (loaded == nullptr) {
        return false;
    }
    SDL_Surface* rgba = SDL_ConvertSurfaceFormat(loaded, SDL_PIXELFORMAT_ABGR8888, 0);
    SDL_FreeSurface(loaded);
    if (rgba == nullptr) {
        return false;
    }
    if (rgba->w < kLoadingCardWidth || rgba->h < kLoadingCardHeight) {
        SDL_FreeSurface(rgba);
        return false;
    }
    LoadingOverlayFrame frame;
    frame.width = canvasWidth;
    frame.height = canvasHeight;
    frame.rgba.assign(static_cast<std::size_t>(canvasWidth) *
                          static_cast<std::size_t>(canvasHeight) * 4u,
                      0);
    // Opaque black loading screen target.
    for (std::size_t i = 3; i < frame.rgba.size(); i += 4u) {
        frame.rgba[i] = 255;
    }
    const int originX = std::max(0, canvasWidth - 256);
    const int originY = std::min(kLoadingCardY, canvasHeight - kLoadingCardHeight);
    for (int y = 0; y < kLoadingCardHeight; ++y) {
        const auto* srcRow = reinterpret_cast<const std::uint8_t*>(rgba->pixels) +
                             static_cast<std::size_t>(y) *
                                 static_cast<std::size_t>(rgba->pitch);
        auto* dstRow = frame.rgba.data() +
                       (static_cast<std::size_t>(originY + y) *
                            static_cast<std::size_t>(canvasWidth) +
                        static_cast<std::size_t>(originX)) * 4u;
        for (int x = 0; x < kLoadingCardWidth; ++x) {
            const std::uint8_t* p = srcRow + static_cast<std::size_t>(x) * 4u;
            std::uint8_t* d = dstRow + static_cast<std::size_t>(x) * 4u;
            d[0] = p[0];
            d[1] = p[1];
            d[2] = p[2];
            d[3] = 255;
        }
    }
    SDL_FreeSurface(rgba);
    out = std::move(frame);
    return out.valid();
}

int loadingFadeAlpha(int progress, int durationTicks) {
    if (durationTicks <= 0) {
        return 255;
    }
    const int clamped = std::clamp(progress, 0, durationTicks);
    return (clamped * 255 + durationTicks / 2) / durationTicks;
}

} // namespace sr::render
