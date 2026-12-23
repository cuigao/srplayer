#include "render/canvas.h"

#include "render/gl_api.h"
#include "render/texture.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace sr::render {

void SdlCanvas::fillRect(const SDL_Rect& rect, SDL_Color color) {
    if (renderer_ == nullptr) {
        return;
    }
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a);
    SDL_RenderFillRect(renderer_, &rect);
}

void SdlCanvas::copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
                     SDL_Color color) {
    if (renderer_ == nullptr || texture.get() == nullptr) {
        return;
    }
    SDL_SetTextureScaleMode(texture.get(), linearScaling_ ? SDL_ScaleModeLinear
                                                          : SDL_ScaleModeNearest);
    SDL_SetTextureColorMod(texture.get(), color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(texture.get(), color.a);
    SDL_RenderCopy(renderer_, texture.get(), src, &dst);
    SDL_SetTextureColorMod(texture.get(), 255, 255, 255);
    SDL_SetTextureAlphaMod(texture.get(), 255);
}

void SdlCanvas::setClipRect(const SDL_Rect* rect) {
    if (renderer_ != nullptr) {
        SDL_RenderSetClipRect(renderer_, rect);
    }
}

namespace {
inline std::uint8_t applyLyricChannel(std::uint8_t value, int outline, int base) {
    int v = static_cast<int>(value);
    v = std::max(0, v - outline);
    v = std::min(255, v + base);
    return static_cast<std::uint8_t>(v);
}
} // namespace

SdlCanvas::~SdlCanvas() {
    if (lyricTexture_ != nullptr) {
        SDL_DestroyTexture(lyricTexture_);
        lyricTexture_ = nullptr;
    }
}

void SdlCanvas::drawLyricOverlay(const std::uint8_t* base,
                                 const std::uint8_t* outline,
                                 int width, int height, int x, int y, bool flipY) {
    if (renderer_ == nullptr || base == nullptr || outline == nullptr ||
        width <= 0 || height <= 0) {
        return;
    }
    int outputW = 0;
    int outputH = 0;
    if (SDL_GetRendererOutputSize(renderer_, &outputW, &outputH) != 0 ||
        outputW <= 0 || outputH <= 0) {
        return;
    }
    // SDL logical size keeps the 16:9 scene centered (letterboxed). The
    // readback rect is in render target pixels; the overlay texture is at
    // logical 1152x38 so the renderer scales it together with the scene.
    const double scale = std::min(static_cast<double>(outputW) / 1280.0,
                                  static_cast<double>(outputH) / 720.0);
    const double offsetX = (static_cast<double>(outputW) - 1280.0 * scale) * 0.5;
    const double offsetY = (static_cast<double>(outputH) - 720.0 * scale) * 0.5;
    const int px = static_cast<int>(std::floor(offsetX + x * scale));
    const int py = static_cast<int>(std::floor(offsetY + y * scale));
    int pw = static_cast<int>(std::ceil(offsetX + (x + width) * scale)) - px;
    int ph = static_cast<int>(std::ceil(offsetY + (y + height) * scale)) - py;
    pw = std::max(1, pw);
    ph = std::max(1, ph);
    SDL_Rect readRect{px, py, pw, ph};
    const SDL_Rect target{0, 0, outputW, outputH};
    if (readRect.x < 0 || readRect.y < 0 ||
        readRect.x + readRect.w > target.w ||
        readRect.y + readRect.h > target.h) {
        SDL_Rect clipped{
            std::max(0, readRect.x),
            std::max(0, readRect.y),
            std::max(0, std::min(target.w, readRect.x + readRect.w) - std::max(0, readRect.x)),
            std::max(0, std::min(target.h, readRect.y + readRect.h) - std::max(0, readRect.y)),
        };
        if (clipped.w <= 0 || clipped.h <= 0) {
            return;
        }
        readRect = clipped;
    }
    std::vector<std::uint8_t> physical(
        static_cast<std::size_t>(readRect.w) * readRect.h * 4, 0);
    if (SDL_RenderReadPixels(renderer_, &readRect, SDL_PIXELFORMAT_ARGB8888,
                             physical.data(), readRect.w * 4) != 0) {
        return;
    }
    std::vector<std::uint8_t> logical(
        static_cast<std::size_t>(width) * height * 4, 255);
    for (int ly = 0; ly < height; ++ly) {
        const int rawRow = flipY ? (height - 1 - ly) : ly;
        const std::uint8_t* baseRow =
            base + static_cast<std::size_t>(rawRow) * width;
        const std::uint8_t* outlineRow =
            outline + static_cast<std::size_t>(rawRow) * width;
        const int sampleY = std::clamp(
            static_cast<int>((ly + 0.5) * static_cast<double>(readRect.h) / height),
            0, readRect.h - 1);
        for (int lx = 0; lx < width; ++lx) {
            const int sampleX = std::clamp(
                static_cast<int>((lx + 0.5) * static_cast<double>(readRect.w) / width),
                0, readRect.w - 1);
            const std::uint8_t* src =
                physical.data() +
                (static_cast<std::size_t>(sampleY) * readRect.w + sampleX) * 4;
            std::uint8_t* dst =
                logical.data() + (static_cast<std::size_t>(ly) * width + lx) * 4;
            dst[0] = applyLyricChannel(src[0], outlineRow[lx], baseRow[lx]);
            dst[1] = applyLyricChannel(src[1], outlineRow[lx], baseRow[lx]);
            dst[2] = applyLyricChannel(src[2], outlineRow[lx], baseRow[lx]);
            dst[3] = 255;
        }
    }
    if (lyricTexture_ == nullptr || lyricTexW_ != width || lyricTexH_ != height) {
        if (lyricTexture_ != nullptr) {
            SDL_DestroyTexture(lyricTexture_);
        }
        lyricTexture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888,
                                          SDL_TEXTUREACCESS_STREAMING, width, height);
        lyricTexW_ = width;
        lyricTexH_ = height;
        if (lyricTexture_ == nullptr) {
            return;
        }
        SDL_SetTextureBlendMode(lyricTexture_, SDL_BLENDMODE_NONE);
    }
    SDL_SetTextureScaleMode(lyricTexture_, linearScaling_ ? SDL_ScaleModeLinear
                                                          : SDL_ScaleModeNearest);
    SDL_UpdateTexture(lyricTexture_, nullptr, logical.data(), width * 4);
    SDL_Rect dstRect{x, y, width, height};
    SDL_RenderCopy(renderer_, lyricTexture_, nullptr, &dstRect);
}

