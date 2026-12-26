#include "app/app_session.h"

#include "render/canvas.h"
#include "render/gl_api.h"
#include "render/loading_overlay.h"
#include "render/text_renderer.h"
#include "render/texture.h"
#include "ui/ui_pack.h"

#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#include <SDL_image.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sr::app {
namespace {

std::string gTracePath;

void appendTrace(const std::string& line) {
    if (gTracePath.empty()) {
        return;
    }
    std::ofstream out(gTracePath, std::ios::binary | std::ios::app);
    if (out) {
        out << line << "\n";
    }
}

std::filesystem::path findDefaultLyricFont() {
#ifdef _WIN32
    const std::filesystem::path candidates[] = {
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/simhei.ttf",
        "C:/Windows/Fonts/simsun.ttc",
    };
#else
    const std::filesystem::path candidates[] = {
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc",
    };
#endif
    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

std::filesystem::path findUiFont() {
#ifdef _WIN32
    const std::filesystem::path candidates[] = {
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/simhei.ttf",
    };
#else
    const std::filesystem::path candidates[] = {
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    };
#endif
    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

std::string traceHandle(const void* pointer) {
    char buffer[32] = {};
    std::snprintf(buffer, sizeof(buffer), "%p", pointer);
    return buffer;
}

} // namespace

void setAppTracePath(const std::string& path) {
    gTracePath = path;
    if (!path.empty()) {
        const std::filesystem::path target(path);
        if (target.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(target.parent_path(), ec);
        }
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
    }
}

AppSession::AppSession(Backend backend, const char* title, int windowWidth,
                       int windowHeight)
    : backend_(backend),
      requestedWindowWidth_(windowWidth),
      requestedWindowHeight_(windowHeight) {
    try {
        init(title);
    } catch (...) {
        cleanup();
        throw;
    }
}

AppSession::~AppSession() {
    cleanup();
}

void AppSession::init(const char* title) {
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
    }

    Uint32 windowFlags = SDL_WINDOW_RESIZABLE;
    if (backend_ == Backend::Gl) {
        windowFlags |= SDL_WINDOW_OPENGL;
    }
    const int createdWidth = requestedWindowWidth_ > 0 ? requestedWindowWidth_
                                                       : sr::ui::kCanvasWidth;
    const int createdHeight = requestedWindowHeight_ > 0 ? requestedWindowHeight_
                                                         : sr::ui::kCanvasHeight;
    window_ = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               createdWidth, createdHeight, windowFlags);
    if (window_ == nullptr) {
        throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    }
    appendTrace("window.create backend=" +
                std::string(backend_ == Backend::Gl ? "gl" : "sdl") +
                " handle=" + traceHandle(window_));

    if (backend_ == Backend::Gl) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        glContext_ = SDL_GL_CreateContext(window_);
        if (glContext_ == nullptr) {
            throw std::runtime_error(std::string("SDL_GL_CreateContext failed: ") +
                                     SDL_GetError());
        }
        glApi_ = std::make_unique<sr::render::gl::Api>();
        std::string glError;
        if (!sr::render::gl::load(*glApi_, &glError)) {
            throw std::runtime_error("OpenGL loader: " + glError);
        }
        sr::render::gl::setApi(glApi_.get());
        SDL_GL_SetSwapInterval(1);
        glCanvas_ = std::make_unique<sr::render::GlCanvas>();
        if (!glCanvas_->init(&glError)) {
            throw std::runtime_error("OpenGL canvas: " + glError);
        }
        canvas_ = glCanvas_.get();
    } else {
        renderer_ = SDL_CreateRenderer(
            window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (renderer_ == nullptr) {
            renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
        }
        if (renderer_ == nullptr) {
            throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") +
                                     SDL_GetError());
        }
        SDL_RenderSetLogicalSize(renderer_, sr::ui::kCanvasWidth, sr::ui::kCanvasHeight);
        sdlCanvas_ = std::make_unique<sr::render::SdlCanvas>(renderer_);
        canvas_ = sdlCanvas_.get();
    }

    textRenderer_ = std::make_unique<sr::render::TextRenderer>(
        backend_ == Backend::Gl ? sr::render::Backend::Gl : sr::render::Backend::Sdl,
        renderer_);
}

