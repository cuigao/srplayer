#define SDL_MAIN_HANDLED

#include <SDL.h>
#include <SDL_image.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "app/song_catalog.h"
#include "core/hypack.h"
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

constexpr int kCanvasW = 1280;
constexpr int kCanvasH = 720;

struct Texture {
    SDL_Texture* tex = nullptr;
    int w = 0;
    int h = 0;
    bool valid() const { return tex != nullptr; }
};

struct Options {
    fs::path songs = "data/songs";
    fs::path ui;
    fs::path game = "archive/Symphonic Rain";
    std::string reader;
    std::string language = "zh";
    std::string play;
    std::string startSong;
    bool list = false;
    bool startSelect = false;
};

struct UiTextures {
    Texture titleBack;
    Texture titleItems[8];
    Texture sselBg;
    Texture sselFrame;
    Texture btnBack;
    Texture btnNext;
    Texture btnPlay;
    Texture btnExit;
    Texture cursor;
    bool loaded = false;
};

struct SongArt {
    Texture title;
    Texture data;
    std::unique_ptr<sr::HyPack> pak;
    int index = -1;
};

const char* kTitleNames[8] = {"TitleStart.png", "TitleLoad.png", "TitleAlbum.png",
                              "TitleMusic.png", "TitleFree.png", "TitleScore.png",
                              "TitleOption.png", "TitleQuit.png"};
const char* kTitleLabels[8] = {"Game Start", "Data Load", "Album", "Music",
                               "Free Play", "Score", "Option", "Quit"};
const int kTitleTops[8] = {46, 93, 169, 216, 295, 371, 447, 523};

struct Layout {
    static constexpr int titleX = 105;
    static constexpr int titleFrameH = 47;
    static constexpr int frameX = 368;
    static constexpr int frameY = 80;
    static constexpr int frameW = 543;
    static constexpr int frameH = 229;
    static constexpr int songX = 379;
    static constexpr int songY = 89;
    static constexpr int songW = 528;
    static constexpr int songH = 216;
    static constexpr int dataX = 439;
    static constexpr int dataY = 334;
    static constexpr int dataW = 400;
    static constexpr int dataH = 294;
    static constexpr int backX = 248;
    static constexpr int backY = 588;
    static constexpr int backW = 168;
    static constexpr int backH = 46;
    static constexpr int nextX = 863;
    static constexpr int nextY = 588;
    static constexpr int nextW = 168;
    static constexpr int nextH = 46;
    static constexpr int playX = 550;
    static constexpr int playY = 647;
    static constexpr int playW = 180;
    static constexpr int playH = 50;
    static constexpr int exitX = 1067;
    static constexpr int exitY = 680;
    static constexpr int exitW = 106;
    static constexpr int exitH = 26;
};

Options parseOptions(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto value = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                throw std::runtime_error(std::string("missing value for ") + name);
            }
            return argv[++i];
        };
        if (arg == "--songs") {
            options.songs = value("--songs");
        } else if (arg == "--ui") {
            options.ui = value("--ui");
        } else if (arg == "--game") {
            options.game = value("--game");
        } else if (arg == "--reader") {
            options.reader = value("--reader");
        } else if (arg == "--language") {
            options.language = value("--language");
        } else if (arg == "--play") {
            options.play = value("--play");
        } else if (arg == "--start-song") {
            options.startSong = value("--start-song");
        } else if (arg == "--list") {
            options.list = true;
        } else if (arg == "--select") {
            options.startSelect = true;
        } else if (arg == "--help") {
            std::cout << "srselect [-songs <dir>] [-game <dir>] [--ui <dir>] "
                         "[--reader <exe>] [--language <code>] [--select] "
                         "[--start-song <id>] [--play <id>] [--list]\n";
            std::exit(0);
        } else {
            throw std::runtime_error("unknown option: " + arg);
        }
    }
    return options;
}

fs::path findReader(const Options& options, const char* argv0) {
    if (!options.reader.empty()) {
        return options.reader;
    }
    const fs::path exe = fs::path(argv0).parent_path();
    for (const char* name : {"srreader.exe", "srreader"}) {
        const fs::path candidate = exe / name;
        if (fs::exists(candidate)) {
            return candidate;
        }
    }
    return "srreader";
}

std::string quote(const fs::path& path) {
    return "\"" + path.string() + "\"";
}

std::string difficultyName(int index) {
    switch (index) {
    case 0: return "hard";
    case 1: return "normal";
    default: return "easy";
    }
}

