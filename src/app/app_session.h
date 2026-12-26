#pragma once

#include <SDL.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "render/gl_api.h"
#include "render/mask_transition.h"

struct ImFont;

namespace sr::render {
class Canvas;
class GlCanvas;
class SdlCanvas;
class TextRenderer;
class Texture;
enum class ScaleFilter;
}

namespace sr::app {

// Process-wide SDL window + renderer/GL-context owner shared by the menu and
// the Reader. Interactive srplayer sessions keep one AppSession alive across
// menu -> reader -> menu transitions instead of recreating the window.
class AppSession {
public:
    enum class Backend { Sdl, Gl };

    explicit AppSession(Backend backend, const char* title = "Symphonic Rain",
                        int windowWidth = 0, int windowHeight = 0);
    ~AppSession();

    AppSession(const AppSession&) = delete;
    AppSession& operator=(const AppSession&) = delete;

    Backend backend() const { return backend_; }
    bool isOpenGl() const { return backend_ == Backend::Gl; }
    SDL_Window* window() const { return window_; }
    SDL_Renderer* renderer() const { return renderer_; }
    sr::render::Canvas& canvas();
    const sr::render::Canvas& canvas() const;
    sr::render::GlCanvas* glCanvas() const { return glCanvas_.get(); }

    void setTitle(const std::string& title);
    void setCursorVisible(bool visible);
    void setSwapInterval(int interval);
    // Option "Display Size": true = windowed 1280x720, false = desktop fullscreen.
    void setWindowMode(bool windowed);
    bool isWindowed() const;
    // Post-upscale filter for output sizes other than 1280x720 (GL backend;
    // SDL keeps texture-unit linear filtering). 1:1 rendering is unchanged.
    void setScaleFilter(sr::render::ScaleFilter filter);

    // Loading-card crossfade shown while the menu prepares a screen/song
    // change. Target frame = black canvas + now_loading card at (1024,632);
    // alpha grows 0..255 over the requested 30Hz tick duration.
    bool beginLoadingOverlay(const std::filesystem::path& cardPath);
    void clearLoadingOverlay();
    void drawLoadingOverlay(sr::render::Canvas& canvas, int progress, int durationTicks);
    bool loadingOverlayReady() const { return loadingOverlayTexture_ != nullptr; }

    // Original Free Play full-screen mask transitions (mode-9 style):
    // entry = FadeMask07 Swirl from black, exit = FadeMask14 Windmill from the
    // last closed-curtain Reader frame. The overlay is drawn over the live
    // target scene until 32 mask-progress ticks have elapsed. durationTicks
    // is the number of 30Hz wall ticks needed to reach progress 32 (standard
    // 32; the fast return-to-Title path measured at 16).
    bool beginMaskTransition(const std::filesystem::path& maskPath, bool blackFrom,
                             const std::vector<std::uint8_t>* fromRgba = nullptr,
                             int durationTicks = 32);
    void clearMaskTransition();
    void updateMaskTransition(std::uint64_t nowMs);
    void drawMaskTransition(sr::render::Canvas& canvas);
    bool maskTransitionActive() const { return maskTransition_.active(); }
    // Capture the current back buffer as top-down logical 1280x720 RGBA8.
    std::vector<std::uint8_t> captureFrameRgba() const;

    // ImGui is optional (debug/trainer panels only). Game menu/Reader paths
    // never require it; --no-imgui keeps it completely uninitialized.
    void setImGuiAllowed(bool allowed);
    bool imGuiAllowed() const { return imguiAllowed_; }
    bool ensureImGui();
    bool hasImGui() const { return imgui_; }

    sr::render::TextRenderer& text();

    void processEvent(const SDL_Event& event);
    // Optional synthetic pointer override for offline capture/training runs.
    // When non-null, the SDL backend's live mouse polling is overridden with
    // the supplied logical-canvas coordinates for this frame.
    struct FramePointer {
        float x = 0.0f;
        float y = 0.0f;
        bool hover = false;
    };
    void newImGuiFrame(const FramePointer* pointer = nullptr);
    void beginFrame(SDL_Color clear);
    void flushScene();
    void renderImGui();
    void present();
    void finishGpu();
    bool captureScreenshot(const std::string& path);

    ImFont* uiFont() const { return uiFont_; }
    ImFont* lyricFont() const { return lyricFont_; }
    ImFont* ensureLyricFont(const std::filesystem::path& requested);

    void logScene(const std::string& name);
    void logEvent(const std::string& event);

private:
    void init(const char* title);
    void shutdownImGui();
    void cleanup();

    Backend backend_ = Backend::Sdl;
    int requestedWindowWidth_ = 0;
    int requestedWindowHeight_ = 0;
    int lastOutputWidth_ = -1;
    int lastOutputHeight_ = -1;
    bool lastOutputLinear_ = false;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_GLContext glContext_ = nullptr;
    std::unique_ptr<sr::render::gl::Api> glApi_;
    std::unique_ptr<sr::render::GlCanvas> glCanvas_;
    std::unique_ptr<sr::render::SdlCanvas> sdlCanvas_;
    std::unique_ptr<sr::render::TextRenderer> textRenderer_;
    sr::render::Canvas* canvas_ = nullptr;
    bool imgui_ = false;
    bool imguiAllowed_ = true;
    bool cursorVisible_ = true;
    ImFont* uiFont_ = nullptr;
    ImFont* lyricFont_ = nullptr;
    std::filesystem::path defaultLyricFontPath_;
    std::map<std::string, ImFont*> extraFonts_;
    sr::render::MaskTransition maskTransition_;
    std::uint64_t maskTransitionStartMs_ = 0;
    bool maskTransitionPendingStart_ = false;
    int maskTransitionDurationTicks_ = 32;
    std::string maskTransitionName_;
    int maskOverlayProgress_ = -1;
    std::unique_ptr<sr::render::Texture> maskOverlayTexture_;
    std::unique_ptr<sr::render::Texture> loadingOverlayTexture_;
};

void setAppTracePath(const std::string& path);

} // namespace sr::app
