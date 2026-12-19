#pragma once

#include "format/song_package.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sr::render {

// Pre-composited lyric surfaces matching the original WordP layer:
//   base    = 2x2 box downsample of the 2304x76 GDI text mask (1152x38)
//   outline = saturating sum of four shifted copies of base:
//             source cropped to (1..w-2, 1..h-2), placed at
//             (1,0), (0,1), (2,1), (1,2)
// Both arrays are stored bottom-up in DIB row order, 8-bit grayscale.
struct LyricOverlay {
    int width = 1152;
    int height = 38;
    int x = 0;
    int y = 0;
    std::vector<std::uint8_t> base;
    std::vector<std::uint8_t> outline;
};

// Selects the active lyric line for the visual clock and rasterizes it.
// wordMode: 1 = WordNormal (36px non-antialiased GDI + 0x44 4-neighbor
// outline), 2 = WordHiQuality (72px anti-aliased 2x mask + 2x2 box +
// four-shift outline). Returns false when there is no active text or software
// text rendering is unavailable on this platform.
bool buildLyricOverlay(const format::SongPackage& song, const std::string& language,
                       double timeSeconds, int wordMode, LyricOverlay* out);

// True when buildLyricOverlay can rasterize the retail GDI lyric layer on
// this platform (Windows). Other platforms fall back to the ImGui lyric text.
bool nativeLyricsSupported();

} // namespace sr::render