bool difficultyAvailable(const sr::app::SongEntry& song, int index) {
    return index == 0 ? song.hard : index == 1 ? song.normal : song.easy;
}

int runCommand(std::string command) {
#ifdef _WIN32
    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    std::vector<char> buffer(command.begin(), command.end());
    buffer.push_back('\0');
    if (!CreateProcessA(nullptr, buffer.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        nullptr, &startup, &process)) {
        return -1;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    return static_cast<int>(code);
#else
    return std::system(command.c_str());
#endif
}

bool loadPng(SDL_Renderer* renderer, const std::vector<std::uint8_t>& bytes, Texture& out) {
    if (bytes.empty()) {
        return false;
    }
    SDL_RWops* rw = SDL_RWFromConstMem(bytes.data(), static_cast<int>(bytes.size()));
    if (rw == nullptr) {
        return false;
    }
    SDL_Texture* texture = IMG_LoadTexture_RW(renderer, rw, 1);
    if (texture == nullptr) {
        return false;
    }
    int w = 0;
    int h = 0;
    SDL_QueryTexture(texture, nullptr, nullptr, &w, &h);
    out.tex = texture;
    out.w = w;
    out.h = h;
    return true;
}

bool loadFromPak(SDL_Renderer* renderer, const sr::HyPack& pak, const std::string& name,
                 Texture& out) {
    try {
        const sr::HyPackEntry* entry = pak.find(name);
        if (entry == nullptr) {
            return false;
        }
        const std::vector<std::uint8_t> bytes = pak.read(*entry);
        return loadPng(renderer, bytes, out);
    } catch (...) {
        return false;
    }
}

void draw(SDL_Renderer* renderer, const Texture& texture, int x, int y, int w, int h,
          int srcY = 0, int srcH = 0, int mod = 255, int srcX = 0, int srcW = 0) {
    if (!texture.valid()) {
        return;
    }
    if (srcH <= 0) {
        srcH = texture.h;
    }
    if (srcW <= 0) {
        srcW = texture.w;
    }
    SDL_Rect src{srcX, srcY, srcW, srcH};
    SDL_Rect dst{x, y, w, h};
    SDL_SetTextureColorMod(texture.tex, static_cast<Uint8>(mod), static_cast<Uint8>(mod),
                           static_cast<Uint8>(mod));
    SDL_SetTextureAlphaMod(texture.tex, 255);
    SDL_SetTextureBlendMode(texture.tex, SDL_BLENDMODE_BLEND);
    SDL_RenderCopy(renderer, texture.tex, &src, &dst);
}

bool loadUi(SDL_Renderer* renderer, const Options& options, UiTextures& ui) {
    const fs::path pakPath = options.game / "Game.pak";
    if (!fs::exists(pakPath)) {
        return false;
    }
    try {
        const sr::HyPack pak = sr::HyPack::open(pakPath);
        bool ok = loadFromPak(renderer, pak, "TitleBack.png", ui.titleBack);
        for (int i = 0; i < 8; ++i) {
            ok = loadFromPak(renderer, pak, kTitleNames[i], ui.titleItems[i]) && ok;
        }
        ok = loadFromPak(renderer, pak, "SSelBG.png", ui.sselBg) && ok;
        ok = loadFromPak(renderer, pak, "SSelFrame.png", ui.sselFrame) && ok;
        ok = loadFromPak(renderer, pak, "SSelBtnBack.png", ui.btnBack) && ok;
        ok = loadFromPak(renderer, pak, "SSelBtnNext.png", ui.btnNext) && ok;
        ok = loadFromPak(renderer, pak, "SSelBtnPlay.png", ui.btnPlay) && ok;
        ok = loadFromPak(renderer, pak, "SSelBtnExit.png", ui.btnExit) && ok;
        loadFromPak(renderer, pak, "Cursor.png", ui.cursor);
        ui.loaded = ok;
        return ok;
    } catch (...) {
        return false;
    }
}

void loadSongArt(SDL_Renderer* renderer, const Options& options,
                 const std::vector<sr::app::SongEntry>& songs, int index, SongArt& art) {
    if (index == art.index) {
        return;
    }
    art.index = index;
    if (art.title.valid()) {
        SDL_DestroyTexture(art.title.tex);
        art.title = Texture{};
    }
    if (art.data.valid()) {
        SDL_DestroyTexture(art.data.tex);
        art.data = Texture{};
    }
    art.pak.reset();
    if (index < 0 || index >= static_cast<int>(songs.size())) {
        return;
    }
    const auto& song = songs[index];
    const fs::path pakPath = options.game / "Song" / song.id / "Song.pak";
    if (!fs::exists(pakPath)) {
        return;
    }
    try {
        art.pak = std::make_unique<sr::HyPack>(sr::HyPack::open(pakPath));
        const char* candidates[4] = {options.language.c_str(), "zh", "en", "ja"};
        for (const char* candidate : candidates) {
            const std::string suffix = std::string("_") + candidate + ".png";
            if (!art.title.valid()) {
                (void)loadFromPak(renderer, *art.pak, "songtitle" + suffix, art.title);
            }
            if (!art.data.valid()) {
                (void)loadFromPak(renderer, *art.pak, "songdata" + suffix, art.data);
            }
        }
    } catch (...) {
        art.pak.reset();
    }
}

ImFont* loadSerifFont() {
    ImGuiIO& io = ImGui::GetIO();
    for (const char* path : {"C:/Windows/Fonts/georgia.ttf", "C:/Windows/Fonts/times.ttf",
                             "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf"}) {
        if (fs::exists(path)) {
            if (ImFont* font = io.Fonts->AddFontFromFileTTF(path, 44.0f)) {
                return font;
            }
        }
    }
    return io.FontDefault;
}

ImFont* loadUiFont() {
    ImGuiIO& io = ImGui::GetIO();
    for (const char* path : {"C:/Windows/Fonts/msyh.ttc", "C:/Windows/Fonts/simhei.ttf",
                             "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"}) {
        if (fs::exists(path)) {
            if (ImFont* font = io.Fonts->AddFontFromFileTTF(
                    path, 24.0f, nullptr, io.Fonts->GetGlyphRangesChineseFull())) {
                return font;
            }
        }
    }
    return io.Fonts->AddFontDefault();
}

} // namespace

