#include "import/ui_import.h"

#include "core/dfm.h"
#include "core/hypack.h"
#include "core/json.h"
#include "core/layout.h"
#include "import/layout_import.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sr::import {
namespace {

struct TextureSpec {
    const char* logical;
    const char* file;
    int cellW = 0;
    int cellH = 0;
    int cols = 0;
    int rows = 0;
    bool grid = false;
    bool optional = false;
};

constexpr TextureSpec kTextures[] = {
    {"sheet", "SongSheet.png", 0, 0, 0, 0, false, false},
    {"note", "SongNote.png", 41, 99, 5, 2, true, false},
    {"hit_lamp", "SongHitLamp.bmp", 0, 0, 0, 0, false, false},
    {"score_frame", "SongScoreFrame.png", 0, 0, 0, 0, false, false},
    {"score_digits", "SongScore.png", 18, 29, 1, 10, true, false},
    {"gauge_big", "SongPopLarge.png", 34, 38, 1, 7, true, false},
    {"gauge_small", "SongPopSmall.png", 15, 17, 1, 2, true, false},
    {"frame_top", "SongFrameTop.png", 0, 0, 0, 0, false, false},
    {"frame_left", "SongFrameLeft.png", 0, 0, 0, 0, false, false},
    {"frame_right", "SongFrameRight.png", 0, 0, 0, 0, false, false},
    {"continue_count", "SongCount.png", 800, 227, 1, 12, true, true},
    {"continue_info", "SongCountYN.png", 0, 0, 0, 0, false, true},
    {"clef", "SongGclef.png", 0, 0, 0, 0, false, false},
    {"curtain", "SongCurtain.png", 1280, 24, 1, 3, true, false},
    {"caption_auto", "SongCapAuto.png", 256, 72, 1, 2, true, false},
    {"caption_demo", "SongCapDemo.png", 256, 72, 1, 2, true, false},
    {"alphabet", "SongAlphabet.png", 41, 35, 10, 3, true, true},
    {"title_back", "TitleBack.png", 0, 0, 0, 0, false, true},
    {"title_start", "TitleStart.png", 0, 0, 0, 0, false, true},
    {"title_load", "TitleLoad.png", 0, 0, 0, 0, false, true},
    {"title_album", "TitleAlbum.png", 0, 0, 0, 0, false, true},
    {"title_music", "TitleMusic.png", 0, 0, 0, 0, false, true},
    {"title_free", "TitleFree.png", 0, 0, 0, 0, false, true},
    {"title_score", "TitleScore.png", 0, 0, 0, 0, false, true},
    {"title_option", "TitleOption.png", 0, 0, 0, 0, false, true},
    {"title_quit", "TitleQuit.png", 0, 0, 0, 0, false, true},
    {"ssel_bg", "SSelBG.png", 0, 0, 0, 0, false, true},
    {"ssel_frame", "SSelFrame.png", 0, 0, 0, 0, false, true},
    {"ssel_btn_back", "SSelBtnBack.png", 0, 0, 0, 0, false, true},
    {"ssel_btn_next", "SSelBtnNext.png", 0, 0, 0, 0, false, true},
    {"ssel_btn_play", "SSelBtnPlay.png", 0, 0, 0, 0, false, true},
    {"ssel_btn_exit", "SSelBtnExit.png", 0, 0, 0, 0, false, true},
    {"cursor", "Cursor.png", 0, 0, 0, 0, false, true},
    {"cfg_back", "CfgBack.png", 0, 0, 0, 0, false, true},
    {"cfg_parts", "CfgParts.png", 0, 0, 0, 0, false, true},
    {"cfg_mesbox", "CfgMesBox.png", 0, 0, 0, 0, false, true},
    {"fade_swirl", "FadeMask07_Swirl.bmp", 0, 0, 0, 0, false, true},
    {"fade_windmill", "FadeMask14_Windmill.bmp", 0, 0, 0, 0, false, true},
    {"now_loading", "Wait.BMP", 0, 0, 0, 0, false, true},
};

json::Value makeRect(int x, int y, int w, int h) {
    json::Value rect = json::Value::makeObject();
    rect["x"] = json::Value::makeNumber(x);
    rect["y"] = json::Value::makeNumber(y);
    rect["w"] = json::Value::makeNumber(w);
    rect["h"] = json::Value::makeNumber(h);
    return rect;
}

json::Value makePoint(int x, int y) {
    json::Value point = json::Value::makeObject();
    point["x"] = json::Value::makeNumber(x);
    point["y"] = json::Value::makeNumber(y);
    return point;
}

json::Value pointArray(const std::vector<std::pair<int, int>>& points) {
    json::Value array = json::Value::makeArray();
    for (const auto& [x, y] : points) {
        array.array.push_back(makePoint(x, y));
    }
    return array;
}

void writeText(const std::filesystem::path& path, const std::string& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("cannot write " + path.string());
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void writeBinary(const std::filesystem::path& path, const std::vector<std::uint8_t>& data) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("cannot write " + path.string());
    }
    if (!data.empty()) {
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
}

json::Value buildSprites(const std::vector<std::pair<const TextureSpec*, std::string>>& found) {
    json::Value sprites = json::Value::makeObject();
    for (const auto& [spec, copiedFile] : found) {
        json::Value sprite = json::Value::makeObject();
        sprite["file"] = json::Value::makeString("textures/" + copiedFile);
        if (spec->grid) {
            json::Value cell = json::Value::makeArray();
            cell.array.push_back(json::Value::makeNumber(spec->cellW));
            cell.array.push_back(json::Value::makeNumber(spec->cellH));
            sprite["cell"] = std::move(cell);
            json::Value grid = json::Value::makeArray();
            grid.array.push_back(json::Value::makeNumber(spec->cols));
            grid.array.push_back(json::Value::makeNumber(spec->rows));
            sprite["grid"] = std::move(grid);
        }
        sprites[spec->logical] = std::move(sprite);
    }
    return sprites;
}

json::Value buildButton(const char* sprite, int x, int y, int frameHeight) {
    json::Value button = json::Value::makeObject();
    button["sprite"] = json::Value::makeString(sprite);
    button["x"] = json::Value::makeNumber(x);
    button["y"] = json::Value::makeNumber(y);
    button["frame_height"] = json::Value::makeNumber(frameHeight);
    return button;
}

json::Value buildScreens() {
    json::Value screens = json::Value::makeObject();

    json::Value title = json::Value::makeObject();
    title["background"] = json::Value::makeString("title_back");
    title["menu_x"] = json::Value::makeNumber(105);
    title["frame_height"] = json::Value::makeNumber(47);
    title["selected_frame"] = json::Value::makeNumber(1);
    title["unselected_mod"] = json::Value::makeNumber(255);
    json::Value items = json::Value::makeArray();
    const char* names[8] = {"title_start", "title_load", "title_album", "title_music",
                            "title_free", "title_score", "title_option", "title_quit"};
    const int ys[8] = {46, 93, 169, 216, 295, 371, 447, 523};
    for (int i = 0; i < 8; ++i) {
        json::Value item = json::Value::makeObject();
        item["sprite"] = json::Value::makeString(names[i]);
        item["y"] = json::Value::makeNumber(ys[i]);
        items.array.push_back(std::move(item));
    }
    title["items"] = std::move(items);
    screens["title"] = std::move(title);

    json::Value select = json::Value::makeObject();
    select["background"] = json::Value::makeString("ssel_bg");
    json::Value frame = json::Value::makeObject();
    frame["sprite"] = json::Value::makeString("ssel_frame");
    frame["x"] = json::Value::makeNumber(368);
    frame["y"] = json::Value::makeNumber(80);
    frame["w"] = json::Value::makeNumber(543);
    frame["h"] = json::Value::makeNumber(229);
    select["frame"] = std::move(frame);
    select["song_card"] = makeRect(376, 87, 528, 216);
    select["song_data"] = makeRect(439, 332, 400, 294);
    json::Value buttons = json::Value::makeObject();
    buttons["back"] = buildButton("ssel_btn_back", 248, 588, 46);
    buttons["next"] = buildButton("ssel_btn_next", 863, 588, 46);
    buttons["play"] = buildButton("ssel_btn_play", 550, 647, 50);
    buttons["exit"] = buildButton("ssel_btn_exit", 1065, 680, 26);
    select["buttons"] = std::move(buttons);
    screens["select"] = std::move(select);

    json::Value option = json::Value::makeObject();
    option["background"] = json::Value::makeString("cfg_back");
    option["parts"] = json::Value::makeString("cfg_parts");
    option["mesbox"] = json::Value::makeString("cfg_mesbox");
    screens["option"] = std::move(option);

    return screens;
}

} // namespace

