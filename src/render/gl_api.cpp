#include "render/gl_api.h"

#include <string>

namespace sr::render::gl {
namespace {

template <typename T>
bool resolveImpl(const char* name, T& target, std::string* error) {
    void* address = SDL_GL_GetProcAddress(name);
    if (address == nullptr) {
        if (error != nullptr) {
            *error = std::string("missing GL entry point: ") + name;
        }
        return false;
    }
    target = reinterpret_cast<T>(address);
    return true;
}

} // namespace

bool load(Api& api, std::string* error) {
#define SR_GL_LOAD(field) \
    if (!resolveImpl("gl" #field, api.field, error)) return false;

    SR_GL_LOAD(GenVertexArrays)
    SR_GL_LOAD(BindVertexArray)
    SR_GL_LOAD(DeleteVertexArrays)
    SR_GL_LOAD(GenBuffers)
    SR_GL_LOAD(BindBuffer)
    SR_GL_LOAD(BufferData)
    SR_GL_LOAD(DeleteBuffers)
    SR_GL_LOAD(CreateShader)
    SR_GL_LOAD(ShaderSource)
    SR_GL_LOAD(CompileShader)
    SR_GL_LOAD(GetShaderiv)
    SR_GL_LOAD(GetShaderInfoLog)
    SR_GL_LOAD(DeleteShader)
    SR_GL_LOAD(CreateProgram)
    SR_GL_LOAD(AttachShader)
    SR_GL_LOAD(LinkProgram)
    SR_GL_LOAD(GetProgramiv)
    SR_GL_LOAD(GetProgramInfoLog)
    SR_GL_LOAD(DeleteProgram)
    SR_GL_LOAD(UseProgram)
    SR_GL_LOAD(GetUniformLocation)
    SR_GL_LOAD(UniformMatrix4fv)
    SR_GL_LOAD(Uniform1i)
    SR_GL_LOAD(Uniform2f)
    SR_GL_LOAD(GenFramebuffers)
    SR_GL_LOAD(DeleteFramebuffers)
    SR_GL_LOAD(BindFramebuffer)
    SR_GL_LOAD(FramebufferTexture2D)
    SR_GL_LOAD(CheckFramebufferStatus)
    SR_GL_LOAD(DrawBuffers)
    SR_GL_LOAD(VertexAttribPointer)
    SR_GL_LOAD(EnableVertexAttribArray)
    SR_GL_LOAD(ActiveTexture)
    SR_GL_LOAD(GenTextures)
    SR_GL_LOAD(BindTexture)
    SR_GL_LOAD(DeleteTextures)
    SR_GL_LOAD(TexImage2D)
    SR_GL_LOAD(TexParameteri)
    SR_GL_LOAD(PixelStorei)
    SR_GL_LOAD(Enable)
    SR_GL_LOAD(Disable)
    SR_GL_LOAD(BlendFunc)
    SR_GL_LOAD(ClearColor)
    SR_GL_LOAD(Clear)
    SR_GL_LOAD(Viewport)
    SR_GL_LOAD(Scissor)
    SR_GL_LOAD(DrawArrays)
    SR_GL_LOAD(ReadPixels)
    SR_GL_LOAD(Finish)

#undef SR_GL_LOAD
    return true;
}

namespace {
Api* gApi = nullptr;
}

Api* api() {
    return gApi;
}

void setApi(Api* value) {
    gApi = value;
}

} // namespace sr::render::gl
