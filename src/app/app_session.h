#pragma once

#include <SDL.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>

#include "render/gl_api.h"

struct ImFont;

namespace sr::render {
class Canvas;
class GlCanvas;
class SdlCanvas;
class TextRenderer;
}

namespace sr::app {

// Process-wide SDL window + renderer/GL-context owner shared by the menu and
// the Reader. Interactive srplayer sessions keep one AppSession alive across
// menu -> reader -> menu transitions instead of recreating the window.
class AppSession {
public:
    enum class Backend { Sdl, Gl };

    explicit AppSession(Backend backend, const char* title = "Symphonic Rain");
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

    // ImGui is optional (debug/trainer panels only). Game menu/Reader paths
    // never require it; --no-imgui keeps it completely uninitialized.
    void setImGuiAllowed(bool allowed);
    bool imGuiAllowed() const { return imguiAllowed_; }
    bool ensureImGui();
    bool hasImGui() const { return imgui_; }

    sr::render::TextRenderer& text();

    void processEvent(const SDL_Event& event);
    void newImGuiFrame();
    void beginFrame(SDL_Color clear);
    void flushScene();
    void renderImGui();
    void present();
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
};

void setAppTracePath(const std::string& path);

} // namespace sr::app
