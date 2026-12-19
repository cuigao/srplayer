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

#ifdef _WIN32

struct GdiLyricRenderer {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    HFONT font = nullptr;
    HGDIOBJ oldFont = nullptr;
    void* bits = nullptr;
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
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        ready = true;
    }

    ~GdiLyricRenderer() {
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

    bool render(const std::string& utf8,
                std::vector<std::uint8_t>* base,
                std::vector<std::uint8_t>* outline) {
        if (!ready) {
            return false;
        }
        const auto cached = cache.find(utf8);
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

        SIZE extent{};
        GetTextExtentPoint32W(dc, wide.c_str(), wideLen, &extent);
        // Measured x formula from the original gdi.textout logs: the 2304-wide
        // mask centers the text extent and adds a 2px bearing offset.
        const int x = (kMaskWidth - extent.cx + 1) / 2 + 2;
        const int y = 2;
        std::memset(bits, 0, static_cast<std::size_t>(kMaskWidth) * kMaskHeight);
        TextOutW(dc, x, y, wide.c_str(), wideLen);
        GdiFlush();
        buildSurfacesFromMask(static_cast<const std::uint8_t*>(bits), base, outline);
        cache.emplace(utf8, std::make_pair(*base, *outline));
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
                       double timeSeconds, LyricOverlay* out) {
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
    if (!renderer.render(text, &overlay.base, &overlay.outline)) {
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
