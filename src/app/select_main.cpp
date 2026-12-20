#define SDL_MAIN_HANDLED

#include <SDL.h>
#include <SDL_image.h>

#include "app/app_session.h"
#include "app/config.h"
#include "app/menu_button_state.h"
#include "app/option_state.h"
#include "app/player_api.h"
#include "app/song_catalog.h"
#include "core/hypack.h"
#include "imgui.h"
#include "render/canvas.h"
#include "render/texture.h"
#include "ui/ui_pack.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

constexpr int kCanvasW = 1280;
constexpr int kCanvasH = 720;

struct Texture {
    sr::render::Texture render;
    int w = 0;
    int h = 0;
    bool valid() const { return w > 0 && h > 0 && static_cast<bool>(render); }
};

struct Options {
    fs::path songs = "data/songs";
    fs::path ui = "assets/ui/default";
    fs::path game; // optional; only needed for original per-song Song.pak art
    std::string language = "zh";
    std::string play;
    std::string startSong;
    bool list = false;
    bool startSelect = false;
    bool autoLaunch = false;
    bool menuAutoQuit = false;
    std::string optionShot;
    std::string menuShotScreen;
    std::string menuShotPath;
    bool menuMouseProvided = false;
    int menuMouseX = 0;
    int menuMouseY = 0;
    bool menuMouseDown = false;
    bool menuClick = false;
    int menuTick30 = -1;
    std::string menuSong;
    std::string menuDifficulty;
    std::string renderer = "sdl";
};

struct ButtonLayout {
    sr::ui::Rect rect;
    int frameHeight = 0;
};

// Defaults are the calibrated original coordinates. A UI pack with a
// "screens" section overrides them.
struct ScreenLayout {
    int titleX = 105;
    int titleFrameH = 47;
    int selectedFrame = 1;
    int unselectedMod = 255;
    std::vector<int> titleTops = {46, 93, 169, 216, 295, 371, 447, 523};

    sr::ui::Rect frame{368, 80, 543, 229};
    sr::ui::Rect songCard{376, 87, 528, 216};
    sr::ui::Rect songData{439, 332, 400, 294};
    std::map<std::string, ButtonLayout> buttons;

    ScreenLayout() {
        buttons["back"] = {sr::ui::Rect{248, 588, 168, 46}, 46};
        buttons["next"] = {sr::ui::Rect{863, 588, 168, 46}, 46};
        buttons["play"] = {sr::ui::Rect{550, 647, 180, 50}, 50};
        buttons["exit"] = {sr::ui::Rect{1065, 680, 106, 26}, 26};
    }
};

struct UiTextures {
    Texture titleBack;
    std::vector<Texture> titleItems;
    Texture sselBg;
    Texture sselFrame;
    std::map<std::string, Texture> buttons;
    Texture cursor;
    Texture optionBack;
    Texture optionParts;
    Texture optionMesbox;
    bool optionTexturesRequested = false;
    bool loaded = false;
};

struct SongArt {
    Texture title;
    Texture data;
    std::unique_ptr<sr::HyPack> pak;
    int index = -1;
};

