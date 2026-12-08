#include "game/halo_blend.h"

#include <algorithm>

namespace sr::game {

void blendHaloAdditive(const sr::BmpImage& sprite, int dstX, int dstY,
                       std::uint8_t* dst, int dstPitch, int dstW, int dstH) {
    if (!sprite.valid() || dst == nullptr || dstW <= 0 || dstH <= 0) {
        return;
    }
    for (int sy = 0; sy < sprite.height; ++sy) {
        const int dy = dstY + sy;
        if (dy < 0 || dy >= dstH) {
            continue;
        }
        const std::uint8_t* srcRow =
            sprite.rgba.data() + static_cast<std::size_t>(sy) *
                                     static_cast<std::size_t>(sprite.width) * 4u;
        std::uint8_t* dstRow = dst + static_cast<std::size_t>(dy) *
                                         static_cast<std::size_t>(dstPitch);
        for (int sx = 0; sx < sprite.width; ++sx) {
            const int dx = dstX + sx;
            if (dx < 0 || dx >= dstW) {
                continue;
            }
            const std::uint8_t* sp = srcRow + static_cast<std::size_t>(sx) * 4u;
            std::uint8_t* dp = dstRow + static_cast<std::size_t>(dx) * 4u;
            dp[0] = static_cast<std::uint8_t>(
                std::min<int>(255, static_cast<int>(dp[0]) + sp[0]));
            dp[1] = static_cast<std::uint8_t>(
                std::min<int>(255, static_cast<int>(dp[1]) + sp[1]));
            dp[2] = static_cast<std::uint8_t>(
                std::min<int>(255, static_cast<int>(dp[2]) + sp[2]));
        }
    }
}

} // namespace sr::game
