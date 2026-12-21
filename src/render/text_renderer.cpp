#include "render/text_renderer.h"

#include "render/canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#ifdef SR_HAVE_STB_TRUETYPE
#ifndef STBTT_STATIC
#define STBTT_STATIC
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4505)
#endif
#include "imstb_truetype.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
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

#ifdef SR_HAVE_STB_TRUETYPE
std::vector<int> decodeUtf8(const std::string& text) {
    std::vector<int> result;
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        int code = 0;
        int length = 1;
        if (c < 0x80) {
            code = c;
        } else if ((c & 0xE0) == 0xC0) {
            code = c & 0x1F;
            length = 2;
        } else if ((c & 0xF0) == 0xE0) {
            code = c & 0x0F;
            length = 3;
        } else if ((c & 0xF8) == 0xF0) {
            code = c & 0x07;
            length = 4;
        } else {
            result.push_back('?');
            ++i;
            continue;
        }
        if (i + static_cast<std::size_t>(length) > text.size()) {
            result.push_back('?');
            break;
        }
        bool valid = true;
        for (int j = 1; j < length; ++j) {
            const unsigned char cj = static_cast<unsigned char>(text[i + j]);
            if ((cj & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            code = (code << 6) | (cj & 0x3F);
        }
        if (!valid) {
            result.push_back('?');
            ++i;
            continue;
        }
        result.push_back(code);
        i += static_cast<std::size_t>(length);
    }
    return result;
}

bool readFontFile(const std::string& path, std::vector<unsigned char>* out) {
    if (path.empty()) {
        return false;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size <= 0) {
        return false;
    }
    in.seekg(0, std::ios::beg);
    out->resize(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(out->data()), size);
    return in.good() || in.gcount() == size;
}

std::vector<std::string> fontCandidates(const std::string& requested) {
    std::vector<std::string> candidates;
    auto add = [&](const std::string& value) {
        if (!value.empty() &&
            std::find(candidates.begin(), candidates.end(), value) == candidates.end()) {
            candidates.push_back(value);
        }
    };
    add(requested);
    if (const char* env = std::getenv("SR_FONT"); env != nullptr) {
        add(env);
    }
#ifdef _WIN32
    add("C:/Windows/Fonts/msyh.ttc");
    add("C:/Windows/Fonts/simhei.ttf");
    add("C:/Windows/Fonts/simsun.ttc");
    add("C:/Windows/Fonts/arial.ttf");
#elif defined(__APPLE__)
    add("/System/Library/Fonts/PingFang.ttc");
    add("/System/Library/Fonts/STHeiti Medium.ttc");
    add("/System/Library/Fonts/Supplemental/Arial Unicode.ttf");
    add("/System/Library/Fonts/Supplemental/Arial.ttf");
#else
    add("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc");
    add("/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc");
    add("/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc");
    add("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
    add("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
#endif
    return candidates;
}
#endif

} // namespace

#ifdef SR_HAVE_STB_TRUETYPE
struct TextRenderer::FontState {
    std::vector<unsigned char> data;
    stbtt_fontinfo info{};
    std::string path;
    bool ready = false;
};
#else
struct TextRenderer::FontState {};
#endif

TextRenderer::TextRenderer(Backend backend, SDL_Renderer* renderer)
    : backend_(backend), renderer_(renderer) {}

TextRenderer::~TextRenderer() = default;

void TextRenderer::clear() {
    cache_.clear();
}

void TextRenderer::setFontPath(const std::string& path) {
    if (fontPath_ == path) {
        return;
    }
    fontPath_ = path;
    font_.reset();
    cache_.clear();
}

TextRenderer::Entry* TextRenderer::store(const Key& key, int width, int height, int pad,
                                         const std::vector<std::uint8_t>& rgba) {
    Entry entry;
    entry.width = width;
    entry.height = height;
    entry.pad = pad;
    const int texW = width + pad * 2;
    const int texH = height + pad * 2;
    entry.texture = Texture::loadFromRgba(backend_, renderer_, texW, texH, rgba);
    auto [it, inserted] = cache_.emplace(key, std::move(entry));
    (void)inserted;
    return &it->second;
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
#ifdef SR_HAVE_STB_TRUETYPE
    if (const char* env = std::getenv("SR_TEXT_RENDERER");
        env != nullptr && std::string(env) == "stb") {
        if (Entry* entry = rasterizeStb(text, pixelSize); entry != nullptr) {
            return entry;
        }
    }
#endif
#ifdef _WIN32
    if (Entry* entry = rasterizeGdi(text, pixelSize); entry != nullptr) {
        return entry;
    }
#endif
#ifdef SR_HAVE_STB_TRUETYPE
    return rasterizeStb(text, pixelSize);
#else
    return nullptr;
#endif
}

TextRenderer::Entry* TextRenderer::rasterizeStb(const std::string& text, int pixelSize) {
#if !defined(SR_HAVE_STB_TRUETYPE)
    (void)text;
    (void)pixelSize;
    return nullptr;
#else
    if (!font_) {
        font_ = std::make_unique<FontState>();
    }
    if (!font_->ready) {
        for (const std::string& candidate : fontCandidates(fontPath_)) {
            std::vector<unsigned char> data;
            if (!readFontFile(candidate, &data)) {
                continue;
            }
            const int offset = stbtt_GetFontOffsetForIndex(data.data(), 0);
            if (offset < 0) {
                continue;
            }
            stbtt_fontinfo info{};
            if (!stbtt_InitFont(&info, data.data(), offset)) {
                continue;
            }
            font_->data = std::move(data);
            font_->info = info;
            font_->path = candidate;
            font_->ready = true;
            break;
        }
    }
    if (!font_ || !font_->ready) {
        return nullptr;
    }

    const stbtt_fontinfo& info = font_->info;
    const float scale = stbtt_ScaleForPixelHeight(&info, static_cast<float>(pixelSize));
    if (scale <= 0.0f) {
        return nullptr;
    }
    int ascent = 0;
    int descent = 0;
    int lineGap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
    (void)lineGap;
    const int ascentPx = std::max(1, static_cast<int>(std::ceil(ascent * scale)));
    const int descentPx = std::max(0, static_cast<int>(std::ceil(-descent * scale)));
    const int logicalH = std::max(1, ascentPx + descentPx);

    const std::vector<int> codepoints = decodeUtf8(text);
    if (codepoints.empty()) {
        return nullptr;
    }

    float totalAdvance = 0.0f;
    for (std::size_t i = 0; i < codepoints.size(); ++i) {
        int advance = 0;
        int bearing = 0;
        stbtt_GetCodepointHMetrics(&info, codepoints[i], &advance, &bearing);
        (void)bearing;
        totalAdvance += static_cast<float>(advance) * scale;
        if (i + 1 < codepoints.size()) {
            totalAdvance += static_cast<float>(
                                stbtt_GetCodepointKernAdvance(&info, codepoints[i],
                                                              codepoints[i + 1])) *
                            scale;
        }
    }
    const int logicalW = std::max(1, static_cast<int>(std::ceil(totalAdvance)));
    const int texW = logicalW + kPad * 2;
    const int texH = logicalH + kPad * 2;
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(texW) * texH * 4, 0);
    for (std::size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i + 0] = 255;
        rgba[i + 1] = 255;
        rgba[i + 2] = 255;
    }

    float penX = 0.0f;
    for (std::size_t i = 0; i < codepoints.size(); ++i) {
        const int codepoint = codepoints[i];
        int x0 = 0;
        int y0 = 0;
        int x1 = 0;
        int y1 = 0;
        stbtt_GetCodepointBitmapBox(&info, codepoint, scale, scale, &x0, &y0, &x1, &y1);
        const int glyphW = std::max(0, x1 - x0);
        const int glyphH = std::max(0, y1 - y0);
        if (glyphW > 0 && glyphH > 0) {
            std::vector<std::uint8_t> bitmap(static_cast<std::size_t>(glyphW) * glyphH, 0);
            stbtt_MakeCodepointBitmap(&info, bitmap.data(), glyphW, glyphH, glyphW,
                                      scale, scale, codepoint);
            const int dstX = kPad + static_cast<int>(std::lround(penX)) + x0;
            const int dstY = kPad + ascentPx + y0;
            for (int gy = 0; gy < glyphH; ++gy) {
                const int ty = dstY + gy;
                if (ty < 0 || ty >= texH) {
                    continue;
                }
                for (int gx = 0; gx < glyphW; ++gx) {
                    const int tx = dstX + gx;
                    if (tx < 0 || tx >= texW) {
                        continue;
                    }
                    const std::uint8_t coverage = bitmap[static_cast<std::size_t>(gy) * glyphW + gx];
                    std::uint8_t& alpha = rgba[(static_cast<std::size_t>(ty) * texW + tx) * 4 + 3];
                    alpha = std::max(alpha, coverage);
                }
            }
        }
        int advance = 0;
        int bearing = 0;
        stbtt_GetCodepointHMetrics(&info, codepoint, &advance, &bearing);
        (void)bearing;
        penX += static_cast<float>(advance) * scale;
        if (i + 1 < codepoints.size()) {
            penX += static_cast<float>(
                        stbtt_GetCodepointKernAdvance(&info, codepoint, codepoints[i + 1])) *
                    scale;
        }
    }
    const Key key{text, pixelSize};
    return store(key, logicalW, logicalH, kPad, rgba);
#endif
}

TextRenderer::Entry* TextRenderer::rasterizeGdi(const std::string& text, int pixelSize) {
#if !defined(_WIN32)
    (void)text;
    (void)pixelSize;
    return nullptr;
#else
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

    const Key key{text, pixelSize};
    return store(key, logicalW, logicalH, kPad, rgba);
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