const char* kTitleLabels[8] = {"Game Start", "Data Load", "Album", "Music",
                               "Free Play", "Score", "Option", "Quit"};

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
            (void)value("--reader"); // legacy srselect option; ignored in-process
        } else if (arg == "--language") {
            options.language = value("--language");
        } else if (arg == "--renderer") {
            options.renderer = value("--renderer");
            if (options.renderer != "sdl" && options.renderer != "gl" &&
                options.renderer != "opengl") {
                throw std::runtime_error("unknown renderer: " + options.renderer);
            }
        } else if (arg == "--play") {
            options.play = value("--play");
        } else if (arg == "--start-song") {
            options.startSong = value("--start-song");
        } else if (arg == "--list") {
            options.list = true;
        } else if (arg == "--select") {
            options.startSelect = true;
        } else if (arg == "--auto-launch") {
            options.autoLaunch = true;
        } else if (arg == "--menu-auto-quit") {
            options.menuAutoQuit = true;
        } else if (arg == "--option-shot") {
            options.optionShot = value("--option-shot");
        } else if (arg == "--menu-shot") {
            options.menuShotScreen = value("--menu-shot");
            options.menuShotPath = value("--menu-shot");
            if (options.menuShotScreen != "title" &&
                options.menuShotScreen != "select" &&
                options.menuShotScreen != "option") {
                throw std::runtime_error("--menu-shot expects title, select or option");
            }
        } else if (arg == "--menu-mouse") {
            options.menuMouseProvided = true;
            options.menuMouseX = std::stoi(value("--menu-mouse"));
            options.menuMouseY = std::stoi(value("--menu-mouse"));
        } else if (arg == "--menu-mouse-down") {
            options.menuMouseDown = true;
        } else if (arg == "--menu-click") {
            options.menuClick = true;
        } else if (arg == "--menu-tick") {
            options.menuTick30 = std::stoi(value("--menu-tick"));
        } else if (arg == "--menu-song") {
            options.menuSong = value("--menu-song");
        } else if (arg == "--menu-difficulty") {
            options.menuDifficulty = value("--menu-difficulty");
            if (options.menuDifficulty != "hard" &&
                options.menuDifficulty != "normal" &&
                options.menuDifficulty != "easy") {
                throw std::runtime_error("--menu-difficulty expects hard, normal or easy");
            }
        } else if (arg == "--help") {
            std::cout << "srplayer [menu options]\n"
                         "  --songs <dir>       song package root (default: data/songs)\n"
                         "  --ui <dir>          UI pack (default: assets/ui/default)\n"
                         "  --game <dir>        optional game dir for original Song.pak art\n"
                         "  --language <code>   lyric/title language (default: zh)\n"
                         "  --renderer <sdl|gl> rendering backend (default: sdl)\n"
                         "  --select            start directly in Song Select\n"
                         "  --start-song <id>   start Song Select on a song\n"
                         "  --play <id>         launch one song and exit\n"
                         "  --list              list playable songs and exit\n"
                         "  --auto-launch       auto trigger the launch path (testing)\n"
                         "  --menu-auto-quit    exit after one menu frame (testing)\n"
                         "  --option-shot <bmp> render Option/ConfigMenu once and exit (testing)\n"
                         "  --menu-shot <title|select|option> <bmp> render one menu screen (testing)\n"
                         "  --menu-mouse <x> <y> / --menu-mouse-down / --menu-click / --menu-tick <30hz>\n"
                         "  --menu-song <id> / --menu-difficulty <hard|normal|easy>\n"
                         "  --reader-arg <arg>  extra arg forwarded to the in-process reader\n"
                         "Direct reader mode: srplayer --song <dir> [reader options]\n";
            std::exit(0);
        } else {
            throw std::runtime_error("unknown option: " + arg);
        }
    }
    return options;
}

// Relative pack paths are resolved against the working directory first, then
// against the executable's directory and its ancestors (so double-clicking
// from build/Release still finds assets/ui/default).
fs::path resolveUiDir(const fs::path& ui, const char* argv0) {
    if (fs::exists(ui / "ui.json")) {
        return ui;
    }
    const fs::path exe = fs::path(argv0).parent_path();
    const fs::path bases[] = {exe, exe / "..", exe / "../..", exe / "../../.."};
    for (const auto& base : bases) {
        const fs::path candidate = base / ui;
        if (fs::exists(candidate / "ui.json")) {
            return candidate;
        }
    }
    return ui;
}

std::string menuDifficultyName(int index) {
    switch (index) {
    case 0: return "hard";
    case 1: return "normal";
    default: return "easy";
    }
}

bool difficultyAvailable(const sr::app::SongEntry& song, int index) {
    return index == 0 ? song.hard : index == 1 ? song.normal : song.easy;
}

std::vector<std::string> makeReaderArgs(const sr::app::SongEntry& song,
                                        int difficulty, const Options& options,
                                        const fs::path& uiDir,
                                        const sr::app::UserConfig& config) {
    std::vector<std::string> args;
    args.push_back("--song");
    args.push_back(song.dir.string());
    args.push_back("--difficulty");
    args.push_back(menuDifficultyName(difficulty));
    args.push_back("--language");
    args.push_back(options.language);
    args.push_back("--word");
    args.push_back(sr::app::optionWordArgument(config.wordMode));
    args.push_back("--anime");
    args.push_back(config.anime ? "on" : "off");
    args.push_back("--auto-free");
    args.push_back(config.autoFree ? "1" : "0");
    args.push_back("--quit-on-end");
    if (!uiDir.empty()) {
        args.push_back("--ui");
        args.push_back(uiDir.string());
    }
    return args;
}

std::string displayCommand(const std::vector<std::string>& args) {
    std::string result;
    for (const auto& arg : args) {
        if (!result.empty()) {
            result.push_back(' ');
        }
        if (arg.find_first_of(" \t\"") != std::string::npos) {
            result.push_back('"');
            result += arg;
            result.push_back('"');
        } else {
            result += arg;
        }
    }
    return result;
}

sr::render::Backend textureBackend(const sr::app::AppSession& session) {
    return session.isOpenGl() ? sr::render::Backend::Gl : sr::render::Backend::Sdl;
}

bool loadPng(sr::render::Backend backend, SDL_Renderer* renderer,
             const std::vector<std::uint8_t>& bytes, Texture& out) {
    if (bytes.empty()) {
        return false;
    }
    try {
        sr::render::Texture texture =
            sr::render::Texture::loadFromMemory(backend, renderer, bytes);
        out.w = texture.width();
        out.h = texture.height();
        out.render = std::move(texture);
        return true;
    } catch (...) {
        return false;
    }
}

