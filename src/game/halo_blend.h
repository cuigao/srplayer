#pragma once

#include "core/bmp.h"

#include <cstdint>

namespace sr::game {

// Additive (saturating) blit of a 24/32bpp BmpImage onto a BGRA framebuffer.
// The halo sprites are black-background glows, so black adds 0 and the bright
// core saturates. Alpha of the destination is left untouched.
void blendHaloAdditive(const sr::BmpImage& sprite, int dstX, int dstY,
                       std::uint8_t* dst, int dstPitch, int dstW, int dstH);

} // namespace sr::game
