#pragma once

#include "core/json.h"

#include <cstdint>
#include <string>
#include <vector>

// Neutral UI layout. The runtime only ever sees this structure: it carries
// semantic ids, our own widget kinds, absolute rectangles and nothing from the
// original engine (no class names, no parent references, no designer fields).
namespace sr::layout {

enum class Kind { Group, Image, Button, Digits, StripGroup, Text, Unknown };

const char* kindName(Kind kind);
Kind kindFromName(const std::string& name);

struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

struct Widget {
    std::string id;           // semantic id, e.g. "sheet", "curtain.03"
    Kind kind = Kind::Image;
    Rect rect;
    bool visible = true;
    int cells = 1;            // sprite atlas cells (0 or 1 = single cell)
    std::vector<Widget> children;

    const Widget* find(const std::string& widgetId) const;
    Widget* find(const std::string& widgetId);
    std::size_t countWidgets() const;
};

struct Layout {
    std::string id;           // e.g. "music"
    int width = 1280;
    int height = 720;
    std::vector<Widget> widgets;

    const Widget* find(const std::string& widgetId) const;
    Widget* find(const std::string& widgetId);
    std::size_t countWidgets() const;
};

json::Value toJson(const Layout& layout);
Layout fromJson(const json::Value& value);

} // namespace sr::layout