void HeadlessCanvas::clear() {
    ops_.clear();
    nextSequence_ = 0;
}

void HeadlessCanvas::fillRect(const SDL_Rect& rect, SDL_Color color) {
    DrawOp op;
    op.sequence = nextSequence_++;
    op.kind = DrawOpKind::FillRect;
    op.dst = rect;
    op.color = color;
    op.hasClip = hasClip_;
    op.clip = clip_;
    ops_.push_back(std::move(op));
}

void HeadlessCanvas::copy(const Texture& texture, const SDL_Rect* src,
                          const SDL_Rect& dst, SDL_Color color) {
    DrawOp op;
    op.sequence = nextSequence_++;
    op.kind = DrawOpKind::Copy;
    op.texture = texture.source();
    op.hasSrc = src != nullptr;
    if (src != nullptr) {
        op.src = *src;
    }
    op.dst = dst;
    op.color = color;
    op.hasClip = hasClip_;
    op.clip = clip_;
    ops_.push_back(std::move(op));
}

void HeadlessCanvas::setClipRect(const SDL_Rect* rect) {
    if (rect == nullptr) {
        hasClip_ = false;
    } else {
        hasClip_ = true;
        clip_ = *rect;
    }
}

PixelCanvas::PixelCanvas(int width, int height)
    : width_(std::max(1, width)),
      height_(std::max(1, height)),
      pixels_(static_cast<std::size_t>(width_) * height_ * 4, 0) {}

void PixelCanvas::clear() {
    std::fill(pixels_.begin(), pixels_.end(), static_cast<std::uint8_t>(0));
}

