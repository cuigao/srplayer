#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace sr::render {

// Original Wait.BMP / default now_loading artwork: the top-left 240x72
// "Now Loading" card is crossfaded as the loading screen target on a black
// 1280x720 canvas. The retail BMP is 240x352 (extra lower strips are not
// consumed by the menu transition contract).
struct LoadingOverlayFrame {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;

    bool valid() const {
        return width > 0 && height > 0 &&
               rgba.size() == static_cast<std::size_t>(width) *
                                  static_cast<std::size_t>(height) * 4u;
    }
};

constexpr int kLoadingCardWidth = 240;
constexpr int kLoadingCardHeight = 72;
constexpr int kLoadingCardX = 1024; // 1280 - 256
constexpr int kLoadingCardY = 632;

bool loadLoadingOverlay(const std::filesystem::path& cardPath,
                        int canvasWidth, int canvasHeight,
                        LoadingOverlayFrame& out);

// 8-bit blend alpha for the 32-tick (or half-duration) crossfade:
//   out = old * (1 - alpha) + card_frame * alpha
// progress 0 -> 0; progress duration -> 255.
int loadingFadeAlpha(int progress, int durationTicks);

} // namespace sr::render
