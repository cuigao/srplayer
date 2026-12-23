#include "score.h"

namespace srvision {
namespace {

struct Segment {
    int x;
    int y;
};

constexpr Segment kSegments[7] = {
    {0, 0},   // A
    {6, 6},   // B
    {6, 17},  // C
    {0, 22},  // D
    {-5, 17}, // E
    {-5, 6},  // F
    {0, 11},  // G
};

int digitFromMask(int mask) {
    switch (mask) {
    case 0x00: return 0;
    case 0x3f: return 0;
    case 0x06: return 1;
    case 0x5b: return 2;
    case 0x4f: return 3;
    case 0x66: return 4;
    case 0x6d: return 5;
    case 0x7d: return 6;
    case 0x27: return 7;
    case 0x7f: return 8;
    case 0x6f: return 9;
    default: return 0;
    }
}

} // namespace

long long parseScoreBgra(const std::uint8_t* bgra, int pitch, int width, int height,
                         int digit0X, int digit0Y, const ScoreProfile& profile) {
    long long score = 0;
    long long multiplier = 1;
    for (int i = 0; i < profile.digits; ++i) {
        const int baseX = digit0X - i * profile.dx;
        int mask = 0;
        for (int seg = 0; seg < 7; ++seg) {
            const int x = baseX + kSegments[seg].x;
            const int y = digit0Y + kSegments[seg].y;
            if (x < 0 || x >= width || y < 0 || y >= height) {
                continue;
            }
            const std::uint8_t* px = bgra + static_cast<std::size_t>(y) * pitch + x * 4;
            const double b = px[0];
            const double g = px[1];
            const double r = px[2];
            const double brightness = r * 0.299 + g * 0.587 + b * 0.114;
            if (brightness > profile.brightness) {
                mask |= (1 << seg);
            }
        }
        score += static_cast<long long>(digitFromMask(mask)) * multiplier;
        multiplier *= 10;
    }
    return score;
}

} // namespace srvision
