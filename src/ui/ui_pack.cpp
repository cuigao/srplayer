#include "ui/ui_pack.h"

#include "ui/layout_bridge.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace sr::ui {
namespace {

std::string readTextFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open " + path.string());
    }
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }
    return text;
}

std::string requireString(const json::Value& object, const std::string& key,
                          const std::string& context) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isString()) {
        throw std::runtime_error(context + ": missing string field '" + key + "'");
    }
    return value->string;
}

std::string optionalString(const json::Value& object, const std::string& key,
                           const std::string& fallback) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isString()) {
        return fallback;
    }
    return value->string;
}

int optionalInt(const json::Value& object, const std::string& key, int fallback) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isNumber()) {
        return fallback;
    }
    return static_cast<int>(value->number);
}

Rect requireRect(const json::Value& layout, const std::string& key, const std::string& context) {
    const auto* value = layout.find(key);
    if (value == nullptr || !value->isObject()) {
        throw std::runtime_error(context + ": missing rect '" + key + "'");
    }
    Rect rect;
    rect.x = optionalInt(*value, "x", 0);
    rect.y = optionalInt(*value, "y", 0);
    rect.w = optionalInt(*value, "w", 0);
    rect.h = optionalInt(*value, "h", 0);
    if (rect.w <= 0 || rect.h <= 0) {
        throw std::runtime_error(context + ": invalid size for '" + key + "'");
    }
    return rect;
}

std::vector<Point> requirePoints(const json::Value& object, const std::string& key,
                                 const std::string& context) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isArray()) {
        throw std::runtime_error(context + ": missing array '" + key + "'");
    }
    std::vector<Point> points;
    for (const auto& item : value->array) {
        if (!item.isObject()) {
            continue;
        }
        Point point;
        point.x = optionalInt(item, "x", 0);
        point.y = optionalInt(item, "y", 0);
        points.push_back(point);
    }
    return points;
}

std::array<int, 10> requireIntArray10(const json::Value& object, const std::string& key,
                                      const std::string& context) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isArray() || value->array.size() != 10) {
        throw std::runtime_error(context + ": '" + key + "' must have 10 integers");
    }
    std::array<int, 10> result{};
    for (std::size_t i = 0; i < 10; ++i) {
        if (!value->array[i].isNumber()) {
            throw std::runtime_error(context + ": '" + key + "' contains a non-number");
        }
        result[i] = static_cast<int>(value->array[i].number);
    }
    return result;
}

Sprite parseSprite(const std::string& name, const json::Value& value) {
    if (!value.isObject()) {
        throw std::runtime_error("ui.json: sprite '" + name + "' is not an object");
    }
    Sprite sprite;
    sprite.name = name;
    sprite.file = requireString(value, "file", "ui.json/sprite/" + name);
    if (const auto* cell = value.find("cell"); cell != nullptr && cell->isArray() && cell->array.size() == 2) {
        sprite.cellW = static_cast<int>(cell->array[0].number);
        sprite.cellH = static_cast<int>(cell->array[1].number);
    }
    if (const auto* grid = value.find("grid"); grid != nullptr && grid->isArray() && grid->array.size() == 2) {
        sprite.cols = static_cast<int>(grid->array[0].number);
        sprite.rows = static_cast<int>(grid->array[1].number);
        sprite.hasGrid = true;
    }
    return sprite;
}

Rect optionalRect(const json::Value& object, const std::string& key) {
    Rect rect;
    const auto* value = object.find(key);
    if (value == nullptr || !value->isObject()) {
        return rect;
    }
    rect.x = optionalInt(*value, "x", 0);
    rect.y = optionalInt(*value, "y", 0);
    rect.w = optionalInt(*value, "w", 0);
    rect.h = optionalInt(*value, "h", 0);
    return rect;
}