bool loadPngFile(sr::render::Backend backend, SDL_Renderer* renderer, const fs::path& path,
                 Texture& out) {
    try {
        sr::render::Texture texture = sr::render::Texture::load(backend, renderer, path);
        out.w = texture.width();
        out.h = texture.height();
        out.render = std::move(texture);
        return true;
    } catch (...) {
        return false;
    }
}

bool loadFromPak(sr::render::Backend backend, SDL_Renderer* renderer, const sr::HyPack& pak,
                 const std::string& name, Texture& out) {
    try {
        const sr::HyPackEntry* entry = pak.find(name);
        if (entry == nullptr) {
            return false;
        }
        const std::vector<std::uint8_t> bytes = pak.read(*entry);
        return loadPng(backend, renderer, bytes, out);
    } catch (...) {
        return false;
    }
}

void draw(sr::render::Canvas& canvas, const Texture& texture, int x, int y, int w, int h,
          int srcY = 0, int srcH = 0, int mod = 255, int srcX = 0, int srcW = 0,
          int alphaMod = 255) {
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
    const SDL_Color color{static_cast<Uint8>(mod), static_cast<Uint8>(mod),
                          static_cast<Uint8>(mod), static_cast<Uint8>(alphaMod)};
    canvas.copy(texture.render, &src, dst, color);
}

void drawCenteredText(ImFont* font, float size, const sr::ui::Rect& rect, float top,
                      ImU32 color, const std::string& text) {
    if (text.empty()) {
        return;
    }
    const ImVec2 measured = font->CalcTextSizeA(size, 10000.0f, 0.0f, text.c_str());
    const ImVec2 pos(static_cast<float>(rect.x) + (static_cast<float>(rect.w) - measured.x) * 0.5f,
                     static_cast<float>(rect.y) + top);
    ImGui::GetBackgroundDrawList()->AddText(font, size, pos, color, text.c_str());
}

bool loadUi(sr::app::AppSession& session, const fs::path& uiDir, sr::ui::UiPack& pack,
            UiTextures& ui, ScreenLayout& layout) {
    try {
        pack = sr::ui::loadUiPack(uiDir);
    } catch (const std::exception& e) {
        std::cerr << "srplayer: ui pack: " << e.what() << "\n";
        return false;
    }

    const auto loadSprite = [&](const std::string& name, Texture& out) -> bool {
        const auto it = pack.sprites.find(name);
        if (it == pack.sprites.end()) {
            return false;
        }
        return loadPngFile(textureBackend(session), session.renderer(),
                            pack.root / it->second.file, out);
    };

    if (pack.screens.title.present) {
        const auto& title = pack.screens.title;
        if (title.menuX > 0) {
            layout.titleX = title.menuX;
        }
        if (title.frameHeight > 0) {
            layout.titleFrameH = title.frameHeight;
        }
        layout.selectedFrame = std::max(0, title.selectedFrame);
        layout.unselectedMod = std::clamp(title.unselectedMod, 0, 255);
        if (!title.items.empty()) {
            layout.titleTops.clear();
            ui.titleItems.clear();
            ui.titleItems.reserve(title.items.size());
            for (std::size_t i = 0; i < title.items.size(); ++i) {
                ui.titleItems.emplace_back();
            }
            for (std::size_t i = 0; i < title.items.size(); ++i) {
                layout.titleTops.push_back(title.items[i].y);
                loadSprite(title.items[i].sprite, ui.titleItems[i]);
            }
        }
        if (!title.background.empty()) {
            loadSprite(title.background, ui.titleBack);
        }
    }

    if (pack.screens.select.present) {
        const auto& select = pack.screens.select;
        if (select.frame.w > 0 && select.frame.h > 0) {
            layout.frame = select.frame;
        }
        if (select.songCard.w > 0 && select.songCard.h > 0) {
            layout.songCard = select.songCard;
        }
        if (select.songData.w > 0 && select.songData.h > 0) {
            layout.songData = select.songData;
        }
        if (!select.background.empty()) {
            loadSprite(select.background, ui.sselBg);
        }
        if (!select.frameSprite.empty()) {
            loadSprite(select.frameSprite, ui.sselFrame);
        }
        for (const auto& [name, button] : select.buttons) {
            Texture texture;
            loadSprite(button.sprite, texture);
            if (texture.valid()) {
                ButtonLayout info;
                info.rect.x = button.x;
                info.rect.y = button.y;
                info.rect.w = texture.w;
                info.frameHeight = button.frameHeight > 0 ? button.frameHeight : texture.h;
                info.rect.h = info.frameHeight;
                layout.buttons[name] = info;
            }
            ui.buttons[name] = std::move(texture);
        }
    }

    loadSprite("cursor", ui.cursor);

    // Optional Option / ConfigMenu screen. Packs without screens.option keep
    // working; the menu falls back to a text-only Option view.
    const std::string optionBackground =
        pack.screens.option.present ? pack.screens.option.background : std::string("cfg_back");
    const std::string optionParts =
        pack.screens.option.present ? pack.screens.option.parts : std::string("cfg_parts");
    const std::string optionMesbox =
        pack.screens.option.present ? pack.screens.option.mesbox : std::string("cfg_mesbox");
    loadSprite(optionBackground, ui.optionBack);
    loadSprite(optionParts, ui.optionParts);
    loadSprite(optionMesbox, ui.optionMesbox);
    ui.optionTexturesRequested = !optionBackground.empty() && !optionParts.empty();

    ui.loaded = true;
    return true;
}

