#include "game/halo_blend.h"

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

sr::BmpImage makeSprite() {
    sr::BmpImage s;
    s.width = 2;
    s.height = 2;
    s.rgba = {10, 20, 30, 255, 40, 50, 60, 255,
              70, 80, 90, 255, 100, 110, 120, 255};
    return s;
}

std::vector<std::uint8_t> makeDst(int w, int h, std::uint8_t value) {
    return std::vector<std::uint8_t>(static_cast<std::size_t>(w) * h * 4u, value);
}

const std::uint8_t* px(const std::vector<std::uint8_t>& d, int w, int x, int y) {
    return d.data() + (static_cast<std::size_t>(y) * w + x) * 4u;
}

void testAdd() {
    const int w = 3;
    const int h = 3;
    auto dst = makeDst(w, h, 200);
    for (std::size_t i = 3; i < dst.size(); i += 4) {
        dst[i] = 0;  // alpha
    }
    const sr::BmpImage sprite = makeSprite();
    sr::game::blendHaloAdditive(sprite, 1, 1, dst.data(), w * 4, w, h);

    const std::uint8_t* p11 = px(dst, w, 1, 1);
    expect(p11[0] == 210 && p11[1] == 220 && p11[2] == 230, "add at (1,1)");
    expect(p11[3] == 0, "alpha untouched");

    const std::uint8_t* p22 = px(dst, w, 2, 2);
    expect(p22[0] == 255 && p22[1] == 255 && p22[2] == 255, "saturating add at (2,2)");

    const std::uint8_t* p00 = px(dst, w, 0, 0);
    expect(p00[0] == 200 && p00[1] == 200 && p00[2] == 200, "outside unchanged");
}

void testClip() {
    const int w = 2;
    const int h = 2;
    auto dst = makeDst(w, h, 0);
    const sr::BmpImage sprite = makeSprite();
    // Sprite at (-1,-1): only its bottom-right pixel lands at (0,0).
    sr::game::blendHaloAdditive(sprite, -1, -1, dst.data(), w * 4, w, h);
    const std::uint8_t* p00 = px(dst, w, 0, 0);
    expect(p00[0] == 100 && p00[1] == 110 && p00[2] == 120, "clip top-left");
    const std::uint8_t* p10 = px(dst, w, 1, 0);
    expect(p10[0] == 0, "clip leaves (1,0) untouched");
}

} // namespace

int main() {
    testAdd();
    testClip();

    if (failures == 0) {
        std::cout << "halo_blend_test: ok\n";
        return 0;
    }
    std::cerr << "halo_blend_test: " << failures << " failure(s)\n";
    return 1;
}