void PixelCanvas::saveRaw(const std::string& path) const {
    FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        return;
    }
    std::fwrite(pixels_.data(), 1, pixels_.size(), file);
    std::fclose(file);
}

void PixelCanvas::setClipRect(const SDL_Rect* rect) {
    if (rect == nullptr) {
        hasClip_ = false;
    } else {
        hasClip_ = true;
        clip_ = *rect;
    }
}

void PixelCanvas::blendPixel(int x, int y, std::uint8_t r, std::uint8_t g,
                             std::uint8_t b, std::uint8_t a) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) {
        return;
    }
    std::uint8_t* dst = pixels_.data() + (static_cast<std::size_t>(y) * width_ + x) * 4;
    if (a == 0) {
        return;
    }
    if (a == 255) {
        dst[0] = b;
        dst[1] = g;
        dst[2] = r;
        dst[3] = 0;
        return;
    }
    // Original software coverage table maps 254 to full 255 coverage
    // (SR03 sheet right border alpha=254 over the cleared framebuffer
    // resolves to src-1, not the src-2 produced by raw a=254 >> 8).
    const int ia = (a == 254) ? 255 : a;
    const int inv = 256 - ia;
    dst[0] = static_cast<std::uint8_t>((b * ia + dst[0] * inv) >> 8);
    dst[1] = static_cast<std::uint8_t>((g * ia + dst[1] * inv) >> 8);
    dst[2] = static_cast<std::uint8_t>((r * ia + dst[2] * inv) >> 8);
    dst[3] = 0;
}

void PixelCanvas::fillRect(const SDL_Rect& rect, SDL_Color color) {
    SDL_Rect area = rect;
    if (hasClip_) {
        const int x0 = std::max(area.x, clip_.x);
        const int y0 = std::max(area.y, clip_.y);
        const int x1 = std::min(area.x + area.w, clip_.x + clip_.w);
        const int y1 = std::min(area.y + area.h, clip_.y + clip_.h);
        area = SDL_Rect{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
    }
    const int x0 = std::max(0, area.x);
    const int y0 = std::max(0, area.y);
    const int x1 = std::min(width_, area.x + area.w);
    const int y1 = std::min(height_, area.y + area.h);
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            blendPixel(x, y, color.r, color.g, color.b, color.a);
        }
    }
}

void PixelCanvas::drawLyricOverlay(const std::uint8_t* base,
                                   const std::uint8_t* outline,
                                   int width, int height, int x, int y, bool flipY) {
    if (base == nullptr || outline == nullptr || width <= 0 || height <= 0) {
        return;
    }
    for (int sy = 0; sy < height; ++sy) {
        const int dy = y + sy;
        if (dy < 0 || dy >= height_) {
            continue;
        }
        const int rawRow = flipY ? (height - 1 - sy) : sy;
        const std::uint8_t* bRow = base + static_cast<std::size_t>(rawRow) * width;
        const std::uint8_t* aRow = outline + static_cast<std::size_t>(rawRow) * width;
        for (int sx = 0; sx < width; ++sx) {
            const int dx = x + sx;
            if (dx < 0 || dx >= width_) {
                continue;
            }
            const int a = aRow[sx];
            const int b = bRow[sx];
            if (a == 0 && b == 0) {
                continue;
            }
            std::uint8_t* dst =
                pixels_.data() + (static_cast<std::size_t>(dy) * width_ + dx) * 4;
            for (int c = 0; c < 3; ++c) {
                int value = dst[c];
                value = std::max(0, value - a);
                value = std::min(255, value + b);
                dst[c] = static_cast<std::uint8_t>(value);
            }
        }
    }
}