void parseScreens(const json::Value& manifest, Screens& screens) {
    const auto* section = manifest.find("screens");
    if (section == nullptr || !section->isObject()) {
        return;
    }
    screens.present = true;

    if (const auto* title = section->find("title");
        title != nullptr && title->isObject()) {
        auto& out = screens.title;
        out.present = true;
        out.background = optionalString(*title, "background", "");
        out.menuX = optionalInt(*title, "menu_x", 0);
        out.frameHeight = optionalInt(*title, "frame_height", 0);
        out.selectedFrame = optionalInt(*title, "selected_frame", 1);
        out.unselectedMod = optionalInt(*title, "unselected_mod", 255);
        if (const auto* items = title->find("items");
            items != nullptr && items->isArray()) {
            for (const auto& item : items->array) {
                if (!item.isObject()) {
                    continue;
                }
                TitleMenuItem menuItem;
                menuItem.sprite = optionalString(item, "sprite", "");
                menuItem.y = optionalInt(item, "y", 0);
                if (!menuItem.sprite.empty()) {
                    out.items.push_back(std::move(menuItem));
                }
            }
        }
    }

    if (const auto* select = section->find("select");
        select != nullptr && select->isObject()) {
        auto& out = screens.select;
        out.present = true;
        out.background = optionalString(*select, "background", "");
        if (const auto* frame = select->find("frame");
            frame != nullptr && frame->isObject()) {
            out.frameSprite = optionalString(*frame, "sprite", "");
            out.frame.x = optionalInt(*frame, "x", 0);
            out.frame.y = optionalInt(*frame, "y", 0);
            out.frame.w = optionalInt(*frame, "w", 0);
            out.frame.h = optionalInt(*frame, "h", 0);
        }
        out.songCard = optionalRect(*select, "song_card");
        out.songData = optionalRect(*select, "song_data");
        if (const auto* buttons = select->find("buttons");
            buttons != nullptr && buttons->isObject()) {
            for (const auto& [name, value] : buttons->object) {
                if (!value.isObject()) {
                    continue;
                }
                ScreenButton button;
                button.sprite = optionalString(value, "sprite", "");
                button.x = optionalInt(value, "x", 0);
                button.y = optionalInt(value, "y", 0);
                button.frameHeight = optionalInt(value, "frame_height", 0);
                if (!button.sprite.empty()) {
                    out.buttons[name] = std::move(button);
                }
            }
        }
    }

    if (const auto* option = section->find("option");
        option != nullptr && option->isObject()) {
        auto& out = screens.option;
        out.present = true;
        out.background = optionalString(*option, "background", "");
        out.parts = optionalString(*option, "parts", "");
        out.mesbox = optionalString(*option, "mesbox", "");
    }
}

std::uint32_t readU32BE(const std::array<std::uint8_t, 64>& data, std::size_t off) {
    return (static_cast<std::uint32_t>(data[off]) << 24) |
           (static_cast<std::uint32_t>(data[off + 1]) << 16) |
           (static_cast<std::uint32_t>(data[off + 2]) << 8) |
           static_cast<std::uint32_t>(data[off + 3]);
}

std::int32_t readI32LE(const std::array<std::uint8_t, 64>& data, std::size_t off) {
    return static_cast<std::int32_t>(
        static_cast<std::uint32_t>(data[off]) |
        (static_cast<std::uint32_t>(data[off + 1]) << 8) |
        (static_cast<std::uint32_t>(data[off + 2]) << 16) |
        (static_cast<std::uint32_t>(data[off + 3]) << 24));
}

bool hasSprite(const UiPack& pack, const std::string& name) {
    return pack.sprites.find(name) != pack.sprites.end();
}

void addIssue(ValidationReport& report, bool error, std::string message) {
    report.issues.push_back(Issue{error, std::move(message)});
}

} // namespace

Point imageSize(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return {};
    }
    std::array<std::uint8_t, 64> data{};
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    const auto read = static_cast<std::size_t>(in.gcount());
    if (read < 24) {
        return {};
    }

    if (data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') {
        return Point{static_cast<int>(readU32BE(data, 16)), static_cast<int>(readU32BE(data, 20))};
    }
    if (data[0] == 'B' && data[1] == 'M') {
        const int width = readI32LE(data, 18);
        const int height = std::abs(readI32LE(data, 22));
        return Point{width, height};
    }
    return {};
}

bool ValidationReport::ok() const {
    return errorCount() == 0;
}

std::size_t ValidationReport::errorCount() const {
    return static_cast<std::size_t>(std::count_if(issues.begin(), issues.end(),
                                                  [](const Issue& issue) { return issue.error; }));
}

std::size_t ValidationReport::warningCount() const {
    return issues.size() - errorCount();
}