void AppSession::setImGuiAllowed(bool allowed) {
    imguiAllowed_ = allowed;
    if (!allowed && imgui_) {
        shutdownImGui();
    }
}

bool AppSession::ensureImGui() {
    if (imgui_) {
        return true;
    }
    if (!imguiAllowed_ || window_ == nullptr || canvas_ == nullptr) {
        return false;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGuiIO& io = ImGui::GetIO();
    // Menu/Reader manage the OS cursor explicitly (menu draws its own Cursor.png
    // sprite). Prevent ImGui's SDL2 backend from re-enabling it every frame.
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    const std::filesystem::path uiFontPath = findUiFont();
    if (!uiFontPath.empty()) {
        uiFont_ = io.Fonts->AddFontFromFileTTF(uiFontPath.string().c_str(), 24.0f, nullptr,
                                               io.Fonts->GetGlyphRangesChineseFull());
    }
    if (uiFont_ == nullptr) {
        uiFont_ = io.Fonts->AddFontDefault();
    }
    io.FontDefault = uiFont_;

    defaultLyricFontPath_ = findDefaultLyricFont();
    if (!defaultLyricFontPath_.empty()) {
        ImFontConfig config;
        config.OversampleH = 1;
        config.OversampleV = 1;
        config.PixelSnapH = true;
        lyricFont_ = io.Fonts->AddFontFromFileTTF(defaultLyricFontPath_.string().c_str(), 26.0f,
                                                  &config,
                                                  io.Fonts->GetGlyphRangesChineseFull());
    }
    if (lyricFont_ == nullptr) {
        lyricFont_ = io.Fonts->AddFontDefault();
    }

    if (backend_ == Backend::Gl) {
        if (!ImGui_ImplSDL2_InitForOpenGL(window_, glContext_)) {
            throw std::runtime_error("ImGui SDL2 backend init failed");
        }
        if (!ImGui_ImplOpenGL3_Init("#version 330 core")) {
            throw std::runtime_error("ImGui OpenGL3 backend init failed");
        }
    } else {
        if (!ImGui_ImplSDL2_InitForSDLRenderer(window_, renderer_)) {
            throw std::runtime_error("ImGui SDL2 backend init failed");
        }
        if (!ImGui_ImplSDLRenderer2_Init(renderer_)) {
            throw std::runtime_error("ImGui SDL Renderer backend init failed");
        }
    }
    imgui_ = true;
    appendTrace(std::string("imgui.init backend=") +
                (backend_ == Backend::Gl ? "gl" : "sdl"));
    return true;
}

void AppSession::shutdownImGui() {
    if (!imgui_) {
        return;
    }
    if (backend_ == Backend::Gl) {
        ImGui_ImplOpenGL3_Shutdown();
    } else {
        ImGui_ImplSDLRenderer2_Shutdown();
    }
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    imgui_ = false;
    uiFont_ = nullptr;
    lyricFont_ = nullptr;
    extraFonts_.clear();
}

sr::render::TextRenderer& AppSession::text() {
    if (textRenderer_ == nullptr) {
        throw std::runtime_error("AppSession: no text renderer");
    }
    return *textRenderer_;
}

void AppSession::cleanup() {
    shutdownImGui();
    maskOverlayTexture_.reset();
    loadingOverlayTexture_.reset();
    maskTransition_.reset();
    glCanvas_.reset();
    sdlCanvas_.reset();
    textRenderer_.reset();
    canvas_ = nullptr;
    if (glApi_) {
        sr::render::gl::setApi(nullptr);
        glApi_.reset();
    }
    if (renderer_ != nullptr) {
        SDL_DestroyRenderer(renderer_);
        renderer_ = nullptr;
    }
    if (glContext_ != nullptr) {
        SDL_GL_DeleteContext(glContext_);
        glContext_ = nullptr;
    }
    if (window_ != nullptr) {
        appendTrace("window.destroy handle=" + traceHandle(window_));
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    if (SDL_WasInit(SDL_INIT_VIDEO) != 0) {
        SDL_Quit();
    }
}

sr::render::Canvas& AppSession::canvas() {
    if (canvas_ == nullptr) {
        throw std::runtime_error("AppSession: no canvas");
    }
    return *canvas_;
}

const sr::render::Canvas& AppSession::canvas() const {
    if (canvas_ == nullptr) {
        throw std::runtime_error("AppSession: no canvas");
    }
    return *canvas_;
}

void AppSession::setTitle(const std::string& title) {
    if (window_ != nullptr) {
        SDL_SetWindowTitle(window_, title.c_str());
    }
}

void AppSession::setCursorVisible(bool visible) {
    if (cursorVisible_ == visible) {
        return;
    }
    SDL_ShowCursor(visible ? SDL_ENABLE : SDL_DISABLE);
    cursorVisible_ = visible;
    appendTrace(std::string("cursor.visible=") + (visible ? "1" : "0"));
}

void AppSession::setSwapInterval(int interval) {
    if (backend_ == Backend::Gl) {
        if (glContext_ != nullptr) {
            SDL_GL_SetSwapInterval(interval);
        }
    } else if (renderer_ != nullptr) {
        SDL_RenderSetVSync(renderer_, interval > 0 ? 1 : 0);
    }
}

bool AppSession::isWindowed() const {
    if (window_ == nullptr) {
        return true;
    }
    return (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) == 0;
}

void AppSession::setWindowMode(bool windowed) {
    if (window_ == nullptr || isWindowed() == windowed) {
        return;
    }
    if (windowed) {
        SDL_SetWindowFullscreen(window_, 0);
        SDL_SetWindowSize(window_, sr::ui::kCanvasWidth, sr::ui::kCanvasHeight);
        SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    } else {
        SDL_SetWindowFullscreen(window_, SDL_WINDOW_FULLSCREEN_DESKTOP);
    }
    appendTrace(std::string("window.mode ") + (windowed ? "windowed" : "fullscreen"));
}

void AppSession::setScaleFilter(sr::render::ScaleFilter filter) {
    const char* name = "bilinear";
    if (filter == sr::render::ScaleFilter::Fsr1) {
        name = "fsr1";
    } else if (filter == sr::render::ScaleFilter::Bicubic) {
        name = "bicubic";
    } else if (filter == sr::render::ScaleFilter::Sharp) {
        name = "sharp";
    }
    if (glCanvas_) {
        glCanvas_->setScaleFilter(filter);
    }
    appendTrace(std::string("window.scale.filter ") + name);
}

bool AppSession::beginLoadingOverlay(const std::filesystem::path& cardPath) {
    loadingOverlayTexture_.reset();
    if (cardPath.empty() || window_ == nullptr ||
        (backend_ == Backend::Sdl && renderer_ == nullptr)) {
        return false;
    }
    sr::render::LoadingOverlayFrame frame;
    if (!sr::render::loadLoadingOverlay(cardPath, sr::ui::kCanvasWidth,
                                        sr::ui::kCanvasHeight, frame)) {
        return false;
    }
    try {
        loadingOverlayTexture_ = std::make_unique<sr::render::Texture>(
            sr::render::Texture::loadFromRgba(
                backend_ == Backend::Gl ? sr::render::Backend::Gl
                                        : sr::render::Backend::Sdl,
                renderer_, frame.width, frame.height, frame.rgba));
    } catch (const std::exception& e) {
        std::cerr << "loading overlay: " << e.what() << "\n";
        loadingOverlayTexture_.reset();
        return false;
    }
    return true;
}

void AppSession::clearLoadingOverlay() {
    loadingOverlayTexture_.reset();
}

void AppSession::drawLoadingOverlay(sr::render::Canvas& canvas, int progress,
                                    int durationTicks) {
    if (loadingOverlayTexture_ == nullptr) {
        return;
    }
    const int alpha = sr::render::loadingFadeAlpha(progress, durationTicks);
    if (alpha <= 0) {
        return;
    }
    const SDL_Rect dst{0, 0, loadingOverlayTexture_->width(),
                       loadingOverlayTexture_->height()};
    canvas.copy(*loadingOverlayTexture_, nullptr, dst,
                SDL_Color{255, 255, 255, static_cast<Uint8>(alpha)});
}

bool AppSession::beginMaskTransition(const std::filesystem::path& maskPath,
                                     bool blackFrom,
                                     const std::vector<std::uint8_t>* fromRgba,
                                     int durationTicks) {
    if (maskPath.empty() || window_ == nullptr ||
        (backend_ == Backend::Sdl && renderer_ == nullptr)) {
        return false;
    }
    sr::render::FadeMask mask;
    if (!sr::render::loadFadeMask(maskPath, sr::ui::kCanvasWidth, sr::ui::kCanvasHeight,
                                  mask)) {
        return false;
    }
    clearMaskTransition();
    if (!maskTransition_.begin(mask, fromRgba, blackFrom)) {
        return false;
    }
    maskTransitionStartMs_ = 0;
    maskTransitionPendingStart_ = true;
    maskTransitionDurationTicks_ = std::max(1, durationTicks);
    maskTransitionName_ = maskPath.stem().string();
    maskOverlayProgress_ = -1;
    logEvent(std::string("mask.start ") + maskTransitionName_ + " " +
             (blackFrom ? "black" : "frame"));
    return true;
}

void AppSession::clearMaskTransition() {
    maskTransition_.reset();
    maskOverlayTexture_.reset();
    maskOverlayProgress_ = -1;
    maskTransitionPendingStart_ = false;
    maskTransitionName_.clear();
}

void AppSession::updateMaskTransition(std::uint64_t nowMs) {
    if (!maskTransition_.active()) {
        return;
    }
    if (maskTransitionPendingStart_) {
        // Start the 32-tick clock on the first frame that actually draws the
        // overlay so progress 0 is shown even if scene setup took a moment.
        maskTransitionPendingStart_ = false;
        maskTransitionStartMs_ = nowMs;
    }
    const std::uint64_t elapsed =
        nowMs >= maskTransitionStartMs_ ? nowMs - maskTransitionStartMs_ : 0;
    const int ticks = static_cast<int>(std::min<std::uint64_t>(
        sr::render::MaskTransition::kMaxProgress,
        elapsed * 30u * 32u /
            static_cast<std::uint64_t>(1000 * maskTransitionDurationTicks_)));
    maskTransition_.setProgress(ticks);
    if (!maskTransition_.active()) {
        logEvent(std::string("mask.end ") + maskTransitionName_);
        maskOverlayTexture_.reset();
        maskOverlayProgress_ = -1;
        return;
    }
    if (ticks == maskOverlayProgress_) {
        return;
    }
    if (!maskTransition_.buildOverlay()) {
        clearMaskTransition();
        return;
    }
    try {
        maskOverlayTexture_ = std::make_unique<sr::render::Texture>(
            sr::render::Texture::loadFromRgba(
                backend_ == Backend::Gl ? sr::render::Backend::Gl
                                        : sr::render::Backend::Sdl,
                renderer_, maskTransition_.width(), maskTransition_.height(),
                maskTransition_.overlay()));
        maskOverlayProgress_ = ticks;
        logEvent(std::string("mask.tick ") + maskTransitionName_ + " " +
                 std::to_string(ticks));
    } catch (const std::exception& e) {
        std::cerr << "mask transition: " << e.what() << "\n";
        clearMaskTransition();
    }
}

void AppSession::drawMaskTransition(sr::render::Canvas& canvas) {
    if (!maskTransition_.active()) {
        return;
    }
    updateMaskTransition(SDL_GetTicks64());
    if (!maskTransition_.active() || maskOverlayTexture_ == nullptr) {
        return;
    }
    const SDL_Rect dst{0, 0, maskTransition_.width(), maskTransition_.height()};
    canvas.copy(*maskOverlayTexture_, nullptr, dst, SDL_Color{255, 255, 255, 255});
}

std::vector<std::uint8_t> AppSession::captureFrameRgba() const {
    std::vector<std::uint8_t> result;
    if (window_ == nullptr) {
        return result;
    }
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> physical;
    if (backend_ == Backend::Gl) {
        SDL_GL_GetDrawableSize(window_, &width, &height);
        sr::render::gl::Api* api = sr::render::gl::api();
        if (api == nullptr || width <= 0 || height <= 0) {
            return result;
        }
        physical.resize(static_cast<std::size_t>(width) *
                        static_cast<std::size_t>(height) * 4u);
        api->PixelStorei(GL_PACK_ALIGNMENT, 1);
        api->ReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE,
                        physical.data());
    } else {
        if (renderer_ == nullptr ||
            SDL_GetRendererOutputSize(renderer_, &width, &height) != 0 ||
            width <= 0 || height <= 0) {
            return result;
        }
        physical.resize(static_cast<std::size_t>(width) *
                        static_cast<std::size_t>(height) * 4u);
        if (SDL_RenderReadPixels(renderer_, nullptr, SDL_PIXELFORMAT_ABGR8888,
                                 physical.data(), width * 4) != 0) {
            return result;
        }
    }
    const int logicalW = sr::ui::kCanvasWidth;
    const int logicalH = sr::ui::kCanvasHeight;
    result.resize(static_cast<std::size_t>(logicalW) *
                  static_cast<std::size_t>(logicalH) * 4u, 255);
    const double scale = std::min(static_cast<double>(width) / logicalW,
                                  static_cast<double>(height) / logicalH);
    if (scale <= 0.0) {
        result.clear();
        return result;
    }
    const double offsetX = (static_cast<double>(width) - logicalW * scale) * 0.5;
    const double offsetY = (static_cast<double>(height) - logicalH * scale) * 0.5;
    for (int y = 0; y < logicalH; ++y) {
        const int sampleY = std::clamp(
            static_cast<int>(offsetY + (y + 0.5) * scale), 0, height - 1);
        const int srcY = backend_ == Backend::Gl ? (height - 1 - sampleY) : sampleY;
        for (int x = 0; x < logicalW; ++x) {
            const int sampleX = std::clamp(
                static_cast<int>(offsetX + (x + 0.5) * scale), 0, width - 1);
            const std::uint8_t* src =
                physical.data() +
                (static_cast<std::size_t>(srcY) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(sampleX)) * 4u;
            std::uint8_t* dst =
                result.data() +
                (static_cast<std::size_t>(y) * static_cast<std::size_t>(logicalW) +
                 static_cast<std::size_t>(x)) * 4u;
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = 255;
        }
    }
    return result;
}

void AppSession::processEvent(const SDL_Event& event) {
    if (imgui_) {
        ImGui_ImplSDL2_ProcessEvent(&event);
    }
}

void AppSession::newImGuiFrame(const FramePointer* pointer) {
    if (!imgui_) {
        return;
    }
    if (backend_ == Backend::Gl) {
        ImGui_ImplOpenGL3_NewFrame();
    } else {
        ImGui_ImplSDLRenderer2_NewFrame();
    }
    ImGui_ImplSDL2_NewFrame();
    if (pointer != nullptr && pointer->hover) {
        ImGuiIO& io = ImGui::GetIO();
        // Queue after the SDL backend's own mouse update so the scripted
        // position wins for widgets; buttons stay released.
        io.AddMousePosEvent(pointer->x, pointer->y);
        io.AddMouseButtonEvent(0, false);
    }
    ImGui::NewFrame();
}

void AppSession::beginFrame(SDL_Color clear) {
    int outputWidth = 0;
    int outputHeight = 0;
    bool linear = false;
    if (backend_ == Backend::Gl) {
        int drawableWidth = 0;
        int drawableHeight = 0;
        SDL_GL_GetDrawableSize(window_, &drawableWidth, &drawableHeight);
        glCanvas_->beginFrame(drawableWidth, drawableHeight, clear);
        outputWidth = drawableWidth;
        outputHeight = drawableHeight;
        linear = drawableWidth != sr::ui::kCanvasWidth ||
                 drawableHeight != sr::ui::kCanvasHeight;
    } else if (renderer_ != nullptr) {
        if (SDL_GetRendererOutputSize(renderer_, &outputWidth, &outputHeight) != 0) {
            outputWidth = sr::ui::kCanvasWidth;
            outputHeight = sr::ui::kCanvasHeight;
        }
        linear = outputWidth != sr::ui::kCanvasWidth ||
                 outputHeight != sr::ui::kCanvasHeight;
        if (sdlCanvas_) {
            sdlCanvas_->setLinearScaling(linear);
        }
        SDL_SetRenderDrawColor(renderer_, clear.r, clear.g, clear.b, 255);
        SDL_RenderClear(renderer_);
    }
    if (outputWidth > 0 && outputHeight > 0 &&
        (outputWidth != lastOutputWidth_ || outputHeight != lastOutputHeight_ ||
         linear != lastOutputLinear_)) {
        lastOutputWidth_ = outputWidth;
        lastOutputHeight_ = outputHeight;
        lastOutputLinear_ = linear;
        appendTrace("window.scale output=" + std::to_string(outputWidth) + "x" +
                    std::to_string(outputHeight) + " filter=" +
                    (linear ? "linear" : "nearest"));
    }
}

void AppSession::flushScene() {
    if (backend_ == Backend::Gl && glCanvas_) {
        glCanvas_->endFrame();
    } else if (canvas_ != nullptr) {
        canvas_->flush();
    }
}

void AppSession::renderImGui() {
    if (!imgui_) {
        return;
    }
    ImDrawData* drawData = ImGui::GetDrawData();
    if (backend_ == Backend::Gl) {
        ImGui_ImplOpenGL3_RenderDrawData(drawData);
    } else if (renderer_ != nullptr) {
        ImGui_ImplSDLRenderer2_RenderDrawData(drawData, renderer_);
    }
}

void AppSession::present() {
    if (backend_ == Backend::Gl) {
        if (window_ != nullptr) {
            SDL_GL_SwapWindow(window_);
        }
    } else if (renderer_ != nullptr) {
        SDL_RenderPresent(renderer_);
    }
}

void AppSession::finishGpu() {
    if (backend_ == Backend::Gl && glApi_ != nullptr && glApi_->Finish != nullptr) {
        glApi_->Finish();
    }
}

bool AppSession::captureScreenshot(const std::string& path) {
    const std::filesystem::path output(path);
    if (output.has_parent_path()) {
        std::filesystem::create_directories(output.parent_path());
    }
    SDL_Surface* surface = nullptr;
    if (backend_ == Backend::Gl) {
        int width = 0;
        int height = 0;
        SDL_GL_GetDrawableSize(window_, &width, &height);
        sr::render::gl::Api* api = sr::render::gl::api();
        if (api == nullptr || width <= 0 || height <= 0) {
            std::cerr << "screenshot: no GL context\n";
            return false;
        }
        std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
        api->PixelStorei(GL_PACK_ALIGNMENT, 1);
        api->ReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32,
                                                 SDL_PIXELFORMAT_ARGB8888);
        if (surface == nullptr) {
            std::cerr << "screenshot: " << SDL_GetError() << "\n";
            return false;
        }
        SDL_LockSurface(surface);
        auto* out = static_cast<std::uint32_t*>(surface->pixels);
        for (int y = 0; y < height; ++y) {
            const unsigned char* src =
                pixels.data() + static_cast<std::size_t>(height - 1 - y) * width * 4;
            std::uint32_t* dst = out + static_cast<std::size_t>(y) * (surface->pitch / 4);
            for (int x = 0; x < width; ++x) {
                dst[x] = 0xFF000000U | (static_cast<std::uint32_t>(src[x * 4]) << 16) |
                         (static_cast<std::uint32_t>(src[x * 4 + 1]) << 8) |
                         static_cast<std::uint32_t>(src[x * 4 + 2]);
            }
        }
        SDL_UnlockSurface(surface);
    } else {
        int width = 0;
        int height = 0;
        if (renderer_ == nullptr || SDL_GetRendererOutputSize(renderer_, &width, &height) != 0) {
            std::cerr << "screenshot: " << SDL_GetError() << "\n";
            return false;
        }
        surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32,
                                                 SDL_PIXELFORMAT_ARGB8888);
        if (surface == nullptr) {
            std::cerr << "screenshot: " << SDL_GetError() << "\n";
            return false;
        }
        if (SDL_RenderReadPixels(renderer_, nullptr, SDL_PIXELFORMAT_ARGB8888,
                                 surface->pixels, surface->pitch) != 0) {
            std::cerr << "screenshot: " << SDL_GetError() << "\n";
            SDL_FreeSurface(surface);
            return false;
        }
    }
    const int saved = SDL_SaveBMP(surface, output.string().c_str());
    SDL_FreeSurface(surface);
    if (saved != 0) {
        std::cerr << "screenshot: " << SDL_GetError() << "\n";
        return false;
    }
    std::cout << "saved screenshot: " << output.string() << std::endl;
    return true;
}

