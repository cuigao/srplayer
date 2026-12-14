#include "ui/layout_bridge.h"

#include "core/layout.h"

#include <fstream>
#include <stdexcept>
#include <string>

namespace sr::ui {
namespace {

std::string readText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open " + path.string());
    }
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return text;
}

Rect toRect(const sr::layout::Rect& rect) {
    return Rect{rect.x, rect.y, rect.w, rect.h};
}

} // namespace

bool applyLayoutFile(UiPack& pack, const std::filesystem::path& path, std::string* error) {
    try {
        const sr::json::Value value = sr::json::Value::parse(readText(path));
        const sr::layout::Layout layout = sr::layout::fromJson(value);
        if (layout.width != pack.canvasWidth || layout.height != pack.canvasHeight) {
            throw std::runtime_error("layout.json: canvas " + std::to_string(layout.width) + "x" +
                                     std::to_string(layout.height) + " does not match ui.json " +
                                     std::to_string(pack.canvasWidth) + "x" +
                                     std::to_string(pack.canvasHeight));
        }

        std::size_t applied = 0;
        for (const auto& widget : layout.widgets) {
            const std::string& id = widget.id;
            if (id == "sheet") {
                pack.sheet = toRect(widget.rect);
            } else if (id == "score_frame") {
                pack.scoreFrame = toRect(widget.rect);
            } else if (id == "hit_lamp") {
                pack.hitLamp = toRect(widget.rect);
            } else if (id == "clef") {
                pack.clef = toRect(widget.rect);
            } else if (id == "lyrics") {
                pack.wordPanel = toRect(widget.rect);
            } else if (id == "title") {
                pack.titlePanel = toRect(widget.rect);
            } else if (id == "caption") {
                pack.captionPanel = toRect(widget.rect);
            } else if (id == "continue_count") {
                pack.continueCount = toRect(widget.rect);
            } else if (id == "continue_info") {
                pack.continueInfo = toRect(widget.rect);
            } else if (id == "frame_top") {
                pack.frameTop = toRect(widget.rect);
            } else if (id == "frame_bottom") {
                pack.frameBottom = toRect(widget.rect);
            } else if (id == "frame_left") {
                pack.frameLeft = toRect(widget.rect);
            } else if (id == "frame_right") {
                pack.frameRight = toRect(widget.rect);
            } else {
                continue;
            }
            ++applied;
        }

        pack.neutralLayout = true;
        pack.layoutId = layout.id;
        pack.layoutWidgets = applied;
        return true;
    } catch (const std::exception& e) {
        if (error != nullptr) {
            *error = e.what();
        }
        return false;
    }
}

bool applyLayoutIfPresent(UiPack& pack, std::string* error) {
    const std::filesystem::path path = pack.root / "layout.json";
    if (!std::filesystem::exists(path)) {
        return false;
    }
    return applyLayoutFile(pack, path, error);
}

} // namespace sr::ui