void PixelCanvas::copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
                       SDL_Color color) {
    if (!texture.hasPixels() || dst.w <= 0 || dst.h <= 0) {
        return;
    }
    const int tw = texture.width();
    const int th = texture.height();
    SDL_Rect s = src != nullptr ? *src : SDL_Rect{0, 0, tw, th};
    if (s.w <= 0 || s.h <= 0) {
        return;
    }
    SDL_Rect clipped = dst;
    if (hasClip_) {
        const int x0 = std::max(clipped.x, clip_.x);
        const int y0 = std::max(clipped.y, clip_.y);
        const int x1 = std::min(clipped.x + clipped.w, clip_.x + clip_.w);
        const int y1 = std::min(clipped.y + clipped.h, clip_.y + clip_.h);
        clipped = SDL_Rect{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
    }
    const int x0 = std::max(0, clipped.x);
    const int y0 = std::max(0, clipped.y);
    const int x1 = std::min(width_, clipped.x + clipped.w);
    const int y1 = std::min(height_, clipped.y + clipped.h);
    if (x0 >= x1 || y0 >= y1) {
        return;
    }
    const std::uint8_t* pixels = texture.pixels().data();
    const bool oneToOne = (s.w == dst.w && s.h == dst.h);
    for (int dy = y0; dy < y1; ++dy) {
        int sy = 0;
        if (oneToOne) {
            sy = s.y + (dy - dst.y);
        } else if (dst.h >= s.h) {
            sy = s.y + ((dy - dst.y) * s.h) / dst.h;
        } else {
            sy = s.y + (((dy - dst.y + 1) * s.h) - 1) / dst.h;
        }
        if (sy < 0 || sy >= th) {
            continue;
        }
        for (int dx = x0; dx < x1; ++dx) {
            int sx = 0;
            if (oneToOne) {
                sx = s.x + (dx - dst.x);
            } else if (dst.w >= s.w) {
                sx = s.x + ((dx - dst.x) * s.w) / dst.w;
            } else {
                sx = s.x + (((dx - dst.x + 1) * s.w) - 1) / dst.w;
            }
            if (sx < 0 || sx >= tw) {
                continue;
            }
            const std::uint8_t* p =
                pixels + (static_cast<std::size_t>(sy) * tw + sx) * 4;
            const int r = p[0] * color.r / 255;
            const int g = p[1] * color.g / 255;
            const int b = p[2] * color.b / 255;
            const int a = p[3] * color.a / 255;
            if (a == 0) {
                continue;
            }
            blendPixel(dx, dy, static_cast<std::uint8_t>(r),
                       static_cast<std::uint8_t>(g), static_cast<std::uint8_t>(b),
                       static_cast<std::uint8_t>(a));
        }
    }
}

namespace {

constexpr float kLogicalWidth = 1280.0f;
constexpr float kLogicalHeight = 720.0f;

struct Vertex {
    float x;
    float y;
    float u;
    float v;
    float r;
    float g;
    float b;
    float a;
};

const char* kVertexShader = R"(#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aColor;
uniform mat4 uProjection;
out vec2 vUv;
out vec4 vColor;
void main() {
    vUv = aUv;
    vColor = aColor;
    gl_Position = uProjection * vec4(aPos, 0.0, 1.0);
}
)";

const char* kFragmentShader = R"(#version 330 core
in vec2 vUv;
in vec4 vColor;
uniform sampler2D uTexture;
out vec4 fragColor;
void main() {
    fragColor = texture(uTexture, vUv) * vColor;
}
)";

} // namespace

struct GlCanvas::Impl {
    gl::Api* api = nullptr;
    unsigned int program = 0;
    unsigned int vao = 0;
    unsigned int vbo = 0;
    unsigned int whiteTexture = 0;
    int projectionLocation = -1;
    std::vector<Vertex> vertices;
    unsigned int boundTexture = 0;
    SDL_Rect clip{0, 0, 0, 0};
    bool hasClip = false;
    float viewportX = 0.0f;
    float viewportY = 0.0f;
    float viewportWidth = 0.0f;
    float viewportHeight = 0.0f;
    int drawableWidth = 0;
    int drawableHeight = 0;
    unsigned int lyricTexture = 0;
};

GlCanvas::GlCanvas() : impl_(new Impl()) {}

