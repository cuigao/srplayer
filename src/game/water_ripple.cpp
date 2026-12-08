#include "game/water_ripple.h"

#include <algorithm>

namespace sr::game {
namespace {

std::int32_t clampInt(int value, int lo, int hi) {
    return static_cast<std::int32_t>(std::clamp(value, lo, hi));
}

} // namespace

void applyWaterRipple(const WaterTables& tables, const WaterRippleParams& params,
                      const std::uint8_t* src, int srcPitch,
                      std::uint8_t* dst, int dstPitch) {
    if (tables.dist == nullptr || tables.sin == nullptr || tables.multi == nullptr ||
        src == nullptr || dst == nullptr || params.width <= 0 || params.rows <= 0 ||
        params.centerX <= 0) {
        return;
    }

    const int phase = std::clamp(params.multiPhase, 0, 31);
    const std::uint8_t* multiRow = tables.multi + static_cast<std::size_t>(phase) * 255;
    const int maxX = params.width - 1;
    const int maxY = params.frameHeight - 1;

    for (int y = 0; y < params.rows; ++y) {
        const int ty = params.bottomUp ? (params.rows - 1 - y) : y;
        const std::int16_t* distRow =
            tables.dist + static_cast<std::size_t>(ty) * static_cast<std::size_t>(params.centerX);
        std::uint8_t* dstRow =
            dst + static_cast<std::size_t>(params.dstBaseY + y) *
                      static_cast<std::size_t>(dstPitch);
        for (int x = 0; x < params.width; ++x) {
            int mx = (x < params.centerX) ? (params.centerX - 1 - x) : (x - params.centerX);
            mx = std::clamp(mx, 0, params.centerX - 1);
            const int dist = distRow[mx];
            const int sine = tables.sin[(params.sinPhase + dist * 4) & 0xFF];
            const int off = static_cast<int>(multiRow[sine]) - 127;
            const int sx = static_cast<int>(clampInt(x + off, 0, maxX));
            const int sy = static_cast<int>(
                clampInt(params.srcBaseY + y + off, 0, maxY));
            const std::uint8_t* sp = src + static_cast<std::size_t>(sy) *
                                               static_cast<std::size_t>(srcPitch) +
                                     static_cast<std::size_t>(sx) * 4u;
            std::uint8_t* dp = dstRow + static_cast<std::size_t>(x) * 4u;
            dp[0] = sp[0];
            dp[1] = sp[1];
            dp[2] = sp[2];
            dp[3] = sp[3];
        }
    }
}

} // namespace sr::game