UiPack loadUiPack(const std::filesystem::path& root) {
    UiPack pack;
    pack.root = root;
    pack.manifest = json::Value::parse(readTextFile(root / "ui.json"));

    if (requireString(pack.manifest, "format", "ui.json") != "sr-ui/1") {
        throw std::runtime_error("ui.json: unsupported format (expected sr-ui/1)");
    }
    pack.name = requireString(pack.manifest, "name", "ui.json");

    if (const auto* canvas = pack.manifest.find("canvas"); canvas != nullptr && canvas->isObject()) {
        pack.canvasWidth = optionalInt(*canvas, "width", kCanvasWidth);
        pack.canvasHeight = optionalInt(*canvas, "height", kCanvasHeight);
    }

    const auto* layout = pack.manifest.find("layout");
    if (layout == nullptr || !layout->isObject()) {
        throw std::runtime_error("ui.json: missing layout object");
    }
    pack.sheet = requireRect(*layout, "sheet", "ui.json/layout");
    pack.scoreFrame = requireRect(*layout, "score_frame", "ui.json/layout");
    pack.hitLamp = requireRect(*layout, "hit_lamp", "ui.json/layout");
    pack.clef = requireRect(*layout, "clef", "ui.json/layout");
    pack.wordPanel = requireRect(*layout, "word_panel", "ui.json/layout");
    pack.titlePanel = requireRect(*layout, "title_panel", "ui.json/layout");
    pack.captionPanel = requireRect(*layout, "caption_panel", "ui.json/layout");
    if (layout->find("continue_count") != nullptr) {
        pack.continueCount = requireRect(*layout, "continue_count", "ui.json/layout");
    }
    if (layout->find("continue_info") != nullptr) {
        pack.continueInfo = requireRect(*layout, "continue_info", "ui.json/layout");
    }
    pack.frameTop = requireRect(*layout, "frame_top", "ui.json/layout");
    pack.frameLeft = requireRect(*layout, "frame_left", "ui.json/layout");
    pack.frameRight = requireRect(*layout, "frame_right", "ui.json/layout");
    if (layout->find("frame_bottom") != nullptr) {
        pack.frameBottom = requireRect(*layout, "frame_bottom", "ui.json/layout");
    } else {
        pack.frameBottom = Rect{};
    }
    pack.hitLineX = optionalInt(*layout, "hit_line_x", 0);

    const auto* sprites = pack.manifest.find("sprites");
    if (sprites == nullptr || !sprites->isObject()) {
        throw std::runtime_error("ui.json: missing sprites object");
    }
    for (const auto& [name, value] : sprites->object) {
        pack.sprites[name] = parseSprite(name, value);
    }
    // Caption strips are 1x2 cells of 256x72 (frame 0 text, frame 1 blank).
    // Older original-pack descriptors omitted cell/grid; keep them working
    // instead of stretching the 256x144 atlas into the 256x72 panel.
    for (const char* captionName : {"caption_auto", "caption_demo"}) {
        auto it = pack.sprites.find(captionName);
        if (it != pack.sprites.end() && it->second.cellW <= 0 &&
            it->second.cellH <= 0) {
            it->second.cellW = 256;
            it->second.cellH = 72;
            it->second.cols = 1;
            it->second.rows = 2;
            it->second.hasGrid = true;
        }
    }
    parseScreens(pack.manifest, pack.screens);

    const auto* noteGeometry = pack.manifest.find("note_geometry");
    if (noteGeometry == nullptr || !noteGeometry->isObject()) {
        throw std::runtime_error("ui.json: missing note_geometry");
    }
    pack.noteY = requireIntArray10(*noteGeometry, "y_by_column", "ui.json/note_geometry");
    pack.noteSprite = requireIntArray10(*noteGeometry, "sprite_by_column", "ui.json/note_geometry");

    const auto* scoreLayout = pack.manifest.find("score_layout");
    if (scoreLayout == nullptr || !scoreLayout->isObject()) {
        throw std::runtime_error("ui.json: missing score_layout");
    }
    pack.scoreDigits = requirePoints(*scoreLayout, "digits", "ui.json/score_layout");
    pack.gaugeBig = requirePoints(*scoreLayout, "gauge_big", "ui.json/score_layout");
    pack.gaugeSmall = requirePoints(*scoreLayout, "gauge_small", "ui.json/score_layout");

    if (const auto* animations = pack.manifest.find("animations"); animations != nullptr && animations->isObject()) {
        pack.hitLampFrames = optionalInt(*animations, "hit_lamp_frames", 3);
        pack.gaugeBigFrames = optionalInt(*animations, "gauge_big_frames", 7);
        pack.gaugeSmallFrames = optionalInt(*animations, "gauge_small_frames", 2);
        pack.curtainFrames = optionalInt(*animations, "curtain_frames", 3);
    }

    if (const auto* fonts = pack.manifest.find("fonts"); fonts != nullptr && fonts->isObject()) {
        if (const auto* lyrics = fonts->find("lyrics"); lyrics != nullptr && lyrics->isObject()) {
            pack.lyricFont = optionalString(*lyrics, "family", "");
            pack.lyricSize = optionalInt(*lyrics, "size", 18);
            pack.lyricColor = optionalString(*lyrics, "color", "#FFFFFF");
        }
    }
    if (const auto* colors = pack.manifest.find("colors"); colors != nullptr && colors->isObject()) {
        pack.autoTint = optionalString(*colors, "auto_tint", "#808080");
        pack.activeTint = optionalString(*colors, "active_tint", "#FFFFFF");
    }

    return pack;
}