GlCanvas::~GlCanvas() {
    if (impl_ == nullptr) {
        return;
    }
    if (impl_->api != nullptr) {
        gl::Api* api = impl_->api;
        if (impl_->whiteTexture != 0) {
            api->DeleteTextures(1, &impl_->whiteTexture);
        }
        if (impl_->lyricTexture != 0) {
            api->DeleteTextures(1, &impl_->lyricTexture);
        }
        if (impl_->vbo != 0) {
            api->DeleteBuffers(1, &impl_->vbo);
        }
        if (impl_->vao != 0) {
            api->DeleteVertexArrays(1, &impl_->vao);
        }
        if (impl_->program != 0) {
            api->DeleteProgram(impl_->program);
        }
    }
    delete impl_;
}

bool GlCanvas::init(std::string* error) {
    gl::Api* api = gl::api();
    if (api == nullptr) {
        if (error != nullptr) {
            *error = "GL API is not loaded";
        }
        return false;
    }
    impl_->api = api;

    auto compile = [&](GLenum type, const char* source) {
        const GLuint shader = api->CreateShader(type);
        api->ShaderSource(shader, 1, &source, nullptr);
        api->CompileShader(shader);
        GLint status = 0;
        api->GetShaderiv(shader, GL_COMPILE_STATUS, &status);
        if (status == 0) {
            char log[1024] = {};
            api->GetShaderInfoLog(shader, sizeof(log) - 1, nullptr, log);
            if (error != nullptr) {
                *error = std::string("shader compile failed: ") + log;
            }
            api->DeleteShader(shader);
            return 0u;
        }
        return shader;
    };

    const GLuint vertex = compile(GL_VERTEX_SHADER, kVertexShader);
    if (vertex == 0) {
        return false;
    }
    const GLuint fragment = compile(GL_FRAGMENT_SHADER, kFragmentShader);
    if (fragment == 0) {
        api->DeleteShader(vertex);
        return false;
    }
    impl_->program = api->CreateProgram();
    api->AttachShader(impl_->program, vertex);
    api->AttachShader(impl_->program, fragment);
    api->LinkProgram(impl_->program);
    api->DeleteShader(vertex);
    api->DeleteShader(fragment);
    GLint linked = 0;
    api->GetProgramiv(impl_->program, GL_LINK_STATUS, &linked);
    if (linked == 0) {
        char log[1024] = {};
        api->GetProgramInfoLog(impl_->program, sizeof(log) - 1, nullptr, log);
        if (error != nullptr) {
            *error = std::string("program link failed: ") + log;
        }
        return false;
    }
    impl_->projectionLocation = api->GetUniformLocation(impl_->program, "uProjection");
    api->UseProgram(impl_->program);
    api->Uniform1i(api->GetUniformLocation(impl_->program, "uTexture"), 0);

    api->GenVertexArrays(1, &impl_->vao);
    api->BindVertexArray(impl_->vao);
    api->GenBuffers(1, &impl_->vbo);
    // Texture uploads may have rebound the unit since the quad was queued.
    api->ActiveTexture(GL_TEXTURE0);
    api->BindTexture(GL_TEXTURE_2D,
                     impl_->boundTexture != 0 ? impl_->boundTexture : impl_->whiteTexture);
    api->BindBuffer(GL_ARRAY_BUFFER, impl_->vbo);
    api->BufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_STREAM_DRAW);
    const GLsizei stride = sizeof(Vertex);
    api->EnableVertexAttribArray(0);
    api->VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(offsetof(Vertex, x)));
    api->EnableVertexAttribArray(1);
    api->VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(offsetof(Vertex, u)));
    api->EnableVertexAttribArray(2);
    api->VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(offsetof(Vertex, r)));

    // 1x1 white texture for solid fills.
    const unsigned char white[4] = {255, 255, 255, 255};
    api->GenTextures(1, &impl_->whiteTexture);
    api->BindTexture(GL_TEXTURE_2D, impl_->whiteTexture);
    api->PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    api->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    impl_->vertices.reserve(6 * 4096);
    return true;
}

