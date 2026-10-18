#include "import/ui_import.h"

#include "core/hypack.h"
#include "core/json.h"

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
    {"clef", "SongGclef.png", 0, 0, 0, 0, false, false},
    {"curtain", "SongCurtain.png", 1280, 24, 1, 3, true, false},
    {"caption_auto", "SongCapAuto.png", 0, 0, 0, 0, false, false},
    {"caption_demo", "SongCapDemo.png", 0, 0, 0, 0, false, false},
    {"alphabet", "SongAlphabet.png", 41, 35, 10, 3, true, true},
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
    layout["frame_top"] = makeRect(46, 0, 1185, 59);
    layout["frame_left"] = makeRect(0, 0, 46, 459);
    layout["frame_right"] = makeRect(1231, 0, 49, 459);
    layout["hit_line_x"] = json::Value::makeNumber(124);
    manifest["layout"] = std::move(layout);

    manifest["sprites"] = buildSprites(found);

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
    return result;
}

} // namespace sr::import