ImFont* AppSession::ensureLyricFont(const std::filesystem::path& requested) {
    if (!imgui_) {
        return nullptr;
    }
    if (requested.empty()) {
        return lyricFont_;
    }
    std::error_code ec;
    const std::filesystem::path canonical =
        std::filesystem::weakly_canonical(requested, ec);
    const std::string key = (ec ? requested : canonical).generic_string();
    if (!defaultLyricFontPath_.empty()) {
        const std::filesystem::path defaultCanonical =
            std::filesystem::weakly_canonical(defaultLyricFontPath_, ec);
        if (!ec && key == defaultCanonical.generic_string()) {
            return lyricFont_;
        }
    }
    if (const auto it = extraFonts_.find(key); it != extraFonts_.end()) {
        return it->second;
    }
    if (!std::filesystem::exists(requested)) {
        return lyricFont_;
    }
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig config;
    config.OversampleH = 1;
    config.OversampleV = 1;
    config.PixelSnapH = true;
    ImFont* font = io.Fonts->AddFontFromFileTTF(requested.string().c_str(), 26.0f, &config,
                                                io.Fonts->GetGlyphRangesChineseFull());
    if (font == nullptr) {
        return lyricFont_;
    }
    if (imgui_) {
        if (backend_ == Backend::Gl) {
            ImGui_ImplOpenGL3_DestroyFontsTexture();
        } else {
            ImGui_ImplSDLRenderer2_DestroyFontsTexture();
        }
    }
    extraFonts_[key] = font;
    return font;
}

void AppSession::logScene(const std::string& name) {
    appendTrace("scene.enter " + name);
}

void AppSession::logEvent(const std::string& event) {
    appendTrace(event);
}

} // namespace sr::app