void loadSongArt(sr::app::AppSession& session, const Options& options,
                 const std::vector<sr::app::SongEntry>& songs, int index, SongArt& art) {
    if (index == art.index) {
        return;
    }
    art.index = index;
    art.title = Texture{};
    art.data = Texture{};
    art.pak.reset();
    if (index < 0 || index >= static_cast<int>(songs.size()) || options.game.empty()) {
        return;
    }
    const auto& song = songs[index];
    const fs::path pakPath = options.game / "Song" / song.id / "Song.pak";
    if (!fs::exists(pakPath)) {
        return;
    }
    try {
        art.pak = std::make_unique<sr::HyPack>(sr::HyPack::open(pakPath));
        // The retail game's "schinese" selection uses the Song.pak `_cn`
        // card art while metadata/reader packages call that language `zh`.
        const std::string first =
            options.language == "zh" ? std::string("cn") : options.language;
        const char* candidates[6] = {first.c_str(), options.language.c_str(),
                                     "cn", "zh", "en", "ja"};
        for (const char* candidate : candidates) {
            const std::string suffix = std::string("_") + candidate + ".png";
            if (!art.title.valid()) {
                (void)loadFromPak(textureBackend(session), session.renderer(), *art.pak,
                                  "songtitle" + suffix, art.title);
            }
            if (!art.data.valid()) {
                (void)loadFromPak(textureBackend(session), session.renderer(), *art.pak,
                                  "songdata" + suffix, art.data);
            }
        }
    } catch (...) {
        art.pak.reset();
    }
}

} // namespace

