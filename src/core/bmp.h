#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>

namespace sr {

// Minimal BMP decoder for the engine's 24/32bpp BI_RGB sprites.
// Output is top-down RGBA8 (alpha forced to 255 for 24bpp; 32bpp keeps A).
struct BmpImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;

    bool valid() const {
        return width > 0 && height > 0 &&
               rgba.size() == static_cast<std::size_t>(width) *
                                  static_cast<std::size_t>(height) * 4u;
    }
};

bool decodeBmp(const std::uint8_t* data, std::size_t size, BmpImage& out);

} // namespace sr
