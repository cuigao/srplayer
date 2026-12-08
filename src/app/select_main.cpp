#define SDL_MAIN_HANDLED

#include <SDL.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "app/song_catalog.h"
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

struct Options {
    fs::path songs = "data/songs";
    fs::path ui;
    std::string reader;
    std::string language = "en";
    bool list = false;
    bool startSelect = false;
    std::string play;  // --play <song id>: launch and exit (no window)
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
        } else if (arg == "--reader") {
            options.reader = value("--reader");
        } else if (arg == "--language") {
            options.language = value("--language");
        } else if (arg == "--list") {
            options.list = true;
        } else if (arg == "--select") {
            options.startSelect = true;
        } else if (arg == "--play") {
            options.play = value("--play");
        } else if (arg == "--help") {
            std::cout << "srselect [-songs <dir>] [--ui <dir>] [--reader <exe>] "
                         "[--language <code>] [--select] [--play <id>] [--list]\n";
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

ImFont* loadCjkFont() {
    ImGuiIO& io = ImGui::GetIO();
    const char* candidates[] = {
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/msyhl.ttc",
        "C:/Windows/Fonts/simhei.ttf",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/System/Library/Fonts/PingFang.ttc",
    };
    for (const char* path : candidates) {
        if (fs::exists(path)) {
            if (ImFont* font = io.Fonts->AddFontFromFileTTF(
                    path, 28.0f, nullptr, io.Fonts->GetGlyphRangesChineseFull())) {
                return font;
            }
        }
    }
    return io.Fonts->AddFontDefault();
}

const char* kTitleItems[] = {"Game Start", "Data Load", "Album", "Music",
                             "Free Play", "Score", "Option", "Quit"};

} // namespace

int main(int argc, char** argv) {
    try {
        Options options = parseOptions(argc, argv);
        std::vector<sr::app::SongEntry> songs =
            sr::app::scanSongCatalog(options.songs, options.language);
        songs.erase(std::remove_if(songs.begin(), songs.end(),
                                   [](const sr::app::SongEntry& s) {
                                       return !s.playable();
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
                                  " --difficulty " + difficultyName(difficulty);
            if (!options.ui.empty()) {
                command += " --ui " + quote(options.ui);
            }
            std::cout << "launch: " << command << std::endl;
            return runCommand(command);
        }

        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
        }
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
        SDL_Window* window = SDL_CreateWindow(
            "Symphonic Rain - Free Play", SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_RESIZABLE);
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
        SDL_RenderSetLogicalSize(renderer, 1280, 720);

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();
        ImGuiIO& io = ImGui::GetIO();
        io.FontDefault = loadCjkFont();
        ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer2_Init(renderer);

        enum class Mode { Title, Select };
        Mode mode = options.startSelect ? Mode::Select : Mode::Title;
        int titleIndex = 4;  // Free Play
        int songIndex = 0;
        int difficulty = 0;
        std::string status;

        bool running = true;
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL2_ProcessEvent(&event);
                if (event.type == SDL_QUIT) {
                    running = false;
                }
            }

            ImGui_ImplSDLRenderer2_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();

            if (mode == Mode::Title) {
                if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
                    titleIndex = (titleIndex + 7) % 8;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
                    titleIndex = (titleIndex + 1) % 8;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_Enter) ||
                    ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
                    if (titleIndex == 4) {
                        mode = Mode::Select;
                        status.clear();
                    } else if (titleIndex == 7) {
                        running = false;
                    } else {
                        status = std::string(kTitleItems[titleIndex]) + ": not implemented";
                    }
                }
            } else {
                if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
                    songIndex = (songIndex + static_cast<int>(songs.size()) - 1) %
                                static_cast<int>(songs.size());
                    difficulty = 0;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
                    songIndex = (songIndex + 1) % static_cast<int>(songs.size());
                    difficulty = 0;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    mode = Mode::Title;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
                    difficulty = (difficulty + 2) % 3;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
                    difficulty = (difficulty + 1) % 3;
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
                if (ImGui::IsKeyPressed(ImGuiKey_Enter) ||
                    ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
                    if (difficultyAvailable(songs[songIndex], difficulty)) {
                        std::string command = baseCommand + " --song " +
                                              quote(songs[songIndex].dir) +
                                              " --difficulty " + difficultyName(difficulty);
                        if (!options.ui.empty()) {
                            command += " --ui " + quote(options.ui);
                        }
                        std::cout << "launch: " << command << std::endl;
                        const int rc = runCommand(command);
                        status = "reader exited: " + std::to_string(rc);
                    } else {
                        status = "difficulty not available for this song";
                    }
                }
            }

            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(io.DisplaySize);
            ImGui::Begin("menu", nullptr,
                         ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoScrollbar);
            if (mode == Mode::Title) {
                ImGui::SetCursorPos(ImVec2(110, 80));
                for (int i = 0; i < 8; ++i) {
                    const bool selected = i == titleIndex;
                    ImGui::SetCursorPosX(110);
                    ImGui::TextColored(selected ? ImVec4(1, 1, 1, 1)
                                                : ImVec4(0.45f, 0.45f, 0.5f, 1),
                                       "%s %s", selected ? ">" : " ",
                                       kTitleItems[i]);
                    ImGui::Dummy(ImVec2(1, 8));
                }
                ImGui::SetCursorPos(ImVec2(110, 620));
                ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.9f, 1),
                                   "Up/Down + Enter    Esc quits");
            } else {
                ImGui::SetCursorPos(ImVec2(60, 40));
                ImGui::TextColored(ImVec4(0.7f, 0.8f, 1, 1), "Free Play - Song Select");
                ImGui::SetCursorPosY(80);
                for (int i = 0; i < static_cast<int>(songs.size()); ++i) {
                    const bool selected = i == songIndex;
                    const auto& song = songs[i];
                    const std::string charts =
                        std::string(song.hard ? "H" : "-") +
                        (song.normal ? "N" : "-") + (song.easy ? "E" : "-");
                    ImGui::SetCursorPosX(60);
                    ImGui::TextColored(selected ? ImVec4(1, 1, 1, 1)
                                                : ImVec4(0.55f, 0.55f, 0.6f, 1),
                                       "%s %s  %s  [%s]", selected ? ">" : " ",
                                       song.id.c_str(), song.title.c_str(),
                                       charts.c_str());
                }
                const auto& song = songs[songIndex];
                ImGui::SetCursorPos(ImVec2(60, 620));
                ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.9f, 1),
                                   "%s  %s   difficulty: %s   (H/N/E, Left/Right)",
                                   song.id.c_str(), song.title.c_str(),
                                   difficultyName(difficulty).c_str());
                ImGui::SetCursorPosY(645);
                ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.9f, 1),
                                   "Enter: play    Esc: back    Up/Down: song");
            }
            if (!status.empty()) {
                ImGui::SetCursorPos(ImVec2(60, 680));
                ImGui::TextColored(ImVec4(1, 0.8f, 0.4f, 1), "%s", status.c_str());
            }
            ImGui::End();

            ImGui::Render();
            SDL_SetRenderDrawColor(renderer, 8, 10, 16, 255);
            SDL_RenderClear(renderer);
            ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
            SDL_RenderPresent(renderer);
        }

        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "srselect: " << e.what() << "\n";
        return 1;
    }
}