void GlCanvas::beginFrame(int drawableWidth, int drawableHeight, SDL_Color clear) {
    if (impl_->api == nullptr || drawableWidth <= 0 || drawableHeight <= 0) {
        return;
    }
    gl::Api* api = impl_->api;
    impl_->drawableWidth = drawableWidth;
    impl_->drawableHeight = drawableHeight;

    const float scale = std::min(static_cast<float>(drawableWidth) / kLogicalWidth,
                                 static_cast<float>(drawableHeight) / kLogicalHeight);
    impl_->viewportWidth = kLogicalWidth * scale;
    impl_->viewportHeight = kLogicalHeight * scale;
    impl_->viewportX = (static_cast<float>(drawableWidth) - impl_->viewportWidth) * 0.5f;
    impl_->viewportY = (static_cast<float>(drawableHeight) - impl_->viewportHeight) * 0.5f;

    api->Viewport(static_cast<GLint>(impl_->viewportX),
                  static_cast<GLint>(impl_->viewportY),
                  static_cast<GLsizei>(impl_->viewportWidth),
                  static_cast<GLsizei>(impl_->viewportHeight));
    api->Disable(GL_SCISSOR_TEST);
    api->ClearColor(static_cast<float>(clear.r) / 255.0f,
                    static_cast<float>(clear.g) / 255.0f,
                    static_cast<float>(clear.b) / 255.0f, 1.0f);
    api->Clear(GL_COLOR_BUFFER_BIT);
    api->Enable(GL_BLEND);
    api->BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const float projection[16] = {
        2.0f / kLogicalWidth, 0.0f, 0.0f, 0.0f,
        0.0f, -2.0f / kLogicalHeight, 0.0f, 0.0f,
        0.0f, 0.0f, -1.0f, 0.0f,
        -1.0f, 1.0f, 0.0f, 1.0f,
    };
    api->UseProgram(impl_->program);
    api->UniformMatrix4fv(impl_->projectionLocation, 1, GL_FALSE, projection);
    api->BindVertexArray(impl_->vao);
    api->BindBuffer(GL_ARRAY_BUFFER, impl_->vbo);
    api->ActiveTexture(GL_TEXTURE0);

    impl_->vertices.clear();
    impl_->boundTexture = 0;
    impl_->hasClip = false;
}

void GlCanvas::endFrame() {
    flush();
    if (impl_->api != nullptr) {
        impl_->api->Disable(GL_SCISSOR_TEST);
    }
}

void GlCanvas::setClipRect(const SDL_Rect* rect) {
    if (impl_->api == nullptr) {
        return;
    }
    flush();
    if (rect == nullptr) {
        impl_->hasClip = false;
        impl_->api->Disable(GL_SCISSOR_TEST);
    } else {
        impl_->clip = *rect;
        impl_->hasClip = true;
    }
}

void GlCanvas::flush() {
    if (impl_->api == nullptr || impl_->vertices.empty()) {
        return;
    }
    gl::Api* api = impl_->api;
    if (impl_->hasClip) {
        const float scale = impl_->viewportHeight / kLogicalHeight;
        const int x = static_cast<int>(std::lround(impl_->viewportX + impl_->clip.x * scale));
        const int y = static_cast<int>(std::lround(
            static_cast<float>(impl_->drawableHeight) -
            (impl_->viewportY + (impl_->clip.y + impl_->clip.h) * scale)));
        const int w = static_cast<int>(std::lround(impl_->clip.w * scale));
        const int h = static_cast<int>(std::lround(impl_->clip.h * scale));
        api->Enable(GL_SCISSOR_TEST);
        api->Scissor(x, y, std::max(0, w), std::max(0, h));
    }
    // Texture uploads may have rebound the unit since the quad was queued.
    api->ActiveTexture(GL_TEXTURE0);
    api->BindTexture(GL_TEXTURE_2D,
                     impl_->boundTexture != 0 ? impl_->boundTexture : impl_->whiteTexture);
    api->BindBuffer(GL_ARRAY_BUFFER, impl_->vbo);
    api->BufferData(GL_ARRAY_BUFFER,
                    static_cast<gl::GLsizeiptr>(impl_->vertices.size() * sizeof(Vertex)),
                    impl_->vertices.data(), GL_STREAM_DRAW);
    api->DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(impl_->vertices.size()));
    impl_->vertices.clear();
}