int sr::app::runSelectApp(int argc, char** argv, SelectLaunchRequest* launchOut,
                          const SelectResumeState* resume,
                          std::unique_ptr<AppSession>* sessionSlot) {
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

        const fs::path uiDir = resolveUiDir(options.ui, argv[0]);
        sr::app::UserConfig userConfig = sr::app::loadUserConfig();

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
            const auto readerArgs = makeReaderArgs(*it, difficulty, options, uiDir, userConfig);
            std::cout << "launch: " << displayCommand(readerArgs) << std::endl;
            if (launchOut == nullptr) {
                std::cerr << "launcher unavailable\n";
                return 1;
            }
            launchOut->readerArgs = readerArgs;
            launchOut->songId = it->id;
            launchOut->difficulty = difficulty;
            return 0;
        }

        const AppSession::Backend backend =
            options.renderer == "gl" || options.renderer == "opengl"
                ? AppSession::Backend::Gl
                : AppSession::Backend::Sdl;
        std::unique_ptr<AppSession> ownedSession;
        AppSession* session = sessionSlot != nullptr ? sessionSlot->get() : nullptr;
        if (session == nullptr) {
            if (sessionSlot != nullptr) {
                *sessionSlot =
                    std::make_unique<AppSession>(backend, "Symphonic Rain - Free Play");
                session = sessionSlot->get();
            } else {
                ownedSession =
                    std::make_unique<AppSession>(backend, "Symphonic Rain - Free Play");
                session = ownedSession.get();
            }
        } else {
            session->setTitle("Symphonic Rain - Free Play");
        }
        session->setSwapInterval(1);
        session->logScene("menu");
        SDL_Window* window = session->window();
        ImGuiIO& io = ImGui::GetIO();

        sr::ui::UiPack pack;
        UiTextures ui;
        ScreenLayout layout;
        if (!loadUi(*session, uiDir, pack, ui, layout)) {
            std::cerr << "warning: UI pack not loaded (" << uiDir
                      << "); text fallback with default layout\n";
        }
        session->setCursorVisible(!ui.cursor.valid());
        SongArt art;

        enum class Mode { Title, Select, Option };
        Mode mode = options.startSelect ? Mode::Select : Mode::Title;
        if (!options.optionShot.empty()) {
            mode = Mode::Option;
        }
        if (options.menuShotScreen == "title") {
            mode = Mode::Title;
        } else if (options.menuShotScreen == "select") {
            mode = Mode::Select;
        } else if (options.menuShotScreen == "option") {
            mode = Mode::Option;
        }
        const auto modeName = [](Mode m) {
            return m == Mode::Title ? "title" : (m == Mode::Select ? "select" : "option");
        };
        Mode lastLoggedMode = mode;
        session->logEvent(std::string("menu.mode ") + modeName(mode));
        bool simulatedClickPending = options.menuClick;
        const int menuCount = static_cast<int>(layout.titleTops.size());
        int titleIndex = -1;
        int titleKeyIndex = -1;
        int titleActiveIndex = -1;
        bool titlePressed = false;
        int songIndex = 0;
        int difficulty = sr::app::menuDifficultyIndex(userConfig.difficulty);
        const bool explicitDifficulty = !options.menuDifficulty.empty();
        if (explicitDifficulty) {
            difficulty = options.menuDifficulty == "hard" ? 0
                         : options.menuDifficulty == "normal" ? 1
                                                              : 2;
        }
        const auto ensurePlayableDifficulty = [&]() {
            if (explicitDifficulty) {
                return;
            }
            if (!difficultyAvailable(songs[songIndex], difficulty)) {
                if (songs[songIndex].hard) {
                    difficulty = 0;
                } else if (songs[songIndex].normal) {
                    difficulty = 1;
                } else {
                    difficulty = 2;
                }
            }
        };
        if (!options.menuSong.empty()) {
            const auto it = std::find_if(
                songs.begin(), songs.end(), [&](const sr::app::SongEntry& song) {
                    return song.id == options.menuSong ||
                           song.dir.filename().string() == options.menuSong;
                });
            if (it == songs.end()) {
                std::cerr << "menu song not found: " << options.menuSong << "\n";
                return 1;
            }
            songIndex = static_cast<int>(std::distance(songs.begin(), it));
        }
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
        if (resume != nullptr) {
            if (resume->difficulty >= 0) {
                difficulty = std::clamp(resume->difficulty, 0, 2);
            }
            if (!resume->startSong.empty()) {
                const auto it = std::find_if(
                    songs.begin(), songs.end(), [&](const sr::app::SongEntry& song) {
                        return song.id == resume->startSong ||
                               song.dir.filename().string() == resume->startSong;
                    });
                if (it != songs.end()) {
                    songIndex = static_cast<int>(std::distance(songs.begin(), it));
                    mode = Mode::Select;
                }
            }
        }
        std::string status = resume != nullptr ? resume->status : std::string{};
        ensurePlayableDifficulty();
        bool running = true;
        bool launchRequested = false;
        const bool menuShot =
            !options.optionShot.empty() || !options.menuShotPath.empty();
        const std::string menuShotFile =
            !options.optionShot.empty() ? options.optionShot : options.menuShotPath;

        auto launch = [&]() {
            if (!difficultyAvailable(songs[songIndex], difficulty)) {
                status = "difficulty not available";
                return;
            }
            auto readerArgs = makeReaderArgs(songs[songIndex], difficulty, options, uiDir,
                                             userConfig);
            std::cout << "launch: " << displayCommand(readerArgs) << std::endl;
            if (launchOut == nullptr) {
                status = "launcher unavailable";
                return;
            }
            launchOut->readerArgs = std::move(readerArgs);
            launchOut->songId = songs[songIndex].id;
            launchOut->difficulty = difficulty;
            launchRequested = true;
            running = false;
        };

        if (resume != nullptr && !resume->status.empty()) {
            std::cout << "menu: resumed song=" << resume->startSong
                      << " difficulty=" << menuDifficultyName(difficulty)
                      << " status=" << resume->status << std::endl;
        }
        auto activateTitle = [&]() {
            if (titleIndex == 4) {
                mode = Mode::Select;
                art.index = -1;
                status.clear();
                ensurePlayableDifficulty();
            } else if (titleIndex == 6) {
                mode = Mode::Option;
                status.clear();
            } else if (titleIndex == menuCount - 1 && titleIndex == 7) {
                SDL_Event quit;
                quit.type = SDL_QUIT;
                SDL_PushEvent(&quit);
            } else if (titleIndex >= 0 && titleIndex < 8) {
                status = std::string(kTitleLabels[titleIndex]) + ": not implemented";
            }
        };

        if (options.autoLaunch && launchOut != nullptr) {
            launch();
        }
        std::string optionDragSlider;
        const auto persistOptions = [&]() {
            sr::app::syncOptionAudioVolumes(userConfig);
            if (!sr::app::saveUserConfig(userConfig)) {
                status = "cannot save config";
            }
            difficulty = sr::app::menuDifficultyIndex(userConfig.difficulty);
        };
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                session->processEvent(event);
                if (event.type == SDL_QUIT) {
                    running = false;
                }
            }

            if (mode == Mode::Select) {
                loadSongArt(*session, options, songs, songIndex, art);
            }

            session->newImGuiFrame();

            const ImVec2 mouse = options.menuMouseProvided
                                      ? ImVec2(static_cast<float>(options.menuMouseX),
                                               static_cast<float>(options.menuMouseY))
                                      : io.MousePos;
            const bool simulatedClick = simulatedClickPending;
            simulatedClickPending = false;
            const bool mouseDown =
                options.menuMouseDown || simulatedClick ||
                ImGui::IsMouseDown(ImGuiMouseButton_Left);
            const bool clicked = simulatedClick || ImGui::IsMouseClicked(ImGuiMouseButton_Left);
            const bool doubleClicked = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
            const bool singleClicked = clicked && !doubleClicked;
            const auto hover = [&](const sr::ui::Rect& rect) {
                return mouse.x >= rect.x && mouse.x < rect.x + rect.w &&
                       mouse.y >= rect.y && mouse.y < rect.y + rect.h;
            };
            const auto buttonRect = [&](const char* name) -> const sr::ui::Rect* {
                const auto it = layout.buttons.find(name);
                return it == layout.buttons.end() ? nullptr : &it->second.rect;
            };

            if (mode == Mode::Title) {
                // Original Title has no default highlight: unselected items
                // draw frame 0 at full brightness, hover draws frame 1 and
                // mouse-down draws frame 2 (green).
                int hoveredTitle = -1;
                for (int i = 0; i < menuCount; ++i) {
                    const int w = (i < static_cast<int>(ui.titleItems.size()) &&
                                   ui.titleItems[i].valid())
                                      ? ui.titleItems[i].w
                                      : 260;
                    const sr::ui::Rect item{layout.titleX, layout.titleTops[i], w,
                                            layout.titleFrameH};
                    if (hover(item)) {
                        hoveredTitle = i;
                        break;
                    }
                }
                if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
                    titleKeyIndex = (titleKeyIndex <= 0 ? menuCount : titleKeyIndex) - 1;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
                    titleKeyIndex = (titleKeyIndex + 1) % menuCount;
                }
                titleIndex = hoveredTitle >= 0 ? hoveredTitle : titleKeyIndex;
                titleActiveIndex = titleIndex;
                titlePressed = hoveredTitle >= 0 && hoveredTitle == titleIndex &&
                               mouseDown;
                if ((ImGui::IsKeyPressed(ImGuiKey_Enter) ||
                     ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) &&
                    titleIndex >= 0) {
                    activateTitle();
                }
                if (singleClicked && hoveredTitle >= 0) {
                    titleKeyIndex = hoveredTitle;
                    titleIndex = hoveredTitle;
                    activateTitle();
                }
            } else if (mode == Mode::Select) {
                if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) ||
                    ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
                    songIndex = (songIndex + static_cast<int>(songs.size()) - 1) %
                                static_cast<int>(songs.size());
                    ensurePlayableDifficulty();
                }
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) ||
                    ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
                    songIndex = (songIndex + 1) % static_cast<int>(songs.size());
                    ensurePlayableDifficulty();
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
                    const sr::ui::Rect* back = buttonRect("back");
                    const sr::ui::Rect* next = buttonRect("next");
                    const sr::ui::Rect* exit = buttonRect("exit");
                    const sr::ui::Rect* play = buttonRect("play");
                    if (back != nullptr && hover(*back)) {
                        songIndex = (songIndex + static_cast<int>(songs.size()) - 1) %
                                    static_cast<int>(songs.size());
                        ensurePlayableDifficulty();
                    } else if (next != nullptr && hover(*next)) {
                        songIndex = (songIndex + 1) % static_cast<int>(songs.size());
                        ensurePlayableDifficulty();
                    } else if (exit != nullptr && hover(*exit)) {
                        mode = Mode::Title;
                        status.clear();
                    } else if ((play != nullptr && hover(*play)) ||
                               (doubleClicked && hover(layout.frame))) {
                        launch();
                    }
                }
            } else {
                // Option / ConfigMenu. The original form is mouse-driven.
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    mode = Mode::Title;
                    optionDragSlider.clear();
                }
                // Finish/release slider drag.
                if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    optionDragSlider.clear();
                }
                // Buttons (single click activates).
                for (const auto& button : sr::app::optionButtons()) {
                    const sr::ui::Rect rect{button.x, button.y, 95, 39};
                    if (clicked && hover(rect)) {
                        if (std::string(button.id) == "back") {
                            persistOptions();
                            mode = Mode::Title;
                            optionDragSlider.clear();
                        } else if (sr::app::optionButtonPressed(userConfig, button.id)) {
                            persistOptions();
                        }
                        break;
                    }
                }
                // Slider arrows and track/knob dragging.
                for (const auto& slider : sr::app::optionSliders()) {
                    const int arrowY = slider.trackY - 6;
                    const sr::ui::Rect leftArrow{slider.trackX - 16, arrowY, 14, 15};
                    const sr::ui::Rect rightArrow{slider.trackX + 179, arrowY, 14, 15};
                    if (clicked && hover(leftArrow)) {
                        if (sr::app::optionSliderNudged(userConfig, slider.id, -1)) {
                            persistOptions();
                        }
                        break;
                    }
                    if (clicked && hover(rightArrow)) {
                        if (sr::app::optionSliderNudged(userConfig, slider.id, 1)) {
                            persistOptions();
                        }
                        break;
                    }
                    const sr::ui::Rect track{slider.trackX, slider.trackY - 9, 180, 22};
                    if (clicked && hover(track)) {
                        optionDragSlider = slider.id;
                    }
                    if (optionDragSlider == slider.id &&
                        ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                        const int value =
                            sr::app::optionSliderValueFromX(slider, static_cast<int>(mouse.x));
                        if (value != sr::app::optionSliderValue(userConfig, slider)) {
                            sr::app::setOptionSliderValue(userConfig, slider, value);
                            persistOptions();
                        }
                    }
                }
            }

            if (mode != lastLoggedMode) {
                lastLoggedMode = mode;
                session->logEvent(std::string("menu.mode ") + modeName(mode));
            }
            session->beginFrame(SDL_Color{8, 10, 16, 255});
            sr::render::Canvas& canvas = session->canvas();

            if (mode == Mode::Title) {
                draw(canvas, ui.titleBack, 0, 0, kCanvasW, kCanvasH);
                for (int i = 0; i < menuCount; ++i) {
                    const int y = layout.titleTops[i];
                    const bool selected = (i == titleActiveIndex);
                    if (i < static_cast<int>(ui.titleItems.size()) &&
                        ui.titleItems[i].valid()) {
                        const Texture& texture = ui.titleItems[i];
                        int frameH = layout.titleFrameH;
                        const int frames = frameH > 0 ? texture.h / frameH : 1;
                        int frame = menuButtonFrame(frames, sr::app::kTitleButtonFrameSpec,
                                                    selected, selected && titlePressed,
                                                    false, 0);
                        int srcY = frame * frameH;
                        if (frameH <= 0 || srcY + frameH > texture.h) {
                            frameH = texture.h;
                            srcY = 0;
                        }
                        draw(canvas, texture, layout.titleX, y, texture.w, frameH,
                             srcY, frameH, selected ? 255 : layout.unselectedMod);
                    } else if (i < 8) {
                        ImGui::GetBackgroundDrawList()->AddText(
                            io.FontDefault, 30.0f,
                            ImVec2(static_cast<float>(layout.titleX),
                                   static_cast<float>(y + 8)),
                            selected ? IM_COL32(255, 255, 255, 255)
                                     : IM_COL32(176, 182, 196, 255),
                            kTitleLabels[i]);
                    }
                }
            } else if (mode == Mode::Select) {
                draw(canvas, ui.sselBg, 0, 0, kCanvasW, kCanvasH);
                if (art.title.valid()) {
                    draw(canvas, art.title, layout.songCard.x, layout.songCard.y,
                         layout.songCard.w, layout.songCard.h);
                } else {
                    drawCenteredText(io.FontDefault, 34.0f, layout.songCard,
                                     layout.songCard.h * 0.42f,
                                     IM_COL32(40, 40, 48, 255),
                                     songs[songIndex].title);
                }
                if (ui.sselFrame.valid()) {
                    draw(canvas, ui.sselFrame, layout.frame.x, layout.frame.y,
                         layout.frame.w, layout.frame.h);
                }
                if (art.data.valid()) {
                    draw(canvas, art.data, layout.songData.x, layout.songData.y,
                         layout.songData.w, layout.songData.h);
                } else {
                    drawCenteredText(io.FontDefault, 26.0f, layout.songData, 54.0f,
                                     IM_COL32(40, 40, 48, 255), songs[songIndex].title);
                    drawCenteredText(io.FontDefault, 20.0f, layout.songData, 96.0f,
                                     IM_COL32(70, 72, 84, 255), songs[songIndex].artist);
                }
                const std::uint64_t uiTick =
                    options.menuTick30 >= 0
                        ? static_cast<std::uint64_t>(options.menuTick30)
                        : sr::app::menuUiTick30(static_cast<int>(SDL_GetTicks()));
                for (const auto& [name, info] : layout.buttons) {
                    const auto texture = ui.buttons.find(name);
                    if (texture == ui.buttons.end()) {
                        continue;
                    }
                    const int frameH = info.frameHeight > 0 ? info.frameHeight : info.rect.h;
                    const int frames = frameH > 0 ? texture->second.h / frameH : 1;
                    const bool hovered = hover(info.rect);
                    const bool pressed = hovered && mouseDown;
                    const bool disabled =
                        name == "play" && !difficultyAvailable(songs[songIndex], difficulty);
                    const auto& spec = frames <= 4 ? sr::app::kSongExitFrameSpec
                                                   : sr::app::kSongButtonFrameSpec;
                    const int frame = std::clamp(
                        menuButtonFrame(frames, spec, hovered, pressed, disabled, uiTick),
                        0, std::max(0, frames - 1));
                    draw(canvas, texture->second, info.rect.x, info.rect.y, info.rect.w,
                         frameH, frame * frameH, frameH);
                }

            } else {
                // Option / ConfigMenu: original CfgBack background + shared
                // CfgParts-style atlas (buttons, digits, slider knobs/arrows).
                if (ui.optionBack.valid()) {
                    draw(canvas, ui.optionBack, 0, 0, kCanvasW, kCanvasH);
                }
                // System-window transparency preview: CfgMesBox image blended
                // over the paper with alpha (100 - transparency)/100.
                {
                    const int transparency = std::clamp(userConfig.windowTransparency, 0, 100);
                    const int alpha = static_cast<int>(
                        ((100 - transparency) * 255 + 50) / 100);
                    if (ui.optionMesbox.valid()) {
                        draw(canvas, ui.optionMesbox, 362, 443, 139, 30, 0, 30,
                             255, 0, 139, alpha);
                    } else {
                        const SDL_Rect swatch{362, 443, 139, 30};
                        canvas.fillRect(
                            swatch, SDL_Color{24, 54, 97, static_cast<Uint8>(alpha)});
                    }
                }
                if (ui.optionParts.valid()) {
                    const auto inside = [&](int x, int y, int w, int h) {
                        return mouse.x >= x && mouse.x < x + w &&
                               mouse.y >= y && mouse.y < y + h;
                    };
                    for (const auto& button : sr::app::optionButtons()) {
                        const bool active = sr::app::optionButtonActive(userConfig, button.id);
                        const bool hovered = inside(button.x, button.y, 95, 39);
                        const int row = active ? 2 : (hovered ? 1 : 0);
                        const int srcX = button.col * 96;
                        const int srcY = (button.group * 4 + row) * 40;
                        draw(canvas, ui.optionParts, button.x, button.y, 96, 40,
                             srcY, 40, 255, srcX, 96);
                    }
                    for (const auto& slider : sr::app::optionSliders()) {
                        const int arrowY = slider.trackY - 6;
                        const bool hoverLeft =
                            inside(slider.trackX - 16, arrowY, 14, 15);
                        const bool hoverRight =
                            inside(slider.trackX + 179, arrowY, 14, 15);
                        const int leftRow = hoverLeft ? 1 : 0;
                        const int rightRow = hoverRight ? 1 : 0;
                        draw(canvas, ui.optionParts, slider.trackX - 16, arrowY, 14, 15,
                             160 + leftRow * 16, 15, 255, 517, 14);
                        draw(canvas, ui.optionParts, slider.trackX + 179, arrowY, 14, 15,
                             160 + rightRow * 16, 15, 255, 533, 14);
                        const int value =
                            sr::app::optionSliderValue(userConfig, slider);
                        const int knobX = sr::app::optionSliderKnobX(slider, value);
                        draw(canvas, ui.optionParts, knobX, slider.trackY - 10, 16, 24,
                             160, 24, 255, 497, 16);
                        if (slider.showValue) {
                            const std::string text = std::to_string(value);
                            const int n = static_cast<int>(text.size());
                            int startX = 0;
                            if (slider.rightSide) {
                                startX = 1131 - 13 - 14 * (n - 1);
                            } else if (n <= 3) {
                                startX = 558 - 14 * (n - 1);
                            } else {
                                startX = 530;
                            }
                            for (int i = 0; i < n; ++i) {
                                const int digit = text[i] - '0';
                                draw(canvas, ui.optionParts, startX + i * 14,
                                     slider.trackY - 7, 13, 15, 160 + digit * 18, 15,
                                     255, 480, 13);
                            }
                        }
                    }
                } else {
                    ImGui::GetBackgroundDrawList()->AddText(
                        io.FontDefault, 26.0f, ImVec2(500.0f, 330.0f),
                        IM_COL32(230, 234, 242, 255),
                        "Option (UI pack has no cfg_back/cfg_parts sprites)");
                }
            }

            if (!status.empty()) {
                ImGui::GetBackgroundDrawList()->AddText(
                    io.FontDefault, 20.0f, ImVec2(60.0f, 660.0f),
                    IM_COL32(255, 210, 120, 255), status.c_str());
            }

            if (ui.cursor.valid() &&
                (SDL_GetWindowFlags(window) & SDL_WINDOW_MOUSE_FOCUS) != 0 &&
                !menuShot) {
                // Menu cursor is Cursor.png frame 0 (white note). Original
                // menu captures (neutral/hover/down, Title/Song Select) all
                // show frame 0; frame 1 is not a time-alternating menu cursor.
                const int frameW = std::max(1, ui.cursor.w / 2);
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
                draw(canvas, ui.cursor, cx, cy, frameW, ui.cursor.h, 0, ui.cursor.h, 255,
                     0, frameW);
            }

            ImGui::Render();
            session->flushScene();
            session->renderImGui();
            if (menuShot) {
                session->captureScreenshot(menuShotFile);
                running = false;
            }
            session->present();
            if (options.menuAutoQuit) {
                running = false;
            }
        }

        return launchRequested ? 0 : 0;
    } catch (const std::exception& e) {
        std::cerr << "srplayer: " << e.what() << "\n";
        return 1;
    }
}