UiImportResult importUi(const UiImportOptions& options) {
    UiImportResult result;
    const auto gamePakPath = options.gameDir / "Game.pak";
    if (!std::filesystem::exists(gamePakPath)) {
        throw std::runtime_error("Game.pak not found: " + gamePakPath.string());
    }

    const HyPack gamePak = HyPack::open(gamePakPath);
    const auto cnPakPath = options.gameDir / "Game_Cn.pak";
    HyPack cnPak;
    bool hasCn = false;
    if (std::filesystem::exists(cnPakPath)) {
        cnPak = HyPack::open(cnPakPath);
        hasCn = true;
    }

    const auto out = options.outDir;
    std::filesystem::create_directories(out / "textures");
    result.uiDir = out;

    std::vector<std::pair<const TextureSpec*, std::string>> found;
    for (const auto& spec : kTextures) {
        const HyPackEntry* entry = gamePak.find(spec.file);
        const HyPack* source = &gamePak;
        if (entry == nullptr && hasCn) {
            entry = cnPak.find(spec.file);
            source = &cnPak;
        }
        if (entry == nullptr) {
            if (!spec.optional) {
                result.missing.push_back(spec.file);
            }
            continue;
        }

        const auto dot = std::string(spec.file).find_last_of('.');
        const std::string ext = dot == std::string::npos ? std::string{} : std::string(spec.file).substr(dot);
        const std::string copiedFile = std::string(spec.logical) + ext;
        writeBinary(out / "textures" / copiedFile, source->read(*entry));
        found.emplace_back(&spec, copiedFile);
        ++result.textures;
    }

    json::Value manifest = json::Value::makeObject();
    manifest["format"] = json::Value::makeString("sr-ui/1");
    manifest["name"] = json::Value::makeString("original");
    json::Value canvas = json::Value::makeObject();
    canvas["width"] = json::Value::makeNumber(1280);
    canvas["height"] = json::Value::makeNumber(720);
    manifest["canvas"] = std::move(canvas);

    json::Value layout = json::Value::makeObject();
    layout["sheet"] = makeRect(267, 450, 1013, 270);
    layout["score_frame"] = makeRect(0, 450, 267, 270);
    layout["hit_lamp"] = makeRect(392, 450, 39, 45);
    layout["clef"] = makeRect(261, 412, 126, 348);
    layout["word_panel"] = makeRect(64, 375, 1152, 38);
    layout["title_panel"] = makeRect(361, 137, 562, 220);
    layout["caption_panel"] = makeRect(512, 60, 256, 72);
    layout["continue_count"] = makeRect(240, 60, 800, 227);
    layout["continue_info"] = makeRect(232, 240, 816, 426);
    layout["frame_top"] = makeRect(46, 0, 1185, 59);
    layout["frame_bottom"] = makeRect(46, 434, 1185, 16);
    layout["frame_left"] = makeRect(0, 0, 46, 459);
    layout["frame_right"] = makeRect(1231, 0, 49, 459);
    layout["hit_line_x"] = json::Value::makeNumber(124);
    manifest["layout"] = std::move(layout);

    manifest["sprites"] = buildSprites(found);
    manifest["screens"] = buildScreens();

    json::Value noteGeometry = json::Value::makeObject();
    json::Value yByColumn = json::Value::makeArray();
    for (int value : {130, 114, 98, 82, 96, 80, 64, 48, 82, 96}) {
        yByColumn.array.push_back(json::Value::makeNumber(value));
    }
    json::Value spriteByColumn = json::Value::makeArray();
    for (int value : {0, 1, 2, 3, 8, 7, 6, 5, 3, 8}) {
        spriteByColumn.array.push_back(json::Value::makeNumber(value));
    }
    noteGeometry["y_by_column"] = std::move(yByColumn);
    noteGeometry["sprite_by_column"] = std::move(spriteByColumn);
    manifest["note_geometry"] = std::move(noteGeometry);

    json::Value scoreLayout = json::Value::makeObject();
    scoreLayout["digits"] = pointArray({
        {213, 95}, {191, 95}, {169, 95}, {147, 95}, {125, 95},
        {103, 95}, {81, 95}, {59, 95}, {37, 95},
    });
    scoreLayout["gauge_big"] = pointArray({
        {40, 165}, {78, 165}, {116, 165}, {154, 165}, {192, 165},
    });
    scoreLayout["gauge_small"] = pointArray({
        {39, 216}, {58, 216}, {77, 216}, {96, 216}, {115, 216},
        {134, 216}, {153, 216}, {172, 216}, {191, 216}, {210, 216},
    });
    manifest["score_layout"] = std::move(scoreLayout);

    json::Value animations = json::Value::makeObject();
    animations["hit_lamp_frames"] = json::Value::makeNumber(3);
    animations["gauge_big_frames"] = json::Value::makeNumber(7);
    animations["gauge_small_frames"] = json::Value::makeNumber(2);
    animations["curtain_frames"] = json::Value::makeNumber(3);
    manifest["animations"] = std::move(animations);

    json::Value fonts = json::Value::makeObject();
    json::Value lyrics = json::Value::makeObject();
    lyrics["family"] = json::Value::makeString("MS UI Gothic");
    lyrics["size"] = json::Value::makeNumber(18);
    lyrics["color"] = json::Value::makeString("#FFFFFF");
    fonts["lyrics"] = std::move(lyrics);
    manifest["fonts"] = std::move(fonts);

    json::Value colors = json::Value::makeObject();
    colors["auto_tint"] = json::Value::makeString("#808080");
    colors["active_tint"] = json::Value::makeString("#FFFFFF");
    manifest["colors"] = std::move(colors);

    writeText(out / "ui.json", manifest.dump(2) + "\n");

    // Also export the neutral MusicUnit layout when SR.exe is available so a
    // single `srimport --ui` run creates a complete, self-contained UI pack.
    const auto exePath = options.gameDir / "SR.exe";
    if (std::filesystem::exists(exePath)) {
        const sr::dfm::ParseReport report = sr::dfm::loadForms(exePath);
        const sr::dfm::Form* musicForm = nullptr;
        for (const auto& form : report.forms) {
            if (form.name == "MusicUnit") {
                musicForm = &form;
                break;
            }
        }
        if (musicForm == nullptr) {
            throw std::runtime_error("SR.exe: MusicUnit form not found for layout.json");
        }
        const auto imported = sr::import::layoutFromForm(*musicForm, "music");
        writeText(out / "layout.json", sr::layout::toJson(imported.layout).dump(2) + "\n");
    }
    return result;
}

} // namespace sr::import