void GlCanvas::copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
                    SDL_Color color) {
    if (impl_->api == nullptr) {
        return;
    }
    const unsigned int id = texture.isGl() ? texture.glId() : 0;
    if (id == 0) {
        return;
    }
    if (impl_->boundTexture != id) {
        flush();
        impl_->boundTexture = id;
        impl_->api->BindTexture(GL_TEXTURE_2D, id);
    }

    const float tw = static_cast<float>(std::max(1, texture.width()));
    const float th = static_cast<float>(std::max(1, texture.height()));
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 1.0f;
    float v1 = 1.0f;
    if (src != nullptr) {
        u0 = static_cast<float>(src->x) / tw;
        v0 = static_cast<float>(src->y) / th;
        u1 = static_cast<float>(src->x + src->w) / tw;
        v1 = static_cast<float>(src->y + src->h) / th;
    }

    const float x = static_cast<float>(dst.x);
    const float y = static_cast<float>(dst.y);
    const float w = static_cast<float>(dst.w);
    const float h = static_cast<float>(dst.h);
    const float r = static_cast<float>(color.r) / 255.0f;
    const float g = static_cast<float>(color.g) / 255.0f;
    const float b = static_cast<float>(color.b) / 255.0f;
    const float a = static_cast<float>(color.a) / 255.0f;

    impl_->vertices.push_back(Vertex{x, y, u0, v0, r, g, b, a});
    impl_->vertices.push_back(Vertex{x + w, y, u1, v0, r, g, b, a});
    impl_->vertices.push_back(Vertex{x + w, y + h, u1, v1, r, g, b, a});
    impl_->vertices.push_back(Vertex{x, y, u0, v0, r, g, b, a});
    impl_->vertices.push_back(Vertex{x + w, y + h, u1, v1, r, g, b, a});
    impl_->vertices.push_back(Vertex{x, y + h, u0, v1, r, g, b, a});
}

