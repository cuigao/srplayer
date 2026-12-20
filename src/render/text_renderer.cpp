#include "render/text_renderer.h"

#include "render/canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace sr::render {
namespace {

constexpr int kPad = 2;

#ifdef _WIN32
std::wstring toWide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                           static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        wide.data(), needed);
    return wide;
}
#endif

} // namespace

TextRenderer::TextRenderer(Backend backend, SDL_Renderer* renderer)
    : backend_(backend), renderer_(renderer) {}

TextRenderer::~TextRenderer() = default;

void TextRenderer::clear() {
    cache_.clear();
}

TextRenderer::Entry* TextRenderer::get(const std::string& text, int pixelSize) {
    if (text.empty() || pixelSize <= 0) {
        return nullptr;
    }
    pixelSize = std::max(6, std::min(pixelSize, 256));
    const Key key{text, pixelSize};
    if (const auto it = cache_.find(key); it != cache_.end()) {
        return &it->second;
    }
#ifdef _WIN32
    const std::wstring wide = toWide(text);
    if (wide.empty()) {
        return nullptr;
    }
    HDC dc = CreateCompatibleDC(nullptr);
    if (dc == nullptr) {
        return nullptr;
    }
    HFONT font = CreateFontW(-pixelSize, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                             L"Microsoft YaHei");
    if (font == nullptr) {
        DeleteDC(dc);
        return nullptr;
    }
    const HGDIOBJ oldFont = SelectObject(dc, font);
    SIZE extent{};
    GetTextExtentPoint32W(dc, wide.c_str(), static_cast<int>(wide.size()), &extent);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    const int logicalW = std::max(1, static_cast<int>(extent.cx));
    const int logicalH = std::max(1, static_cast<int>(metrics.tmHeight));
    const int texW = logicalW + kPad * 2;
    const int texH = logicalH + kPad * 2;

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = texW;
    info.bmiHeader.biHeight = -texH;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap == nullptr || bits == nullptr) {
        if (bitmap != nullptr) {
            DeleteObject(bitmap);
        }
        SelectObject(dc, oldFont);
        DeleteObject(font);
        DeleteDC(dc);
        return nullptr;
    }
    const HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    std::memset(bits, 0, static_cast<std::size_t>(texW) * texH * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, kPad, kPad, wide.c_str(), static_cast<int>(wide.size()));
    GdiFlush();

    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(texW) * texH * 4, 0);
    const auto* src = static_cast<const std::uint8_t*>(bits);
    for (int i = 0; i < texW * texH; ++i) {
        const std::uint8_t b = src[i * 4 + 0];
        const std::uint8_t g = src[i * 4 + 1];
        const std::uint8_t r = src[i * 4 + 2];
        const std::uint8_t coverage = std::max({r, g, b});
        rgba[i * 4 + 0] = 255;
        rgba[i * 4 + 1] = 255;
        rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = coverage;
    }

    SelectObject(dc, oldBitmap);
    DeleteObject(bitmap);
    SelectObject(dc, oldFont);
    DeleteObject(font);
    DeleteDC(dc);

    Entry entry;
    entry.width = logicalW;
    entry.height = logicalH;
    entry.pad = kPad;
    entry.texture = Texture::loadFromRgba(backend_, renderer_, texW, texH, rgba);
    auto [it, inserted] = cache_.emplace(key, std::move(entry));
    (void)inserted;
    return &it->second;
#else
    (void)renderer_;
    return nullptr;
#endif
}

bool TextRenderer::measure(const std::string& text, int pixelSize, int* width,
                           int* height) {
    Entry* entry = get(text, pixelSize);
    if (entry == nullptr) {
        if (width != nullptr) {
            *width = 0;
        }
        if (height != nullptr) {
            *height = 0;
        }
        return false;
    }
    if (width != nullptr) {
        *width = entry->width;
    }
    if (height != nullptr) {
        *height = entry->height;
    }
    return true;
}

bool TextRenderer::draw(Canvas& canvas, const std::string& text, int pixelSize,
                        SDL_Color color, int x, int y) {
    Entry* entry = get(text, pixelSize);
    if (entry == nullptr) {
        return false;
    }
    const SDL_Rect dst{x - entry->pad, y - entry->pad,
                       entry->width + entry->pad * 2,
                       entry->height + entry->pad * 2};
    canvas.copy(entry->texture, nullptr, dst, color);
    return true;
}

bool TextRenderer::drawOutlined(Canvas& canvas, const std::string& text,
                                int pixelSize, SDL_Color color, SDL_Color outline,
                                int outlineRadius, int x, int y) {
    Entry* entry = get(text, pixelSize);
    if (entry == nullptr) {
        return false;
    }
    const int radius = std::clamp(outlineRadius, 0, 8);
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            if (dx == 0 && dy == 0) {
                continue;
            }
            if (std::abs(dx) != radius && std::abs(dy) != radius) {
                continue;
            }
            const SDL_Rect dst{x + dx - entry->pad, y + dy - entry->pad,
                               entry->width + entry->pad * 2,
                               entry->height + entry->pad * 2};
            canvas.copy(entry->texture, nullptr, dst, outline);
        }
    }
    const SDL_Rect dst{x - entry->pad, y - entry->pad,
                       entry->width + entry->pad * 2,
                       entry->height + entry->pad * 2};
    canvas.copy(entry->texture, nullptr, dst, color);
    return true;
}

bool TextRenderer::drawCentered(Canvas& canvas, const std::string& text,
                                int pixelSize, SDL_Color color, const SDL_Rect& rect,
                                int topOffset) {
    int width = 0;
    int height = 0;
    if (!measure(text, pixelSize, &width, &height)) {
        return false;
    }
    const int x = rect.x + (rect.w - width) / 2;
    const int y = rect.y + topOffset;
    return draw(canvas, text, pixelSize, color, x, y);
}

bool TextRenderer::drawCenteredBoth(Canvas& canvas, const std::string& text,
                                    int pixelSize, SDL_Color color,
                                    const SDL_Rect& rect) {
    int width = 0;
    int height = 0;
    if (!measure(text, pixelSize, &width, &height)) {
        return false;
    }
    const int x = rect.x + (rect.w - width) / 2;
    const int y = rect.y + (rect.h - height) / 2;
    return draw(canvas, text, pixelSize, color, x, y);
}

} // namespace sr::render
