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
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a);
    SDL_RenderFillRect(renderer_, &rect);
}

void SdlCanvas::copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
                     SDL_Color color) {
    if (renderer_ == nullptr || texture.get() == nullptr) {
        return;
    }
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

void GlCanvas::beginFrame(int drawableWidth, int drawableHeight) {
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
    api->ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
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
