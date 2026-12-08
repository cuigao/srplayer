#include "game/water_ripple.h"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

constexpr int kWidth = 1280;
constexpr int kRows = 360;
constexpr int kFrameH = 720;
constexpr int kCenterX = 640;

std::vector<std::uint8_t> makeSource(int pitch) {
    std::vector<std::uint8_t> src(static_cast<std::size_t>(pitch) * kFrameH, 0);
    for (int y = 0; y < kFrameH; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            std::uint8_t* p = src.data() + static_cast<std::size_t>(y) * pitch + x * 4;
            p[0] = static_cast<std::uint8_t>(x & 0xFF);
            p[1] = static_cast<std::uint8_t>(y & 0xFF);
            p[2] = static_cast<std::uint8_t>((x + y) & 0xFF);
            p[3] = 255;
        }
    }
    return src;
}

struct Fixture {
    std::vector<std::int16_t> dist;
    std::vector<std::uint8_t> sin;
    std::vector<std::uint8_t> multi;
    sr::game::WaterTables tables;

    Fixture() {
        dist.assign(static_cast<std::size_t>(kRows) * kCenterX, 0);
        sin.resize(256);
        for (int i = 0; i < 256; ++i) {
            sin[i] = static_cast<std::uint8_t>(i);
        }
        multi.assign(32 * 255, 127);
        tables.dist = dist.data();
        tables.sin = sin.data();
        tables.multi = multi.data();
    }
};

void testIdentity() {
    Fixture f;
    const int pitch = kWidth * 4;
    auto src = makeSource(pitch);
    std::vector<std::uint8_t> dst = src;
    sr::game::WaterRippleParams p;
    sr::game::applyWaterRipple(f.tables, p, src.data(), pitch, dst.data(), pitch);
    expect(src == dst, "identity with flat multi table");
}

void testConstantOffset() {
    Fixture f;
    // off = multi[phase*255 + sine] - 127; make every entry 127+5.
    for (auto& v : f.multi) {
        v = 132;
    }
    const int pitch = kWidth * 4;
    auto src = makeSource(pitch);
    std::vector<std::uint8_t> dst(src.size(), 0);
    sr::game::WaterRippleParams p;
    sr::game::applyWaterRipple(f.tables, p, src.data(), pitch, dst.data(), pitch);

    // Interior: dst[y][x] == src[y+5][x+5].
    for (int y = 0; y < 100; ++y) {
        for (int x = 0; x < 100; ++x) {
            const std::uint8_t* sp = src.data() + static_cast<std::size_t>(y + 5) * pitch +
                                     (x + 5) * 4;
            const std::uint8_t* dp = dst.data() + static_cast<std::size_t>(y) * pitch + x * 4;
            expect(sp[0] == dp[0] && sp[1] == dp[1] && sp[2] == dp[2],
                   "offset +5 interior mismatch");
        }
    }
    // Right/bottom edge clamps to the last pixel.
    const std::uint8_t* sp = src.data() +
                             static_cast<std::size_t>(kRows - 1 + 5) * pitch +
                             (kWidth - 1) * 4;
    const std::uint8_t* dp = dst.data() +
                             static_cast<std::size_t>(kRows - 1) * pitch +
                             (kWidth - 1) * 4;
    expect(sp[0] == dp[0], "edge clamp mismatch");
}

void testBottomUpAndDistance() {
    Fixture f;
    // Dist row 0 = 0 (centre line), every later row = 50 (aliases to sine 200).
    for (int y = 1; y < kRows; ++y) {
        for (int x = 0; x < kCenterX; ++x) {
            f.dist[static_cast<std::size_t>(y) * kCenterX + x] = 50;
        }
    }
    // sine index >= 100 -> offset +1, else 0.
    for (int i = 0; i < 255; ++i) {
        f.multi[i] = (i >= 100) ? 128 : 127;
    }
    const int pitch = kWidth * 4;
    auto src = makeSource(pitch);
    std::vector<std::uint8_t> dst(src.size(), 0);
    sr::game::WaterRippleParams p;
    sr::game::applyWaterRipple(f.tables, p, src.data(), pitch, dst.data(), pitch);

    // y=0 reads dist row 359 (=50) -> off=+1.
    const std::uint8_t* sp0 = src.data() + 1 * pitch + 1 * 4;
    const std::uint8_t* dp0 = dst.data() + 0 * pitch + 0 * 4;
    expect(sp0[0] == dp0[0], "bottom-up far row should use offset +1");
    // y=359 reads dist row 0 (=0) -> off=0.
    const std::uint8_t* sp1 = src.data() + (kRows - 1) * pitch + 0 * 4;
    const std::uint8_t* dp1 = dst.data() + (kRows - 1) * pitch + 0 * 4;
    expect(sp1[0] == dp1[0], "bottom-up centre row should use offset 0");
}

} // namespace

int main() {
    testIdentity();
    testConstantOffset();
    testBottomUpAndDistance();

    if (failures == 0) {
        std::cout << "water_ripple_test: ok\n";
        return 0;
    }
    std::cerr << "water_ripple_test: " << failures << " failure(s)\n";
    return 1;
}