void GlCanvas::drawLyricOverlay(const std::uint8_t* base,
                                const std::uint8_t* outline,
                                int width, int height, int x, int y, bool flipY) {
    if (impl_ == nullptr || impl_->api == nullptr || base == nullptr ||
        outline == nullptr || width <= 0 || height <= 0) {
        return;
    }
    gl::Api* api = impl_->api;
    flush();
    // Convert the logical 1152x38 band into framebuffer pixels.
    const float scale = std::min(impl_->viewportWidth / kLogicalWidth,
                                 impl_->viewportHeight / kLogicalHeight);
    const float viewLeft = impl_->viewportX;
    const float viewTop = static_cast<float>(impl_->drawableHeight) -
                          (impl_->viewportY + impl_->viewportHeight);
    int px = static_cast<int>(std::floor(viewLeft + x * scale));
    int pyTop = static_cast<int>(std::floor(viewTop + y * scale));
    int pw = static_cast<int>(std::ceil(viewLeft + (x + width) * scale)) - px;
    int ph = static_cast<int>(std::ceil(viewTop + (y + height) * scale)) - pyTop;
    pw = std::max(1, pw);
    ph = std::max(1, ph);
    if (px < 0) { pw += px; px = 0; }
    if (pyTop < 0) { ph += pyTop; pyTop = 0; }
    pw = std::min(pw, impl_->drawableWidth - px);
    ph = std::min(ph, impl_->drawableHeight - pyTop);
    if (pw <= 0 || ph <= 0) {
        return;
    }
    const int glY = impl_->drawableHeight - (pyTop + ph);
    std::vector<std::uint8_t> physical(
        static_cast<std::size_t>(pw) * ph * 4, 0);
    api->ReadPixels(px, glY, pw, ph, GL_RGBA, GL_UNSIGNED_BYTE,
                    physical.data());
    std::vector<std::uint8_t> logical(
        static_cast<std::size_t>(width) * height * 4, 255);
    for (int ly = 0; ly < height; ++ly) {
        const int rawRow = flipY ? (height - 1 - ly) : ly;
        const std::uint8_t* baseRow =
            base + static_cast<std::size_t>(rawRow) * width;
        const std::uint8_t* outlineRow =
            outline + static_cast<std::size_t>(rawRow) * width;
        const int sampleY = std::clamp(
            static_cast<int>((ly + 0.5) * static_cast<double>(ph) / height),
            0, ph - 1);
        const int bufRow = ph - 1 - sampleY;
        for (int lx = 0; lx < width; ++lx) {
            const int sampleX = std::clamp(
                static_cast<int>((lx + 0.5) * static_cast<double>(pw) / width),
                0, pw - 1);
            const std::uint8_t* src =
                physical.data() +
                (static_cast<std::size_t>(bufRow) * pw + sampleX) * 4;
            std::uint8_t* dst =
                logical.data() + (static_cast<std::size_t>(ly) * width + lx) * 4;
            dst[0] = applyLyricChannel(src[0], outlineRow[lx], baseRow[lx]);
            dst[1] = applyLyricChannel(src[1], outlineRow[lx], baseRow[lx]);
            dst[2] = applyLyricChannel(src[2], outlineRow[lx], baseRow[lx]);
            dst[3] = 255;
        }
    }
    if (impl_->lyricTexture == 0) {
        api->GenTextures(1, &impl_->lyricTexture);
        api->BindTexture(GL_TEXTURE_2D, impl_->lyricTexture);
        api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                           scale == 1.0f ? GL_NEAREST : GL_LINEAR);
        api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                           scale == 1.0f ? GL_NEAREST : GL_LINEAR);
    }
    api->ActiveTexture(GL_TEXTURE0);
    api->BindTexture(GL_TEXTURE_2D, impl_->lyricTexture);
    api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                       scale == 1.0f ? GL_NEAREST : GL_LINEAR);
    api->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                       scale == 1.0f ? GL_NEAREST : GL_LINEAR);
    api->PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    api->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                    GL_UNSIGNED_BYTE, logical.data());
    impl_->boundTexture = impl_->lyricTexture;
    const float x0 = static_cast<float>(x);
    const float y0 = static_cast<float>(y);
    const float x1 = x0 + static_cast<float>(width);
    const float y1 = y0 + static_cast<float>(height);
    impl_->vertices.push_back(Vertex{x0, y0, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f});
    impl_->vertices.push_back(Vertex{x1, y0, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f});
    impl_->vertices.push_back(Vertex{x1, y1, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
    impl_->vertices.push_back(Vertex{x0, y0, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f});
    impl_->vertices.push_back(Vertex{x1, y1, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
    impl_->vertices.push_back(Vertex{x0, y1, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
}

void GlCanvas::fillRect(const SDL_Rect& rect, SDL_Color color) {
    if (impl_->api == nullptr) {
        return;
    }
    if (impl_->boundTexture != impl_->whiteTexture) {
        flush();
        impl_->boundTexture = impl_->whiteTexture;
        impl_->api->BindTexture(GL_TEXTURE_2D, impl_->whiteTexture);
    }
    const float x = static_cast<float>(rect.x);
    const float y = static_cast<float>(rect.y);
    const float w = static_cast<float>(rect.w);
    const float h = static_cast<float>(rect.h);
    const float r = static_cast<float>(color.r) / 255.0f;
    const float g = static_cast<float>(color.g) / 255.0f;
    const float b = static_cast<float>(color.b) / 255.0f;
    const float a = static_cast<float>(color.a) / 255.0f;
    impl_->vertices.push_back(Vertex{x, y, 0.0f, 0.0f, r, g, b, a});
    impl_->vertices.push_back(Vertex{x + w, y, 1.0f, 0.0f, r, g, b, a});
    impl_->vertices.push_back(Vertex{x + w, y + h, 1.0f, 1.0f, r, g, b, a});
    impl_->vertices.push_back(Vertex{x, y, 0.0f, 0.0f, r, g, b, a});
    impl_->vertices.push_back(Vertex{x + w, y + h, 1.0f, 1.0f, r, g, b, a});
    impl_->vertices.push_back(Vertex{x, y + h, 0.0f, 1.0f, r, g, b, a});
}

} // namespace sr::render