ValidationReport validateUiPack(const UiPack& pack) {
    ValidationReport report;

    if (pack.canvasWidth != kCanvasWidth || pack.canvasHeight != kCanvasHeight) {
        addIssue(report, true, "canvas must be 1280x720");
    }
    if (pack.hitLineX <= 0 || pack.hitLineX >= pack.sheet.w) {
        addIssue(report, true, "hit_line_x must be inside the sheet");
    }

    const char* required[] = {
        "sheet", "note", "hit_lamp", "score_frame", "score_digits",
        "gauge_big", "gauge_small", "frame_top", "frame_left", "frame_right",
        "clef", "curtain", "caption_auto", "caption_demo",
    };
    for (const char* name : required) {
        if (!hasSprite(pack, name)) {
            addIssue(report, true, std::string("missing required sprite '") + name + "'");
        }
    }
    if (!hasSprite(pack, "frame_bottom")) {
        addIssue(report, false, "optional sprite 'frame_bottom' is missing");
    }
    if (!hasSprite(pack, "alphabet")) {
        addIssue(report, false, "optional sprite 'alphabet' is missing");
    }
    if (!hasSprite(pack, "continue_count")) {
        addIssue(report, false, "optional sprite 'continue_count' is missing");
    }
    if (!hasSprite(pack, "continue_info")) {
        addIssue(report, false, "optional sprite 'continue_info' is missing");
    }

    if (pack.screens.present) {
        const auto checkSprite = [&](const std::string& name, const std::string& context) {
            if (name.empty()) {
                return;
            }
            if (!hasSprite(pack, name)) {
                addIssue(report, false,
                         "screens." + context + " references missing sprite '" + name + "'");
            }
        };
        checkSprite(pack.screens.title.background, "title.background");
        for (const auto& item : pack.screens.title.items) {
            checkSprite(item.sprite, "title.items");
        }
        checkSprite(pack.screens.select.background, "select.background");
        checkSprite(pack.screens.select.frameSprite, "select.frame");
        for (const auto& [name, button] : pack.screens.select.buttons) {
            checkSprite(button.sprite, "select.buttons." + name);
        }
        checkSprite(pack.screens.option.background, "option.background");
        checkSprite(pack.screens.option.parts, "option.parts");
        checkSprite(pack.screens.option.mesbox, "option.mesbox");
    }

    for (const auto& [name, sprite] : pack.sprites) {
        const auto path = pack.root / sprite.file;
        if (!std::filesystem::exists(path)) {
            addIssue(report, true, "sprite '" + name + "' file missing: " + sprite.file);
            continue;
        }
        const Point size = imageSize(path);
        if (size.x <= 0 || size.y <= 0) {
            addIssue(report, false, "cannot read image size for sprite '" + name + "'");
            continue;
        }
        if (sprite.hasGrid) {
            const int expectedW = sprite.cellW * sprite.cols;
            const int expectedH = sprite.cellH * sprite.rows;
            if (size.x != expectedW || size.y != expectedH) {
                addIssue(report, true, "sprite '" + name + "' size " + std::to_string(size.x) + "x" +
                                           std::to_string(size.y) + " does not match cell/grid " +
                                           std::to_string(expectedW) + "x" + std::to_string(expectedH));
            }
        }
    }

    if (const auto it = pack.sprites.find("note"); it != pack.sprites.end()) {
        const auto& note = it->second;
        if (!note.hasGrid || note.cellW != 41 || note.cellH != 99 || note.cols != 5 || note.rows != 2) {
            addIssue(report, true, "note sprite must be 5x2 cells of 41x99");
        }
    }
    if (const auto it = pack.sprites.find("score_digits"); it != pack.sprites.end()) {
        const auto& sprite = it->second;
        if (!sprite.hasGrid || sprite.cellW != 18 || sprite.cellH != 29 || sprite.cols != 1 || sprite.rows != 10) {
            addIssue(report, true, "score_digits must be 1x10 cells of 18x29");
        }
    }
    if (const auto it = pack.sprites.find("gauge_big"); it != pack.sprites.end()) {
        const auto& sprite = it->second;
        if (!sprite.hasGrid || sprite.cellW != 34 || sprite.cellH != 38 || sprite.cols != 1 || sprite.rows != 7) {
            addIssue(report, true, "gauge_big must be 1x7 cells of 34x38");
        }
    }
    if (const auto it = pack.sprites.find("gauge_small"); it != pack.sprites.end()) {
        const auto& sprite = it->second;
        if (!sprite.hasGrid || sprite.cellW != 15 || sprite.cellH != 17 || sprite.cols != 1 || sprite.rows != 2) {
            addIssue(report, true, "gauge_small must be 1x2 cells of 15x17");
        }
    }
    if (const auto it = pack.sprites.find("curtain"); it != pack.sprites.end()) {
        const auto& sprite = it->second;
        if (!sprite.hasGrid || sprite.cellW != 1280 || sprite.cellH != 24 || sprite.cols != 1 || sprite.rows != 3) {
            addIssue(report, true, "curtain must be 1x3 cells of 1280x24");
        }
    }
    if (const auto it = pack.sprites.find("alphabet"); it != pack.sprites.end()) {
        const auto& sprite = it->second;
        if (!sprite.hasGrid || sprite.cellW != 41 || sprite.cellH != 35 || sprite.cols != 10 || sprite.rows != 3) {
            addIssue(report, true, "alphabet must be 10x3 cells of 41x35");
        }
    }

    if (const auto it = pack.sprites.find("continue_count"); it != pack.sprites.end()) {
        const auto& sprite = it->second;
        if (!sprite.hasGrid || sprite.cellW != 800 || sprite.cellH != 227 ||
            sprite.cols != 1 || sprite.rows != 12) {
            addIssue(report, true, "continue_count must be 1x12 cells of 800x227");
        }
    }

    for (const char* name : {"fade_swirl", "fade_windmill"}) {
        const auto it = pack.sprites.find(name);
        if (it == pack.sprites.end()) {
            continue;
        }
        const Point size = imageSize(pack.root / it->second.file);
        if (size.x != kCanvasWidth || size.y != kCanvasHeight) {
            addIssue(report, true, std::string("fade mask '") + name +
                                       "' must be 1280x720");
        }
    }
    if (const auto it = pack.sprites.find("now_loading"); it != pack.sprites.end()) {
        const Point size = imageSize(pack.root / it->second.file);
        if (size.x != 240 || size.y < 72) {
            addIssue(report, true,
                     "now_loading must be 240x72 or taller (top 240x72 card)");
        }
    }

    if (pack.scoreDigits.size() != 9) {
        addIssue(report, true, "score_layout.digits must contain 9 positions");
    }
    if (pack.gaugeBig.size() != 5) {
        addIssue(report, true, "score_layout.gauge_big must contain 5 positions");
    }
    if (pack.gaugeSmall.size() != 10) {
        addIssue(report, true, "score_layout.gauge_small must contain 10 positions");
    }

    const auto checkRect = [&](const Rect& rect, const char* name, bool allowOverflow = false) {
        if (rect.x < 0 || rect.y < 0 || rect.w <= 0 || rect.h <= 0) {
            addIssue(report, true, std::string("invalid layout rect '") + name + "'");
        } else if (!allowOverflow &&
                   (rect.x + rect.w > pack.canvasWidth || rect.y + rect.h > pack.canvasHeight)) {
            addIssue(report, false, std::string("layout rect '") + name + "' extends outside canvas");
        }
    };
    checkRect(pack.sheet, "sheet");
    checkRect(pack.scoreFrame, "score_frame");
    checkRect(pack.hitLamp, "hit_lamp");
    checkRect(pack.clef, "clef", true);
    checkRect(pack.wordPanel, "word_panel");
    checkRect(pack.titlePanel, "title_panel");
    checkRect(pack.captionPanel, "caption_panel");
    checkRect(pack.continueCount, "continue_count");
    checkRect(pack.continueInfo, "continue_info");
    checkRect(pack.frameTop, "frame_top");
    checkRect(pack.frameLeft, "frame_left");
    checkRect(pack.frameRight, "frame_right");
    if (pack.frameBottom.w > 0 && pack.frameBottom.h > 0) {
        checkRect(pack.frameBottom, "frame_bottom");
    }

    return report;
}

ValidationReport validateUiDirectory(const std::filesystem::path& root) {
    ValidationReport report;
    try {
        UiPack pack = loadUiPack(root);
        if (std::filesystem::exists(root / "layout.json")) {
            std::string layoutError;
            if (!applyLayoutFile(pack, root / "layout.json", &layoutError)) {
                report.issues.push_back(Issue{true, "layout.json: " + layoutError});
            }
        }
        report = validateUiPack(pack);
    } catch (const std::exception& e) {
        report.issues.push_back(Issue{true, e.what()});
    }
    return report;
}

} // namespace sr::ui
