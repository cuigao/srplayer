#include "import/layout_import.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace sr::import {
namespace {

std::string snakeCase(const std::string& name) {
    std::string out;
    out.reserve(name.size() + 4);
    for (std::size_t i = 0; i < name.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (std::isupper(c) != 0) {
            const bool previousLower =
                i > 0 && std::islower(static_cast<unsigned char>(name[i - 1])) != 0;
            const bool nextLower =
                i + 1 < name.size() &&
                std::islower(static_cast<unsigned char>(name[i + 1])) != 0;
            if (!out.empty() && (previousLower || nextLower)) {
                out.push_back('_');
            }
            out.push_back(static_cast<char>(std::tolower(c)));
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

// Widget-name aliases for the music-game screen. Any name not listed here falls
// back to snake_case, so new or unused widgets still get stable ids.
const std::vector<std::pair<std::string, std::string>>& musicAliases() {
    static const std::vector<std::pair<std::string, std::string>> aliases = {
        {"BGPanel", "bg"},
        {"TitleP", "title"},
        {"SheetP", "sheet"},
        {"ScoreFrameP", "score_frame"},
        {"HitLamp", "hit_lamp"},
        {"GClef", "clef"},
        {"WordP", "lyrics"},
        {"ContinueCount", "continue_count"},
        {"ContinueInfo", "continue_info"},
        {"CaptionPanel", "caption"},
        {"FrameBottom", "frame_bottom"},
        {"FrameLeft", "frame_left"},
        {"FrameRight", "frame_right"},
        {"FrameTop", "frame_top"},
    };
    return aliases;
}

std::string semanticId(const std::string& formName, const std::string& widgetName) {
    if (formName == "MusicUnit") {
        for (const auto& [source, target] : musicAliases()) {
            if (source == widgetName) {
                return target;
            }
        }
        if (widgetName.rfind("Curtain", 0) == 0 && widgetName.size() > 7) {
            return "curtain." + widgetName.substr(7);
        }
        if (widgetName.rfind("Score", 0) == 0 && widgetName.size() == 7 &&
            std::isdigit(static_cast<unsigned char>(widgetName[5])) != 0) {
            return "score_digit." + widgetName.substr(5);
        }
        if (widgetName.rfind("PopBig", 0) == 0) {
            return "pop_big." + widgetName.substr(6);
        }
        if (widgetName.rfind("PopSmall", 0) == 0) {
            return "pop_small." + widgetName.substr(8);
        }
    }
    return snakeCase(widgetName);
}

sr::layout::Kind classify(const std::string& name, const std::string& className,
                          bool hasChildren) {
    if (hasChildren) {
        return sr::layout::Kind::Group;
    }
    if (className.find("Btn") != std::string::npos ||
        className.find("Program") != std::string::npos) {
        return sr::layout::Kind::Button;
    }
    if (className.find("Num") != std::string::npos) {
        return sr::layout::Kind::Digits;
    }
    if (className.find("Text") != std::string::npos ||
        className.find("Label") != std::string::npos) {
        return sr::layout::Kind::Text;
    }
    if (className.find("Panel") != std::string::npos) {
        if (name.rfind("Curtain", 0) == 0) {
            return sr::layout::Kind::StripGroup;
        }
        return sr::layout::Kind::Image;
    }
    return sr::layout::Kind::Unknown;
}

struct FlatNode {
    const sr::dfm::Node* node = nullptr;
    std::string parent;
    int offsetX = 0;
    int offsetY = 0;
    int width = 0;
    int height = 0;
    bool hasSize = false;
};

void collect(const sr::dfm::Node& node, const std::string& parent, std::vector<FlatNode>& out) {
    for (const sr::dfm::Node& child : node.children) {
        FlatNode flat;
        flat.node = &child;
        flat.parent = parent;
        if (const sr::dfm::Value* value = child.find("Parent");
            value != nullptr &&
            (value->kind == sr::dfm::ValueKind::Ident || value->kind == sr::dfm::ValueKind::String)) {
            flat.parent = value->text;
        }
        flat.offsetX = static_cast<int>(child.intOr("OffsetX", 0));
        flat.offsetY = static_cast<int>(child.intOr("OffsetY", 0));
        const bool hasX = child.find("SizeX") != nullptr;
        const bool hasY = child.find("SizeY") != nullptr;
        flat.width = static_cast<int>(child.intOr("SizeX", 0));
        flat.height = static_cast<int>(child.intOr("SizeY", 0));
        flat.hasSize = hasX && hasY;
        out.push_back(flat);
        collect(child, child.name, out);
    }
}

bool isCanvasCandidate(const FlatNode& flat) {
    return flat.hasSize && flat.width >= 1280 && flat.height >= 720;
}

} // namespace

LayoutResult layoutFromForm(const sr::dfm::Form& form, const std::string& layoutId) {
    LayoutResult result;
    result.layout.id = layoutId;

    std::vector<FlatNode> nodes;
    collect(form.root, form.root.name, nodes);

    // The canvas is the full-client panel that everything else is parented to.
    const FlatNode* canvas = nullptr;
    for (const FlatNode& flat : nodes) {
        if (flat.parent == form.root.name && isCanvasCandidate(flat)) {
            canvas = &flat;
            break;
        }
    }
    if (canvas == nullptr) {
        for (const FlatNode& flat : nodes) {
            if (isCanvasCandidate(flat)) {
                canvas = &flat;
                break;
            }
        }
    }

    sr::layout::Rect canvasRect{0, 0, 1280, 720};
    if (canvas != nullptr) {
        canvasRect = sr::layout::Rect{0, 0, canvas->width, canvas->height};
    } else {
        result.warnings.push_back({"<form>", "no 1280x720 canvas panel found, using defaults"});
    }
    result.layout.width = canvasRect.w;
    result.layout.height = canvasRect.h;

    const std::string canvasName = canvas != nullptr ? canvas->node->name : std::string();

    // Resolve parent rectangles. The form tree is shallow; iterate until stable.
    std::map<std::string, sr::layout::Rect> absolute;
    absolute[canvasName] = canvasRect;
    absolute[form.root.name] = canvasRect;

    auto rectOf = [&](const FlatNode& flat) {
        const auto parentRect = absolute.find(flat.parent);
        const sr::layout::Rect base =
            parentRect != absolute.end() ? parentRect->second : canvasRect;
        return sr::layout::Rect{base.x + flat.offsetX, base.y + flat.offsetY,
                                flat.hasSize ? flat.width : base.w,
                                flat.hasSize ? flat.height : base.h};
    };

    for (std::size_t pass = 0; pass < nodes.size(); ++pass) {
        bool changed = false;
        for (const FlatNode& flat : nodes) {
            if (absolute.count(flat.node->name) != 0) {
                continue;
            }
            if (absolute.count(flat.parent) != 0 || flat.parent == form.root.name) {
                absolute[flat.node->name] = rectOf(flat);
                changed = true;
            }
        }
        if (!changed) {
            break;
        }
    }
    for (const FlatNode& flat : nodes) {
        if (absolute.count(flat.node->name) == 0) {
            result.warnings.push_back(
                {flat.node->name, "unresolved parent '" + flat.parent + "', anchored at canvas"});
            absolute[flat.node->name] = rectOf(flat);
        }
        if (!flat.hasSize) {
            result.warnings.push_back({flat.node->name, "missing SizeX/SizeY"});
        }
    }

    // Build the exported tree: canvas children at the top level, everything else
    // nested under its parent.
    std::map<std::string, std::vector<const FlatNode*>> byParent;
    for (const FlatNode& flat : nodes) {
        if (canvas != nullptr && flat.node == canvas->node) {
            continue;
        }
        byParent[flat.parent].push_back(&flat);
    }

    std::vector<const FlatNode*> top;
    for (const FlatNode& flat : nodes) {
        if (canvas != nullptr && flat.node == canvas->node) {
            continue;
        }
        if (flat.parent == canvasName || flat.parent == form.root.name ||
            byParent.find(flat.parent) == byParent.end()) {
            top.push_back(&flat);
        }
    }

    std::function<sr::layout::Widget(const FlatNode&)> convert =
        [&](const FlatNode& flat) -> sr::layout::Widget {
        sr::layout::Widget widget;
        widget.id = semanticId(form.name, flat.node->name);
        widget.rect = absolute[flat.node->name];
        widget.visible = flat.node->boolOr("Visible", true);
        widget.cells = static_cast<int>(std::max<long long>(1, flat.node->intOr("NumBlock", 1)));
        const auto children = byParent.find(flat.node->name);
        const bool hasChildren = children != byParent.end() && !children->second.empty();
        widget.kind = classify(flat.node->name, flat.node->className, hasChildren);
        if (hasChildren) {
            for (const FlatNode* child : children->second) {
                widget.children.push_back(convert(*child));
            }
        }
        return widget;
    };

    for (const FlatNode* flat : top) {
        result.layout.widgets.push_back(convert(*flat));
    }

    // Widgets that the engine moves at runtime. The form only carries the
    // designer/serialized value, so we bake the measured runtime value into our
    // own layout instead of letting the runtime second-guess it.
    if (form.name == "MusicUnit") {
        // WordP (lyrics) is serialized without OffsetY; it is drawn at y=375
        // (see specs/05 and the SR03 capture).
        if (sr::layout::Widget* lyrics = result.layout.find("lyrics"); lyrics != nullptr) {
            lyrics->rect.y = 375;
        }
        // The 19 curtain strips are all serialized at OffsetY=0; the engine stacks
        // them at 24 px intervals (SongCurtain.png is three 24 px rows and the
        // reference capture shows exactly 19 steps of 24 px).
        for (sr::layout::Widget& widget : result.layout.widgets) {
            if (widget.id.rfind("curtain.", 0) != 0) {
                continue;
            }
            const std::string suffix = widget.id.substr(8);
            try {
                widget.rect.y = std::stoi(suffix) * widget.rect.h;
            } catch (const std::exception&) {
                result.warnings.push_back({widget.id, "cannot parse curtain index"});
            }
        }
    }
    return result;
}

} // namespace sr::import