int main(int argc, char** argv) {
    try {
        Options options = parseOptions(argc, argv);
        std::vector<sr::app::SongEntry> songs =
            sr::app::scanSongCatalog(options.songs, options.language);
        songs.erase(std::remove_if(songs.begin(), songs.end(),
                                   [](const sr::app::SongEntry& song) {
                                       return !song.playable();
                                   }),
                    songs.end());

        if (options.list) {
            for (const auto& song : songs) {
                std::cout << song.id << "\t" << song.title << "\t"
                          << (song.hard ? "H" : "-") << (song.normal ? "N" : "-")
                          << (song.easy ? "E" : "-") << "\n";
            }
            return 0;
        }
        if (songs.empty()) {
            std::cerr << "no playable songs under " << options.songs << "\n";
            return 1;
        }

        const fs::path reader = findReader(options, argv[0]);
        const std::string baseCommand = quote(reader);

        if (!options.play.empty()) {
            const auto it = std::find_if(
                songs.begin(), songs.end(), [&](const sr::app::SongEntry& song) {
                    return song.id == options.play ||
                           song.dir.filename().string() == options.play;
                });
            if (it == songs.end()) {
                std::cerr << "song not found: " << options.play << "\n";
                return 1;
            }
            const int difficulty = it->hard ? 0 : (it->normal ? 1 : 2);
            std::string command = baseCommand + " --song " + quote(it->dir) +
                                  " --difficulty " + difficultyName(difficulty) +
                                  " --language " + options.language + " --quit-on-end";
            if (!options.ui.empty()) {
                command += " --ui " + quote(options.ui);
            }
            std::cout << "launch: " << command << std::endl;
            return runCommand(command);
        }

        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
        }
        IMG_Init(IMG_INIT_PNG);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
        SDL_Window* window = SDL_CreateWindow(
            "Symphonic Rain - Free Play", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            kCanvasW, kCanvasH, SDL_WINDOW_RESIZABLE);
        if (window == nullptr) {
            throw std::runtime_error(std::string("SDL_CreateWindow failed: ") +
                                     SDL_GetError());
        }
        SDL_Renderer* renderer = SDL_CreateRenderer(
            window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (renderer == nullptr) {
            renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        }
        if (renderer == nullptr) {
            throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") +
                                     SDL_GetError());
        }
        SDL_RenderSetLogicalSize(renderer, kCanvasW, kCanvasH);

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();
        ImGuiIO& io = ImGui::GetIO();
        io.FontDefault = loadUiFont();
        ImFont* serif = loadSerifFont();
        (void)serif;
        ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer2_Init(renderer);

        UiTextures ui;
        if (!loadUi(renderer, options, ui)) {
            std::cerr << "warning: Game.pak UI textures not found; text fallback\n";
        }
        if (ui.cursor.valid()) {
            SDL_ShowCursor(SDL_DISABLE);
        }
        SongArt art;

        enum class Mode { Title, Select };
        Mode mode = options.startSelect ? Mode::Select : Mode::Title;
        int titleIndex = 4;
        int songIndex = 0;
        int difficulty = 0;
        if (!options.startSong.empty()) {
            const auto it = std::find_if(
                songs.begin(), songs.end(), [&](const sr::app::SongEntry& song) {
                    return song.id == options.startSong ||
                           song.dir.filename().string() == options.startSong;
                });
            if (it != songs.end()) {
                songIndex = static_cast<int>(std::distance(songs.begin(), it));
                mode = Mode::Select;
            }
        }
        std::string status;

        auto launch = [&]() {
            if (!difficultyAvailable(songs[songIndex], difficulty)) {
                status = "difficulty not available";
                return;
            }
            std::string command = baseCommand + " --song " + quote(songs[songIndex].dir) +
                                  " --difficulty " + difficultyName(difficulty) +
                                  " --language " + options.language + " --quit-on-end";
            if (!options.ui.empty()) {
                command += " --ui " + quote(options.ui);
            }
            std::cout << "launch: " << command << std::endl;
            const int rc = runCommand(command);
            status = "reader exited: " + std::to_string(rc);
            SDL_RaiseWindow(window);
        };

        auto activateTitle = [&]() {
            if (titleIndex == 4) {
                mode = Mode::Select;
                art.index = -1;
                status.clear();
            } else if (titleIndex == 7) {
                SDL_Event quit;
                quit.type = SDL_QUIT;
                SDL_PushEvent(&quit);
            } else {
                status = std::string(kTitleLabels[titleIndex]) + ": not implemented";
            }
        };

        bool running = true;
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL2_ProcessEvent(&event);
                if (event.type == SDL_QUIT) {
                    running = false;
                }
            }

            if (mode == Mode::Select) {
                loadSongArt(renderer, options, songs, songIndex, art);
            }

            ImGui_ImplSDLRenderer2_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();

            const ImVec2 mouse = io.MousePos;
            const bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
            const bool doubleClicked = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
            const auto hover = [&](int x, int y, int w, int h) {
                return mouse.x >= x && mouse.x < x + w && mouse.y >= y &&
                       mouse.y < y + h;
            };

            if (mode == Mode::Title) {
                if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
                    titleIndex = (titleIndex + 7) % 8;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
                    titleIndex = (titleIndex + 1) % 8;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_Enter) ||
                    ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
                    activateTitle();
                }
                if (clicked || doubleClicked) {
                    for (int i = 0; i < 8; ++i) {
                        const int y = kTitleTops[i];
                        const int w = ui.titleItems[i].valid() ? ui.titleItems[i].w : 260;
                        if (hover(Layout::titleX, y, w, Layout::titleFrameH)) {
                            titleIndex = i;
                            if (doubleClicked) {
                                activateTitle();
                            }
                            break;
                        }
                    }
                }
            } else {
                if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) ||
                    ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
                    songIndex = (songIndex + static_cast<int>(songs.size()) - 1) %
                                static_cast<int>(songs.size());
                }
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) ||
                    ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
                    songIndex = (songIndex + 1) % static_cast<int>(songs.size());
                }
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    mode = Mode::Title;
                    status.clear();
                }
                if (ImGui::IsKeyPressed(ImGuiKey_Enter) ||
                    ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
                    launch();
                }
                if (ImGui::IsKeyPressed(ImGuiKey_H)) {
                    difficulty = 0;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_N)) {
                    difficulty = 1;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_E)) {
                    difficulty = 2;
                }
                if (clicked || doubleClicked) {
                    if (hover(Layout::backX, Layout::backY, Layout::backW, Layout::backH)) {
                        songIndex = (songIndex + static_cast<int>(songs.size()) - 1) %
                                    static_cast<int>(songs.size());
                    } else if (hover(Layout::nextX, Layout::nextY, Layout::nextW,
                                     Layout::nextH)) {
                        songIndex = (songIndex + 1) %
                                    static_cast<int>(songs.size());
                    } else if (hover(Layout::exitX, Layout::exitY, Layout::exitW,
                                     Layout::exitH)) {
                        SDL_Event quit;
                        quit.type = SDL_QUIT;
                        SDL_PushEvent(&quit);
                    } else if (hover(Layout::playX, Layout::playY, Layout::playW,
                                     Layout::playH) ||
                               (doubleClicked &&
                                hover(Layout::frameX, Layout::frameY, Layout::frameW,
                                      Layout::frameH))) {
                        launch();
                    }
                }
            }

            SDL_SetRenderDrawColor(renderer, 8, 10, 16, 255);
            SDL_RenderClear(renderer);

            if (mode == Mode::Title) {
                draw(renderer, ui.titleBack, 0, 0, kCanvasW, kCanvasH);
                for (int i = 0; i < 8; ++i) {
                    const int y = kTitleTops[i];
                    if (ui.titleItems[i].valid()) {
                        draw(renderer, ui.titleItems[i], Layout::titleX, y,
                             ui.titleItems[i].w, Layout::titleFrameH,
                             i == titleIndex ? Layout::titleFrameH : 0,
                             Layout::titleFrameH, i == titleIndex ? 255 : 110);
                    } else {
                        ImGui::GetBackgroundDrawList()->AddText(
                            io.FontDefault, 30.0f,
                            ImVec2(static_cast<float>(Layout::titleX),
                                   static_cast<float>(kTitleTops[i] + 8)),
                            i == titleIndex ? IM_COL32(255, 255, 255, 255)
                                            : IM_COL32(130, 130, 130, 255),
                            kTitleLabels[i]);
                    }
                }
            } else {
                draw(renderer, ui.sselBg, 0, 0, kCanvasW, kCanvasH);
                if (art.title.valid()) {
                    draw(renderer, art.title, Layout::songX, Layout::songY,
                         Layout::songW, Layout::songH);
                } else {
                    ImGui::GetBackgroundDrawList()->AddText(
                        io.FontDefault, 34.0f, ImVec2(470.0f, 190.0f),
                        IM_COL32(255, 255, 255, 255), songs[songIndex].title.c_str());
                }
                if (ui.sselFrame.valid()) {
                    draw(renderer, ui.sselFrame, Layout::frameX, Layout::frameY,
                         Layout::frameW, Layout::frameH);
                }
                if (art.data.valid()) {
                    draw(renderer, art.data, Layout::dataX, Layout::dataY,
                         Layout::dataW, Layout::dataH);
                } else {
                    ImGui::GetBackgroundDrawList()->AddText(
                        io.FontDefault, 24.0f, ImVec2(470.0f, 408.0f),
                        IM_COL32(40, 40, 40, 255), songs[songIndex].title.c_str());
                }
                draw(renderer, ui.btnBack, Layout::backX, Layout::backY, Layout::backW,
                     Layout::backH, 0, Layout::backH);
                draw(renderer, ui.btnNext, Layout::nextX, Layout::nextY, Layout::nextW,
                     Layout::nextH, 0, Layout::nextH);
                draw(renderer, ui.btnPlay, Layout::playX, Layout::playY, Layout::playW,
                     Layout::playH, 0, Layout::playH);
                draw(renderer, ui.btnExit, Layout::exitX, Layout::exitY, Layout::exitW,
                     Layout::exitH, 0, Layout::exitH);

                ImGui::GetBackgroundDrawList()->AddText(
                    io.FontDefault, 20.0f, ImVec2(60.0f, 690.0f),
                    IM_COL32(200, 210, 230, 255),
                    ("H/N/E: difficulty  " + difficultyName(difficulty)).c_str());
            }

            if (!status.empty()) {
                ImGui::GetBackgroundDrawList()->AddText(
                    io.FontDefault, 20.0f, ImVec2(60.0f, 660.0f),
                    IM_COL32(255, 210, 120, 255), status.c_str());
            }

            if (ui.cursor.valid() &&
                (SDL_GetWindowFlags(window) & SDL_WINDOW_MOUSE_FOCUS) != 0) {
                const int frame = static_cast<int>(SDL_GetTicks() / 250) % 2;
                int mx = 0;
                int my = 0;
                SDL_GetMouseState(&mx, &my);
                int ww = kCanvasW;
                int wh = kCanvasH;
                SDL_GetWindowSize(window, &ww, &wh);
                const float sx = ww > 0 ? static_cast<float>(kCanvasW) / ww : 1.0f;
                const float sy = wh > 0 ? static_cast<float>(kCanvasH) / wh : 1.0f;
                const int cx = static_cast<int>(mx * sx);
                const int cy = static_cast<int>(my * sy);
                draw(renderer, ui.cursor, cx, cy, 32, 32, 0, 32, 255, frame * 32, 32);
            }

            ImGui::Render();
            ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
            SDL_RenderPresent(renderer);
        }

        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        IMG_Quit();
        SDL_Quit();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "srselect: " << e.what() << "\n";
        return 1;
    }
}
