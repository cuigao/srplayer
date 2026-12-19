#include "render/lyrics.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace sr::render {
namespace {

constexpr int kMaskWidth = 2304;
constexpr int kMaskHeight = 76;
constexpr int kPanelWidth = 1152;
constexpr int kPanelHeight = 38;

bool selectActiveLyric(const format::SongPackage& song, const std::string& language,
                       double timeSeconds, std::string* text) {
    if (song.lyrics.empty()) {
        return false;
    }
    std::string lang = language;
    std::transform(lang.begin(), lang.end(), lang.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    auto it = song.lyrics.find(lang);
    if (it == song.lyrics.end()) {
        it = song.lyrics.begin();
    }
    const auto tick = static_cast<std::int64_t>(std::llround(timeSeconds * song.tickRate));
    const format::LyricLine* current = nullptr;
    for (const auto& line : it->second) {
        if (line.tick <= tick) {
            current = &line;
        } else {
            break;
        }
    }
    if (current == nullptr || current->text.empty()) {
        return false;
    }
    *text = current->text;
    return true;
}

void buildSurfacesFromMask(const std::uint8_t* mask,
                           std::vector<std::uint8_t>* base,
                           std::vector<std::uint8_t>* outline) {
    base->assign(kPanelWidth * kPanelHeight, 0);
    outline->assign(kPanelWidth * kPanelHeight, 0);
    // 2x2 box downsample; mask values are 0/255, average with integer shift
    // exactly like the original 0x450CC0 loop: (sum + (sum<0?3:0)) >> 2.
    for (int y = 0; y < kPanelHeight; ++y) {
        const std::uint8_t* row0 = mask + static_cast<std::size_t>(y * 2) * kMaskWidth;
        const std::uint8_t* row1 = row0 + kMaskWidth;
        std::uint8_t* dst = base->data() + static_cast<std::size_t>(y) * kPanelWidth;
        for (int x = 0; x < kPanelWidth; ++x) {
            const int sum = row0[x * 2] + row0[x * 2 + 1] +
                            row1[x * 2] + row1[x * 2 + 1];
            dst[x] = static_cast<std::uint8_t>(sum >> 2);
        }
    }
    // Four saturating-add shifted copies of base, mirroring the original
    // 0x4936C0 calls with destination offsets (1,0), (0,1), (2,1), (1,2) and
    // source cropped to (1,1,w-2,h-2).
    const int offsets[4][2] = {{1, 0}, {0, 1}, {2, 1}, {1, 2}};
    for (const auto& off : offsets) {
        const int dx = off[0];
        const int dy = off[1];
        for (int y = 0; y < kPanelHeight - 2; ++y) {
            const std::uint8_t* src =
                base->data() + static_cast<std::size_t>(y + 1) * kPanelWidth + 1;
            std::uint8_t* dst =
                outline->data() + static_cast<std::size_t>(y + dy) * kPanelWidth + dx;
            for (int x = 0; x < kPanelWidth - 2; ++x) {
                const int value = dst[x] + src[x];
                dst[x] = static_cast<std::uint8_t>(std::min(255, value));
            }
        }
    }
}

void buildNormalSurfacesFromMask(const std::uint8_t* mask,
                                 std::vector<std::uint8_t>* base,
                                 std::vector<std::uint8_t>* outline) {
    const int total = kPanelWidth * kPanelHeight;
    base->assign(static_cast<std::size_t>(total), 0);
    outline->assign(static_cast<std::size_t>(total), 0);
    // WordNormal: binary 36px GDI glyphs + 0x44 four-neighbor outline.
    // Expand the white glyph set by one 4-neighbor pixel; both glyph and
    // outline are opaque. The overlay API encodes opaque pixels as
    // sat_sub(dst, 255) + base (outline=255).
    for (int y = 0; y < kPanelHeight; ++y) {
        for (int x = 0; x < kPanelWidth; ++x) {
            const int index = y * kPanelWidth + x;
            if (mask[index] != 0) {
                (*base)[static_cast<std::size_t>(index)] = 255;
                (*outline)[static_cast<std::size_t>(index)] = 255;
                continue;
            }
            const bool neighbor =
                (x > 0 && mask[index - 1] != 0) ||
                (x + 1 < kPanelWidth && mask[index + 1] != 0) ||
                (y > 0 && mask[index - kPanelWidth] != 0) ||
                (y + 1 < kPanelHeight && mask[index + kPanelWidth] != 0);
            if (neighbor) {
                (*base)[static_cast<std::size_t>(index)] = 68; // 0x44
                (*outline)[static_cast<std::size_t>(index)] = 255;
            }
        }
    }
}

#ifdef _WIN32

struct GdiLyricRenderer {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    HFONT font = nullptr;
    HGDIOBJ oldFont = nullptr;
    void* bits = nullptr;
    HDC normalDc = nullptr;
    HBITMAP normalBitmap = nullptr;
    HGDIOBJ normalOldBitmap = nullptr;
    HFONT normalFont = nullptr;
    HGDIOBJ normalOldFont = nullptr;
    void* normalBits = nullptr;
    bool ready = false;
    std::map<std::string, std::pair<std::vector<std::uint8_t>, std::vector<std::uint8_t>>> cache;

    GdiLyricRenderer() {
        dc = CreateCompatibleDC(nullptr);
        if (dc == nullptr) {
            return;
        }
        struct {
            BITMAPINFOHEADER header;
            RGBQUAD colors[256];
        } info{};
        info.header.biSize = sizeof(BITMAPINFOHEADER);
        info.header.biWidth = kMaskWidth;
        info.header.biHeight = kMaskHeight; // bottom-up DIB like the original
        info.header.biPlanes = 1;
        info.header.biBitCount = 8;
        info.header.biCompression = BI_RGB;
        info.header.biClrUsed = 256;
        for (int i = 0; i < 256; ++i) {
            info.colors[i].rgbRed = static_cast<BYTE>(i);
            info.colors[i].rgbGreen = static_cast<BYTE>(i);
            info.colors[i].rgbBlue = static_cast<BYTE>(i);
            info.colors[i].rgbReserved = 0;
        }
        bitmap = CreateDIBSection(dc, reinterpret_cast<const BITMAPINFO*>(&info),
                                  DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap == nullptr || bits == nullptr) {
            return;
        }
        oldBitmap = SelectObject(dc, bitmap);
        font = CreateFontW(72, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                           134 /* GB2312_CHARSET */, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
        if (font == nullptr) {
            return;
        }
        oldFont = SelectObject(dc, font);
        if (oldFont == nullptr) {
            return;
        }
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));

        // WordNormal surface: 1152x38 32bpp DIB, Microsoft YaHei 36px
        // NONANTIALIASED (logged quality=3), like the original 0x450EC0 path.
        normalDc = CreateCompatibleDC(nullptr);
        if (normalDc == nullptr) {
            return;
        }
        BITMAPINFO normalInfo{};
        normalInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        normalInfo.bmiHeader.biWidth = kPanelWidth;
        normalInfo.bmiHeader.biHeight = kPanelHeight;
        normalInfo.bmiHeader.biPlanes = 1;
        normalInfo.bmiHeader.biBitCount = 32;
        normalInfo.bmiHeader.biCompression = BI_RGB;
        normalBitmap = CreateDIBSection(normalDc, &normalInfo, DIB_RGB_COLORS,
                                        &normalBits, nullptr, 0);
        if (normalBitmap == nullptr || normalBits == nullptr) {
            return;
        }
        normalOldBitmap = SelectObject(normalDc, normalBitmap);
        if (normalOldBitmap == nullptr || normalOldBitmap == HGDI_ERROR) {
            return;
        }
        normalFont = CreateFontW(36, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 134 /* GB2312_CHARSET */, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
        if (normalFont == nullptr) {
            return;
        }
        normalOldFont = SelectObject(normalDc, normalFont);
        if (normalOldFont == nullptr) {
            return;
        }
        SetBkMode(normalDc, TRANSPARENT);
        SetTextColor(normalDc, RGB(255, 255, 255));
        ready = true;
    }

    ~GdiLyricRenderer() {
        if (normalDc != nullptr) {
            if (normalOldFont != nullptr) {
                SelectObject(normalDc, normalOldFont);
            }
            if (normalOldBitmap != nullptr && normalOldBitmap != HGDI_ERROR) {
                SelectObject(normalDc, normalOldBitmap);
            }
            if (normalFont != nullptr) {
                DeleteObject(normalFont);
            }
            if (normalBitmap != nullptr) {
                DeleteObject(normalBitmap);
            }
            DeleteDC(normalDc);
        }
        if (dc != nullptr) {
            if (oldFont != nullptr) {
                SelectObject(dc, oldFont);
            }
            if (oldBitmap != nullptr) {
                SelectObject(dc, oldBitmap);
            }
            if (font != nullptr) {
                DeleteObject(font);
            }
            if (bitmap != nullptr) {
                DeleteObject(bitmap);
            }
            DeleteDC(dc);
        }
    }

    bool render(int wordMode, const std::string& utf8,
                std::vector<std::uint8_t>* base,
                std::vector<std::uint8_t>* outline) {
        if (!ready) {
            return false;
        }
        const bool highQuality = wordMode == 2;
        const std::string cacheKey =
            (highQuality ? "hq:" : "normal:") + utf8;
        const auto cached = cache.find(cacheKey);
        if (cached != cache.end()) {
            *base = cached->second.first;
            *outline = cached->second.second;
            return true;
        }
        const int wideLen = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(),
                                                static_cast<int>(utf8.size()), nullptr, 0);
        if (wideLen <= 0) {
            return false;
        }
        std::wstring wide(static_cast<std::size_t>(wideLen), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()),
                            wide.data(), wideLen);

        if (highQuality) {
            SIZE extent{};
            GetTextExtentPoint32W(dc, wide.c_str(), wideLen, &extent);
            // Measured x formula from the original gdi.textout logs: the
            // 2304-wide mask centers the text extent and adds a 2px bearing
            // offset.
            const int x = (kMaskWidth - extent.cx + 1) / 2 + 2;
            const int y = 2;
            std::memset(bits, 0, static_cast<std::size_t>(kMaskWidth) * kMaskHeight);
            TextOutW(dc, x, y, wide.c_str(), wideLen);
            GdiFlush();
            buildSurfacesFromMask(static_cast<const std::uint8_t*>(bits), base, outline);
        } else {
            SIZE extent{};
            GetTextExtentPoint32W(normalDc, wide.c_str(), wideLen, &extent);
            const int x = (kPanelWidth - extent.cx + 1) / 2 + 1;
            const int y = 1;
            std::memset(normalBits, 0,
                        static_cast<std::size_t>(kPanelWidth) * kPanelHeight * 4);
            TextOutW(normalDc, x, y, wide.c_str(), wideLen);
            GdiFlush();
            const auto* pixels = static_cast<const std::uint8_t*>(normalBits);
            std::vector<std::uint8_t> white(
                static_cast<std::size_t>(kPanelWidth) * kPanelHeight, 0);
            for (int row = 0; row < kPanelHeight; ++row) {
                for (int col = 0; col < kPanelWidth; ++col) {
                    const std::uint8_t* pixel =
                        pixels + (static_cast<std::size_t>(row) * kPanelWidth + col) * 4;
                    if (pixel[0] != 0 || pixel[1] != 0 || pixel[2] != 0) {
                        white[static_cast<std::size_t>(row * kPanelWidth + col)] = 1;
                    }
                }
            }
            buildNormalSurfacesFromMask(white.data(), base, outline);
        }
        cache.emplace(cacheKey, std::make_pair(*base, *outline));
        return true;
    }

    bool available() const { return ready; }
};

GdiLyricRenderer& gdiRenderer() {
    static GdiLyricRenderer renderer;
    return renderer;
}

#endif // _WIN32

} // namespace

bool buildLyricOverlay(const format::SongPackage& song, const std::string& language,
                       double timeSeconds, int wordMode, LyricOverlay* out) {
    if (out == nullptr) {
        return false;
    }
    std::string text;
    if (!selectActiveLyric(song, language, timeSeconds, &text)) {
        return false;
    }
#ifdef _WIN32
    auto& renderer = gdiRenderer();
    LyricOverlay overlay;
    if (!renderer.render(wordMode, text, &overlay.base, &overlay.outline)) {
        return false;
    }
    overlay.x = 64;
    overlay.y = 387;
    *out = std::move(overlay);
    return true;
#else
    (void)text;
    return false;
#endif
}

bool nativeLyricsSupported() {
#ifdef _WIN32
    // GDI/DIB init can fail (headless session, missing GDI objects, ...).
    // When it does, keep the ImGui lyric fallback enabled instead of silently
    // dropping the lyric layer.
    return gdiRenderer().available();
#else
    return false;
#endif
}

} // namespace sr::render
