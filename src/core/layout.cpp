#include "core/layout.h"

#include <stdexcept>
#include <string>

namespace sr::layout {

const char* kindName(Kind kind) {
    switch (kind) {
    case Kind::Group: return "group";
    case Kind::Image: return "image";
    case Kind::Button: return "button";
    case Kind::Digits: return "digits";
    case Kind::StripGroup: return "strip_group";
    case Kind::Text: return "text";
    default: return "unknown";
    }
}

Kind kindFromName(const std::string& name) {
    if (name == "group") return Kind::Group;
    if (name == "image") return Kind::Image;
    if (name == "button") return Kind::Button;
    if (name == "digits") return Kind::Digits;
    if (name == "strip_group") return Kind::StripGroup;
    if (name == "text") return Kind::Text;
    return Kind::Unknown;
}

namespace {

json::Value rectJson(const Rect& rect) {
    json::Value array = json::Value::makeArray();
    array.array.push_back(json::Value::makeNumber(rect.x));
    array.array.push_back(json::Value::makeNumber(rect.y));
    array.array.push_back(json::Value::makeNumber(rect.w));
    array.array.push_back(json::Value::makeNumber(rect.h));
    return array;
}

json::Value widgetJson(const Widget& widget) {
    json::Value object = json::Value::makeObject();
    object["id"] = json::Value::makeString(widget.id);
    object["kind"] = json::Value::makeString(kindName(widget.kind));
    object["rect"] = rectJson(widget.rect);
    if (!widget.visible) {
        object["visible"] = json::Value::makeBool(false);
    }
    if (widget.cells > 1) {
        object["cells"] = json::Value::makeNumber(widget.cells);
    }
    if (!widget.children.empty()) {
        json::Value children = json::Value::makeArray();
        for (const Widget& child : widget.children) {
            children.array.push_back(widgetJson(child));
        }
        object["children"] = std::move(children);
    }
    return object;
}

Rect readRect(const json::Value& value) {
    Rect rect;
    if (value.isArray() && value.array.size() == 4) {
        rect.x = static_cast<int>(value.array[0].number);
        rect.y = static_cast<int>(value.array[1].number);
        rect.w = static_cast<int>(value.array[2].number);
        rect.h = static_cast<int>(value.array[3].number);
    }
    return rect;
}

Widget readWidget(const json::Value& value) {
    Widget widget;
    if (const auto* id = value.find("id"); id != nullptr && id->isString()) {
        widget.id = id->string;
    }
    if (const auto* kind = value.find("kind"); kind != nullptr && kind->isString()) {
        widget.kind = kindFromName(kind->string);
    }
    if (const auto* rect = value.find("rect"); rect != nullptr) {
        widget.rect = readRect(*rect);
    }
    if (const auto* visible = value.find("visible"); visible != nullptr && visible->isBool()) {
        widget.visible = visible->boolean;
    }
    if (const auto* cells = value.find("cells"); cells != nullptr && cells->isNumber()) {
        widget.cells = static_cast<int>(cells->number);
    }
    if (const auto* children = value.find("children");
        children != nullptr && children->isArray()) {
        for (const auto& child : children->array) {
            widget.children.push_back(readWidget(child));
        }
    }
    return widget;
}

} // namespace

const Widget* Widget::find(const std::string& widgetId) const {
    if (id == widgetId) {
        return this;
    }
    for (const Widget& child : children) {
        if (const Widget* found = child.find(widgetId); found != nullptr) {
            return found;
        }
    }
    return nullptr;
}

Widget* Widget::find(const std::string& widgetId) {
    if (id == widgetId) {
        return this;
    }
    for (Widget& child : children) {
        if (Widget* found = child.find(widgetId); found != nullptr) {
            return found;
        }
    }
    return nullptr;
}

Widget* Layout::find(const std::string& widgetId) {
    for (Widget& widget : widgets) {
        if (Widget* found = widget.find(widgetId); found != nullptr) {
            return found;
        }
    }
    return nullptr;
}

const Widget* Layout::find(const std::string& widgetId) const {
    for (const Widget& widget : widgets) {
        if (const Widget* found = widget.find(widgetId); found != nullptr) {
            return found;
        }
    }
    return nullptr;
}

std::size_t Widget::countWidgets() const {
    std::size_t total = 1;
    for (const Widget& child : children) {
        total += child.countWidgets();
    }
    return total;
}

std::size_t Layout::countWidgets() const {
    std::size_t total = 0;
    for (const Widget& widget : widgets) {
        total += widget.countWidgets();
    }
    return total;
}
json::Value toJson(const Layout& layout) {
    json::Value root = json::Value::makeObject();
    root["format"] = json::Value::makeString("sr-layout/1");
    root["id"] = json::Value::makeString(layout.id);

    json::Value canvas = json::Value::makeObject();
    canvas["w"] = json::Value::makeNumber(layout.width);
    canvas["h"] = json::Value::makeNumber(layout.height);
    root["canvas"] = std::move(canvas);

    json::Value widgets = json::Value::makeArray();
    for (const Widget& widget : layout.widgets) {
        widgets.array.push_back(widgetJson(widget));
    }
    root["widgets"] = std::move(widgets);
    return root;
}

Layout fromJson(const json::Value& value) {
    if (!value.isObject()) {
        throw std::runtime_error("layout: root is not an object");
    }
    const auto* format = value.find("format");
    if (format == nullptr || !format->isString() || format->string != "sr-layout/1") {
        throw std::runtime_error("layout: unsupported format");
    }
    Layout layout;
    if (const auto* id = value.find("id"); id != nullptr && id->isString()) {
        layout.id = id->string;
    }
    if (const auto* canvas = value.find("canvas"); canvas != nullptr && canvas->isObject()) {
        if (const auto* w = canvas->find("w"); w != nullptr && w->isNumber()) {
            layout.width = static_cast<int>(w->number);
        }
        if (const auto* h = canvas->find("h"); h != nullptr && h->isNumber()) {
            layout.height = static_cast<int>(h->number);
        }
    }
    if (const auto* widgets = value.find("widgets");
        widgets != nullptr && widgets->isArray()) {
        for (const auto& widget : widgets->array) {
            layout.widgets.push_back(readWidget(widget));
        }
    }
    return layout;
}

} // namespace sr::layout
