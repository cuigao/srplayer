#pragma once

#include "core/json.h"

#include <array>
#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace sr::ui {

inline constexpr int kCanvasWidth = 1280;
inline constexpr int kCanvasHeight = 720;

struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

struct Point {
    int x = 0;
    int y = 0;
};

struct Sprite {
    std::string name;
    std::string file;
    int cellW = 0;
    int cellH = 0;
    int cols = 1;
    int rows = 1;
    bool hasGrid = false;
};

// Optional "screens" section: Title / Song Select chrome shared by every pack.
// A pack without this section is a gameplay-only pack (backward compatible).
struct TitleMenuItem {
    std::string sprite;
    int y = 0;
};

struct TitleScreen {
    bool present = false;
    std::string background;
    int menuX = 0;
    int frameHeight = 0;
    int selectedFrame = 1;
    int unselectedMod = 110;
    std::vector<TitleMenuItem> items;
};

struct ScreenButton {
    std::string sprite;
    int x = 0;
    int y = 0;
    int frameHeight = 0;
};

struct SelectScreen {
    bool present = false;
    std::string background;
    std::string frameSprite;
    Rect frame;
    Rect songCard;
    Rect songData;
    std::map<std::string, ScreenButton> buttons;
};

struct OptionScreen {
    bool present = false;
    std::string background;
    std::string parts;
    std::string mesbox;
};

struct Screens {
    bool present = false;
    TitleScreen title;
    SelectScreen select;
    OptionScreen option;
};

struct UiPack {
    std::filesystem::path root;
    json::Value manifest;
    std::string name;

    int canvasWidth = kCanvasWidth;
    int canvasHeight = kCanvasHeight;

    Rect sheet;
    Rect scoreFrame;
    Rect hitLamp;
    Rect clef;
    Rect wordPanel;
    Rect titlePanel;
    Rect captionPanel;
    Rect continueCount{240, 60, 800, 227};
    Rect continueInfo{232, 240, 816, 426};
    Rect frameTop;
    Rect frameBottom;
    Rect frameLeft;
    Rect frameRight;
    int hitLineX = 0;

    // Set when layout.json was applied on top of ui.json.
    bool neutralLayout = false;
    std::string layoutId;
    std::size_t layoutWidgets = 0;

    std::array<int, 10> noteY{};
    std::array<int, 10> noteSprite{};

    std::vector<Point> scoreDigits;
    std::vector<Point> gaugeBig;
    std::vector<Point> gaugeSmall;

    std::map<std::string, Sprite> sprites;
    Screens screens;

    int hitLampFrames = 3;
    int gaugeBigFrames = 7;
    int gaugeSmallFrames = 2;
    int curtainFrames = 3;

    std::string lyricFont;
    int lyricSize = 18;
    std::string lyricColor = "#FFFFFF";
    std::string autoTint = "#808080";
    std::string activeTint = "#FFFFFF";
};

struct Issue {
    bool error = false;
    std::string message;
};

struct ValidationReport {
    std::vector<Issue> issues;

    bool ok() const;
    std::size_t errorCount() const;
    std::size_t warningCount() const;
};

UiPack loadUiPack(const std::filesystem::path& root);
ValidationReport validateUiPack(const UiPack& pack);
ValidationReport validateUiDirectory(const std::filesystem::path& root);

// Returns {width, height} or {0,0} if the format is unsupported.
Point imageSize(const std::filesystem::path& path);

} // namespace sr::ui
