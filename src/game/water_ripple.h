#pragma once

#include <cstdint>

namespace sr::game {

// Lookup tables loaded from the original Game.pak (never committed):
//   WaterDistTbl.bin  640x360 int16, distance to the screen centre (640,360)
//   WaterSinTbl.bin   256 uint8, 127 + 127*sin(2*pi*i/256)
//   WaterMultiTbl.bin  32x255 uint8, phase x sin, centre 127
struct WaterTables {
    const std::int16_t* dist = nullptr;
    const std::uint8_t* sin = nullptr;
    const std::uint8_t* multi = nullptr;
};

struct WaterRippleParams {
    int sinPhase = 0;              // +0x28 in the original
    int multiPhase = 0;            // +0x2c, clamped to 0..31
    int centerX = 640;             // mirror axis / dist centre column
    int rows = 360;                // region height
    int width = 1280;              // region width
    int frameHeight = 720;         // clamp for the source row
    bool bottomUp = true;          // dist row 0 is the centre line
    int srcBaseY = 0;              // absolute row of region top in src
    int dstBaseY = 0;              // absolute row of region top in dst
};

// Radial water distortion, matching SR.exe 0x4125A0:
//   mx   = (x < centerX) ? centerX - 1 - x : x - centerX
//   dist = distTbl[ty][mx]
//   s    = sin[(sinPhase + dist*4) & 0xFF]
//   off  = multi[multiPhase*255 + s] - 127
//   dst[y][x] = src[clamp(srcBaseY+y+off)][clamp(x+off)]
// src/dst are 32bpp BGRA rows.
void applyWaterRipple(const WaterTables& tables, const WaterRippleParams& params,
                      const std::uint8_t* src, int srcPitch,
                      std::uint8_t* dst, int dstPitch);

} // namespace sr::game
