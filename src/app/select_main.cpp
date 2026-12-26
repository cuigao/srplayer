#define SDL_MAIN_HANDLED

#include <SDL.h>
#include <SDL_image.h>

#include "app/app_session.h"
#include "app/config.h"
#include "app/menu_button_state.h"
#include "app/option_state.h"
#include "app/player_api.h"
#include "app/song_catalog.h"
#include "render/canvas.h"
#include "render/texture.h"
#include "render/text_renderer.h"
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
    bool noImgui = false;
    int menuTick30 = -1;
    std::string menuSong;
    std::string menuDifficulty;
    std::string renderer = "sdl";
    std::string scaleFilter = "bilinear";
    bool scaleFilterProvided = false;
    int windowWidth = 0;
    int windowHeight = 0;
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
        } else if (arg == "--scale-filter") {
            options.scaleFilter = value("--scale-filter");
            if (options.scaleFilter != "bilinear" && options.scaleFilter != "fsr1" &&
                options.scaleFilter != "bicubic" && options.scaleFilter != "sharp") {
                throw std::runtime_error("unknown scale filter: " + options.scaleFilter);
            }
            options.scaleFilterProvided = true;
        } else if (arg == "--window-size") {
            const std::string size = value("--window-size");
            const std::size_t sep = size.find_first_of("xX");
            if (sep == std::string::npos) {
                throw std::runtime_error("--window-size expects <W>x<H>");
            }
            const int width = std::stoi(size.substr(0, sep));
            const int height = std::stoi(size.substr(sep + 1));
            if (width <= 0 || height <= 0) {
                throw std::runtime_error("--window-size expects positive dimensions");
            }
            options.windowWidth = width;
            options.windowHeight = height;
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
        } else if (arg == "--no-imgui") {
            options.noImgui = true;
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
                         "  --language <code>   lyric/title language (default: zh)\n"
                         "  --renderer <sdl|gl> rendering backend (default: sdl)\n"
                         "  --scale-filter <bilinear|sharp|fsr1|bicubic>  GL upscale filter (default: bilinear)\n"
                         "  --window-size <W>x<H>  override initial window/backbuffer size (testing)\n"
                         "  --select            start directly in Song Select\n"
                         "  --start-song <id>   start Song Select on a song\n"
                         "  --play <id>         launch one song and exit\n"
                         "  --list              list playable songs and exit\n"
                         "  --auto-launch       auto trigger the launch path (testing)\n"
                         "  --menu-auto-quit    exit after one menu frame (testing)\n"
                         "  --option-shot <bmp> render Option/ConfigMenu once and exit (testing)\n"
                         "  --menu-shot <title|select|option> <bmp> render one menu screen (testing)\n"
                         "  --no-imgui         disable ImGui debug/trainer panels\n"
                         "  --menu-mouse <x> <y> / --menu-mouse-down / --menu-click / --menu-tick <30hz>\n"
                         "  --menu-song <id> / --menu-difficulty <hard|normal|easy>\n"
                         "  --trainer-arg <arg>  extra arg forwarded to the in-process trainer\n"
                         "  --reader-arg <arg>   legacy alias for --trainer-arg\n"
                         "Direct trainer mode: srplayer --song <dir> [trainer options]\n";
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
    args.push_back("--play");
    args.push_back("--quit-on-end");
    if (options.noImgui) {
        args.push_back("--no-imgui");
    }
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

fs::path uiSpritePath(const sr::ui::UiPack& pack, const char* name) {
    const auto it = pack.sprites.find(name);
    if (it == pack.sprites.end() || it->second.file.empty()) {
        return {};
    }
    return pack.root / it->second.file;
}

sr::render::Backend textureBackend(const sr::app::AppSession& session) {
    return session.isOpenGl() ? sr::render::Backend::Gl : sr::render::Backend::Sdl;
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

void drawCenteredText(sr::app::AppSession& session, sr::render::Canvas& canvas,
                      int size, const sr::ui::Rect& rect, int top, SDL_Color color,
                      const std::string& text) {
    if (text.empty()) {
        return;
    }
    session.text().drawCentered(canvas, text, size, color,
                                SDL_Rect{rect.x, rect.y, rect.w, rect.h}, top);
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

void loadSongArt(sr::app::AppSession& session,
                 const std::vector<sr::app::SongEntry>& songs, int index, SongArt& art) {
    if (index == art.index) {
        return;
    }
    art.index = index;
    art.title = Texture{};
    art.data = Texture{};
    if (index < 0 || index >= static_cast<int>(songs.size())) {
        return;
    }
    const auto& song = songs[index];
    const auto loadArt = [&](const std::string& relative, Texture& out) {
        if (relative.empty() || !fs::exists(song.dir / relative)) {
            return;
        }
        (void)loadPngFile(textureBackend(session), session.renderer(),
                          song.dir / relative, out);
    };
    loadArt(song.menuTitle, art.title);
    loadArt(song.menuData, art.data);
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
            int difficulty = sr::app::menuDifficultyIndex(userConfig.difficulty);
            if (!options.menuDifficulty.empty()) {
                difficulty = options.menuDifficulty == "hard" ? 0
                             : options.menuDifficulty == "normal" ? 1
                                                                  : 2;
            }
            if (!difficultyAvailable(*it, difficulty)) {
                if (it->hard) {
                    difficulty = 0;
                } else if (it->normal) {
                    difficulty = 1;
                } else {
                    difficulty = 2;
                }
            }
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
                *sessionSlot = std::make_unique<AppSession>(
                    backend, "Symphonic Rain - Free Play", options.windowWidth,
                    options.windowHeight);
                session = sessionSlot->get();
            } else {
                ownedSession = std::make_unique<AppSession>(
                    backend, "Symphonic Rain - Free Play", options.windowWidth,
                    options.windowHeight);
                session = ownedSession.get();
            }
        } else {
            session->setTitle("Symphonic Rain - Free Play");
        }
        session->setSwapInterval(1);
        if (options.scaleFilterProvided && session != nullptr) {
            session->setScaleFilter(options.scaleFilter == "fsr1"
                                        ? sr::render::ScaleFilter::Fsr1
                                    : options.scaleFilter == "bicubic"
                                        ? sr::render::ScaleFilter::Bicubic
                                    : options.scaleFilter == "sharp"
                                        ? sr::render::ScaleFilter::Sharp
                                        : sr::render::ScaleFilter::Bilinear);
        }
        session->logScene("menu");
        session->setImGuiAllowed(!options.noImgui);
        SDL_Window* window = session->window();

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
        sr::app::TitleFocusState titleFocus;
        sr::app::TitlePressState titlePress;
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
        if (!menuShot && session != nullptr) {
            session->setWindowMode(userConfig.windowMode);
        }

        // Standard Free Play menu transitions measured from the retail
        // captures (30Hz update ticks):
        //   Title -> Song Select : fade to Wait card 32, black 4, Windmill 32
        //   Song Select -> Title : fade 16, black 3, Windmill 16 (2x progress)
        //   Song Select -> Trainer: fade 32, black 19, then Trainer Swirl 32
        struct MenuLoadingTiming {
            int fadeTicks = 32;
            int blackTicks = 4;
            int maskTicks = 32;
        };
        constexpr MenuLoadingTiming kTitleToSelect{32, 4, 32};
        constexpr MenuLoadingTiming kSelectToTitle{16, 3, 16};
        constexpr MenuLoadingTiming kSelectToReader{32, 19, 32};
        enum class MenuAction { None, GotoSelect, GotoTitle, LaunchReader };
        enum class MenuLoadingPhase { None, FadeToLoading, Black, MaskReveal };
        struct MenuTransitionState {
            MenuLoadingPhase phase = MenuLoadingPhase::None;
            MenuAction action = MenuAction::None;
            MenuLoadingTiming timing;
            std::uint64_t startMs = 0;
            int rawTicks = 0;
            int loggedRawTick = -1;
        };
        const auto menuActionName = [](MenuAction action) {
            switch (action) {
            case MenuAction::GotoSelect: return "title_to_select";
            case MenuAction::GotoTitle: return "select_to_title";
            case MenuAction::LaunchReader: return "select_to_reader";
            default: return "none";
            }
        };
        const fs::path loadingCardPath = uiSpritePath(pack, "now_loading");
        const fs::path windmillMaskPath = uiSpritePath(pack, "fade_windmill");
        const bool menuTransitionsEnabled =
            !menuShot && !options.menuAutoQuit && options.menuTick30 < 0 &&
            session != nullptr && !loadingCardPath.empty() &&
            !windmillMaskPath.empty();
        MenuTransitionState transition;

        std::vector<std::string> queuedReaderArgs;
        std::string queuedSongId;
        int queuedDifficulty = -1;
        const auto prepareLaunch = [&]() -> bool {
            if (!difficultyAvailable(songs[songIndex], difficulty)) {
                status = "difficulty not available";
                return false;
            }
            auto readerArgs = makeReaderArgs(songs[songIndex], difficulty, options,
                                             uiDir, userConfig);
            std::cout << "launch: " << displayCommand(readerArgs) << std::endl;
            if (launchOut == nullptr) {
                status = "launcher unavailable";
                return false;
            }
            queuedReaderArgs = std::move(readerArgs);
            queuedSongId = songs[songIndex].id;
            queuedDifficulty = difficulty;
            return true;
        };
        const auto commitLaunch = [&]() {
            if (launchOut == nullptr || queuedReaderArgs.empty()) {
                return;
            }
            launchOut->readerArgs = std::move(queuedReaderArgs);
            launchOut->songId = std::move(queuedSongId);
            launchOut->difficulty = queuedDifficulty;
            queuedReaderArgs.clear();
            launchRequested = true;
            running = false;
        };
        const auto launch = [&]() {
            if (prepareLaunch()) {
                commitLaunch();
            }
        };
        const auto startMenuTransition = [&](MenuAction action,
                                             const MenuLoadingTiming& timing) -> bool {
            if (!menuTransitionsEnabled || session == nullptr) {
                return false;
            }
            if (!session->beginLoadingOverlay(loadingCardPath)) {
                return false;
            }
            transition = MenuTransitionState{};
            transition.phase = MenuLoadingPhase::FadeToLoading;
            transition.action = action;
            transition.timing = timing;
            transition.startMs = SDL_GetTicks64();
            transition.loggedRawTick = 0;
            session->logEvent(std::string("loading.start ") +
                              menuActionName(action) + " fade=" +
                              std::to_string(timing.fadeTicks) + " black=" +
                              std::to_string(timing.blackTicks) + " reveal=" +
                              std::to_string(timing.maskTicks));
            return true;
        };
        const auto requestMenuLaunch = [&]() {
            if (!menuTransitionsEnabled) {
                launch();
                return;
            }
            if (!prepareLaunch()) {
                return;
            }
            if (!startMenuTransition(MenuAction::LaunchReader, kSelectToReader)) {
                commitLaunch();
            }
        };

        if (resume != nullptr && !resume->status.empty()) {
            std::cout << "menu: resumed song=" << resume->startSong
                      << " difficulty=" << menuDifficultyName(difficulty)
                      << " status=" << resume->status << std::endl;
        }
        auto activateTitle = [&](int titleIndex) {
            titlePress.cancel();
            if (titleIndex == 4) {
                if (startMenuTransition(MenuAction::GotoSelect, kTitleToSelect)) {
                    return;
                }
                mode = Mode::Select;
                titleFocus.reset();
                art.index = -1;
                status.clear();
                ensurePlayableDifficulty();
            } else if (titleIndex == 6) {
                mode = Mode::Option;
                titleFocus.reset();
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
            if (!menuShot && session != nullptr) {
                session->setWindowMode(userConfig.windowMode);
            }
        };
        bool inputMouseDown = false;
        Uint64 lastClickTicks = 0;
        int lastClickX = 0;
        int lastClickY = 0;
        const auto toLogicalMouse = [&](int wx, int wy) {
            int ww = kCanvasW;
            int wh = kCanvasH;
            SDL_GetWindowSize(window, &ww, &wh);
            if (ww <= 0 || wh <= 0) {
                return std::pair<int, int>{wx, wy};
            }
            return std::pair<int, int>{
                static_cast<int>(static_cast<long long>(wx) * kCanvasW / ww),
                static_cast<int>(static_cast<long long>(wy) * kCanvasH / wh)};
        };
        const auto advanceMenuTransition = [&](std::uint64_t nowMs) {
            if (transition.phase == MenuLoadingPhase::None) {
                return;
            }
            const std::uint64_t elapsed =
                nowMs >= transition.startMs ? nowMs - transition.startMs : 0;
            const int rawTicks = static_cast<int>(elapsed * 30u / 1000u);
            if (transition.phase == MenuLoadingPhase::FadeToLoading ||
                transition.phase == MenuLoadingPhase::Black) {
                transition.rawTicks = rawTicks;
                if (rawTicks != transition.loggedRawTick) {
                    transition.loggedRawTick = rawTicks;
                    session->logEvent(std::string("loading.tick ") +
                                      menuActionName(transition.action) + " " +
                                      std::to_string(rawTicks));
                }
            }
            if (transition.phase == MenuLoadingPhase::FadeToLoading &&
                rawTicks > transition.timing.fadeTicks) {
                transition.phase = MenuLoadingPhase::Black;
                session->clearLoadingOverlay();
                session->logEvent(std::string("loading.phase ") +
                                  menuActionName(transition.action) + " black");
            }
            if (transition.phase == MenuLoadingPhase::Black &&
                rawTicks >= transition.timing.fadeTicks +
                                 transition.timing.blackTicks + 1) {
                const MenuAction action = transition.action;
                if (action == MenuAction::GotoSelect ||
                    action == MenuAction::GotoTitle) {
                    if (action == MenuAction::GotoSelect) {
                        mode = Mode::Select;
                        titleFocus.reset();
                        art.index = -1;
                        status.clear();
                        ensurePlayableDifficulty();
                    } else {
                        mode = Mode::Title;
                        titleFocus.reset();
                        status.clear();
                    }
                    session->clearLoadingOverlay();
                    session->beginMaskTransition(windmillMaskPath, true, nullptr,
                                                 transition.timing.maskTicks);
                    transition.phase = MenuLoadingPhase::MaskReveal;
                    session->logEvent(std::string("loading.phase ") +
                                      menuActionName(action) + " reveal");
                } else if (action == MenuAction::LaunchReader) {
                    session->logEvent("loading.phase select_to_reader launch");
                    session->logEvent("loading.end select_to_reader");
                    commitLaunch();
                }
            }
        };
        while (running) {
            bool keyUp = false;
            bool keyDown = false;
            bool keyLeft = false;
            bool keyRight = false;
            bool keyEnter = false;
            bool keyEscape = false;
            bool keyH = false;
            bool keyN = false;
            bool keyE = false;
            bool clickedEvent = false;
            bool doubleClickedEvent = false;
            bool mousePressedEvent = false;
            bool mouseReleasedEvent = false;
            bool pressCancelled = false;
            bool mouseActivity = false;
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT) {
                    running = false;
                } else if (event.type == SDL_MOUSEMOTION) {
                    mouseActivity = true;
                } else if (event.type == SDL_MOUSEBUTTONDOWN &&
                           event.button.button == SDL_BUTTON_LEFT) {
                    const auto [lx, ly] = toLogicalMouse(event.button.x, event.button.y);
                    mouseActivity = true;
                    inputMouseDown = true;
                    clickedEvent = true;
                    mousePressedEvent = true;
                    const Uint64 now = SDL_GetTicks64();
                    if (lastClickTicks != 0 && now - lastClickTicks <= 400 &&
                        std::abs(lx - lastClickX) <= 4 && std::abs(ly - lastClickY) <= 4) {
                        doubleClickedEvent = true;
                    }
                    lastClickTicks = now;
                    lastClickX = lx;
                    lastClickY = ly;
                } else if (event.type == SDL_MOUSEBUTTONUP &&
                           event.button.button == SDL_BUTTON_LEFT) {
                    inputMouseDown = false;
                    mouseReleasedEvent = true;
                } else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
                    switch (event.key.keysym.sym) {
                    case SDLK_UP: keyUp = true; break;
                    case SDLK_DOWN: keyDown = true; break;
                    case SDLK_LEFT: keyLeft = true; break;
                    case SDLK_RIGHT: keyRight = true; break;
                    case SDLK_RETURN:
                    case SDLK_KP_ENTER: keyEnter = true; break;
                    case SDLK_ESCAPE: keyEscape = true; break;
                    case SDLK_h: keyH = true; break;
                    case SDLK_n: keyN = true; break;
                    case SDLK_e: keyE = true; break;
                    default: break;
                    }
                } else if (event.type == SDL_WINDOWEVENT &&
                           event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    inputMouseDown = false;
                    pressCancelled = true;
                }
            }

            if (mode == Mode::Select) {
                loadSongArt(*session, songs, songIndex, art);
            }
            const std::uint64_t loopNowMs = SDL_GetTicks64();
            advanceMenuTransition(loopNowMs);
            if (session != nullptr) {
                session->updateMaskTransition(loopNowMs);
            }
            if (transition.phase == MenuLoadingPhase::MaskReveal &&
                session != nullptr && !session->maskTransitionActive()) {
                session->logEvent(std::string("loading.end ") +
                                  menuActionName(transition.action));
                transition = MenuTransitionState{};
            }
            const bool transitionLocked =
                transition.phase != MenuLoadingPhase::None ||
                (session != nullptr && session->maskTransitionActive());

            const bool simulatedClick = simulatedClickPending;
            simulatedClickPending = false;
            int mouseX = options.menuMouseProvided ? options.menuMouseX : 0;
            int mouseY = options.menuMouseProvided ? options.menuMouseY : 0;
            if (!options.menuMouseProvided) {
                int wx = 0;
                int wy = 0;
                SDL_GetMouseState(&wx, &wy);
                const auto [lx, ly] = toLogicalMouse(wx, wy);
                mouseX = lx;
                mouseY = ly;
            }
            const bool mouseDown =
                options.menuMouseDown || simulatedClick || inputMouseDown;
            const bool clicked = simulatedClick || clickedEvent;
            const bool doubleClicked = doubleClickedEvent && !simulatedClick;
            const auto hover = [&](const sr::ui::Rect& rect) {
                return mouseX >= rect.x && mouseX < rect.x + rect.w &&
                       mouseY >= rect.y && mouseY < rect.y + rect.h;
            };
            const auto buttonRect = [&](const char* name) -> const sr::ui::Rect* {
                const auto it = layout.buttons.find(name);
                return it == layout.buttons.end() ? nullptr : &it->second.rect;
            };

            if (!transitionLocked && mode == Mode::Title) {
                // Original Title has no default highlight: unselected items
                // draw frame 0 at full brightness, hover draws frame 1 and
                // mouse-down draws frame 2 (green).
                if (mouseActivity) {
                    titleFocus.onMouseActivity();
                }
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
                if (keyUp) {
                    titleFocus.onKeyUp(menuCount);
                }
                if (keyDown) {
                    titleFocus.onKeyDown(menuCount);
                }
                titleFocus.update(hoveredTitle);
                // Retail Title buttons turn green on left mouse down, remain
                // green for the entire hold (even if the cursor leaves), and
                // trigger their action only when released on the same item.
                // --menu-mouse-down holds the synthetic pressed state without
                // firing; --menu-click completes press+release on this frame
                // to keep deterministic one-frame menu-shot hooks unchanged.
                if (options.menuMouseDown && !titlePress.isPressed()) {
                    titlePress.press(hoveredTitle);
                }
                if (mousePressedEvent) {
                    titlePress.press(hoveredTitle);
                }
                if (pressCancelled) {
                    titlePress.cancel();
                }
                if (keyEnter && titleFocus.activeIndex >= 0) {
                    activateTitle(titleFocus.activeIndex);
                }
                if (simulatedClick) {
                    if (hoveredTitle >= 0) {
                        titleFocus.activeIndex = hoveredTitle;
                        titlePress.press(hoveredTitle);
                        const int action = titlePress.release(hoveredTitle);
                        if (action >= 0) {
                            activateTitle(action);
                        }
                    }
                } else if (mouseReleasedEvent) {
                    const int action = titlePress.release(hoveredTitle);
                    if (action >= 0) {
                        activateTitle(action);
                    }
                }
            } else if (!transitionLocked && mode == Mode::Select) {
                if (keyUp ||
                    keyLeft) {
                    songIndex = (songIndex + static_cast<int>(songs.size()) - 1) %
                                static_cast<int>(songs.size());
                    ensurePlayableDifficulty();
                }
                if (keyDown ||
                    keyRight) {
                    songIndex = (songIndex + 1) % static_cast<int>(songs.size());
                    ensurePlayableDifficulty();
                }
                if (keyEscape) {
                    if (!startMenuTransition(MenuAction::GotoTitle,
                                             kSelectToTitle)) {
                        mode = Mode::Title;
                        titleFocus.reset();
                        status.clear();
                    }
                }
                if (keyEnter) {
                    requestMenuLaunch();
                }
                if (keyH) {
                    difficulty = 0;
                }
                if (keyN) {
                    difficulty = 1;
                }
                if (keyE) {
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
                        if (!startMenuTransition(MenuAction::GotoTitle,
                                                 kSelectToTitle)) {
                            mode = Mode::Title;
                            titleFocus.reset();
                            status.clear();
                        }
                    } else if ((play != nullptr && hover(*play)) ||
                               (doubleClicked && hover(layout.frame))) {
                        requestMenuLaunch();
                    }
                }
            } else if (!transitionLocked) {
                // Option / ConfigMenu. The original form is mouse-driven.
                if (keyEscape) {
                    mode = Mode::Title;
                    titleFocus.reset();
                    optionDragSlider.clear();
                }
                // Finish/release slider drag.
                if (!mouseDown) {
                    optionDragSlider.clear();
                }
                // Buttons (single click activates).
                for (const auto& button : sr::app::optionButtons()) {
                    const sr::ui::Rect rect{button.x, button.y, 95, 39};
                    if (clicked && hover(rect)) {
                        if (std::string(button.id) == "back") {
                            persistOptions();
                            mode = Mode::Title;
                            titleFocus.reset();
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
                        mouseDown) {
                        const int value =
                            sr::app::optionSliderValueFromX(slider, mouseX);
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
            const SDL_Color clearColor =
                transition.phase == MenuLoadingPhase::Black
                    ? SDL_Color{0, 0, 0, 255}
                    : SDL_Color{8, 10, 16, 255};
            session->beginFrame(clearColor);
            sr::render::Canvas& canvas = session->canvas();

            if (mode == Mode::Title) {
                draw(canvas, ui.titleBack, 0, 0, kCanvasW, kCanvasH);
                const int titleVisualIndex = titlePress.visualIndex(titleFocus.activeIndex);
                for (int i = 0; i < menuCount; ++i) {
                    const int y = layout.titleTops[i];
                    const bool selected = (i == titleVisualIndex);
                    const bool pressed = titlePress.pressedForVisual(i);
                    if (i < static_cast<int>(ui.titleItems.size()) &&
                        ui.titleItems[i].valid()) {
                        const Texture& texture = ui.titleItems[i];
                        int frameH = layout.titleFrameH;
                        const int frames = frameH > 0 ? texture.h / frameH : 1;
                        int frame = menuButtonFrame(frames, sr::app::kTitleButtonFrameSpec,
                                                    selected, pressed,
                                                    false, 0);
                        int srcY = frame * frameH;
                        if (frameH <= 0 || srcY + frameH > texture.h) {
                            frameH = texture.h;
                            srcY = 0;
                        }
                        draw(canvas, texture, layout.titleX, y, texture.w, frameH,
                             srcY, frameH, selected ? 255 : layout.unselectedMod);
                    } else if (i < 8) {
                        session->text().draw(
                            canvas, kTitleLabels[i], 30,
                            selected ? SDL_Color{255, 255, 255, 255}
                                     : SDL_Color{176, 182, 196, 255},
                            layout.titleX, y + 8);
                    }
                }
            } else if (mode == Mode::Select) {
                draw(canvas, ui.sselBg, 0, 0, kCanvasW, kCanvasH);
                if (art.title.valid()) {
                    draw(canvas, art.title, layout.songCard.x, layout.songCard.y,
                         layout.songCard.w, layout.songCard.h);
                } else {
                    drawCenteredText(*session, canvas, 34, layout.songCard,
                                     static_cast<int>(layout.songCard.h * 0.42f),
                                     SDL_Color{40, 40, 48, 255},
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
                    drawCenteredText(*session, canvas, 26, layout.songData, 54,
                                     SDL_Color{40, 40, 48, 255}, songs[songIndex].title);
                    drawCenteredText(*session, canvas, 20, layout.songData, 96,
                                     SDL_Color{70, 72, 84, 255}, songs[songIndex].artist);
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
                        return mouseX >= x && mouseX < x + w &&
                               mouseY >= y && mouseY < y + h;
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
                    session->text().draw(
                        canvas, "Option (UI pack has no cfg_back/cfg_parts sprites)",
                        26, SDL_Color{230, 234, 242, 255}, 500, 330);
                }
            }

            if (!status.empty()) {
                session->text().draw(canvas, status, 20,
                                     SDL_Color{255, 210, 120, 255}, 60, 660);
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

            if (transition.phase == MenuLoadingPhase::Black) {
                canvas.fillRect(SDL_Rect{0, 0, kCanvasW, kCanvasH},
                                SDL_Color{0, 0, 0, 255});
            } else if (transition.phase == MenuLoadingPhase::FadeToLoading &&
                       session != nullptr) {
                const int progress =
                    std::min(transition.rawTicks, transition.timing.fadeTicks);
                session->drawLoadingOverlay(canvas, progress,
                                            transition.timing.fadeTicks);
            }

            if (!menuShot && session != nullptr) {
                // Continue a Reader-return or menu Windmill fade; it reveals
                // the target screen over the captured/black old frame.
                session->drawMaskTransition(canvas);
            }

            session->flushScene();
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
