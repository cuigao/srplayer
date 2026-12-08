#include "core/bmp.h"

#include <cstring>

namespace sr {
namespace {

std::uint16_t readU16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0]) |
           static_cast<std::uint16_t>(p[1] << 8);
}

std::uint32_t readU32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::int32_t readI32(const std::uint8_t* p) {
    return static_cast<std::int32_t>(readU32(p));
}

} // namespace

bool decodeBmp(const std::uint8_t* data, std::size_t size, BmpImage& out) {
    out = BmpImage{};
    if (data == nullptr || size < 54 || data[0] != 'B' || data[1] != 'M') {
        return false;
    }

    const std::uint32_t dataOffset = readU32(data + 10);
    const std::uint32_t headerSize = readU32(data + 14);
    if (headerSize < 40 || headerSize > size) {
        return false;
    }

    const std::int32_t width = readI32(data + 18);
    const std::int32_t rawHeight = readI32(data + 22);
    const std::uint16_t planes = readU16(data + 26);
    const std::uint16_t bpp = readU16(data + 28);
    const std::uint32_t compression = readU32(data + 30);
    if (width <= 0 || rawHeight == 0 || planes != 1 || compression != 0 ||
        (bpp != 24 && bpp != 32)) {
        return false;
    }

    const bool topDown = rawHeight < 0;
    const int height = topDown ? -rawHeight : rawHeight;
    const std::size_t bytesPerPixel = bpp / 8u;
    const std::size_t rowStride = (static_cast<std::size_t>(width) * bytesPerPixel + 3u) & ~3u;
    const std::size_t required = static_cast<std::size_t>(dataOffset) +
                                 rowStride * static_cast<std::size_t>(height);
    if (required > size) {
        return false;
    }

    out.width = width;
    out.height = height;
    out.rgba.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u,
                    255);

    for (int y = 0; y < height; ++y) {
        const int srcY = topDown ? y : (height - 1 - y);
        const std::uint8_t* srcRow =
            data + dataOffset + static_cast<std::size_t>(srcY) * rowStride;
        std::uint8_t* dstRow =
            out.rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 4u;
        for (int x = 0; x < width; ++x) {
            const std::uint8_t* s = srcRow + static_cast<std::size_t>(x) * bytesPerPixel;
            std::uint8_t* d = dstRow + static_cast<std::size_t>(x) * 4u;
            d[0] = s[2];
            d[1] = s[1];
            d[2] = s[0];
            d[3] = (bpp == 32) ? s[3] : 255;
        }
    }
    return out.valid();
}

} // namespace sr
