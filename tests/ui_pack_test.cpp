#include "ui/ui_pack.h"

#include <filesystem>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

std::filesystem::path findPack() {
    namespace fs = std::filesystem;
    for (const fs::path& base : {fs::path{"."}, fs::path{".."}, fs::path{"../.."}}) {
        const fs::path candidate = base / "assets" / "ui" / "default";
        if (fs::exists(candidate / "ui.json")) {
            return candidate;
        }
    }
    return {};
}

} // namespace

int main() {
    const std::filesystem::path root = findPack();
    expect(!root.empty(), "assets/ui/default/ui.json not found");
    if (root.empty()) {
        return 1;
    }

    sr::ui::UiPack pack;
    try {
        pack = sr::ui::loadUiPack(root);
    } catch (const std::exception& e) {
        std::cerr << "FAIL: loadUiPack: " << e.what() << "\n";
        return 1;
    }

    expect(pack.screens.present, "screens section present");
    expect(pack.screens.title.present, "title screen present");
    expect(pack.screens.title.items.size() == 8, "title has 8 menu items");
    expect(pack.screens.title.menuX == 105, "title menu_x");
    expect(pack.screens.title.frameHeight == 47, "title frame height");
    expect(pack.screens.title.unselectedMod == 255,
           "title unselected items use full brightness (frame 0 mod 255)");
    if (pack.screens.title.items.size() == 8) {
        const int expected[8] = {46, 93, 169, 216, 295, 371, 447, 523};
        for (int i = 0; i < 8; ++i) {
            expect(pack.screens.title.items[i].y == expected[i],
                   "title item y[" + std::to_string(i) + "]");
        }
        expect(pack.screens.title.items[4].sprite == "title_free",
               "Free Play uses title_free");
    }

    expect(pack.screens.select.present, "select screen present");
    const auto& select = pack.screens.select;
    expect(select.frame.x == 368 && select.frame.y == 80, "select frame origin");
    expect(select.frame.w == 543 && select.frame.h == 229, "select frame size");
    expect(select.songCard.x == 376 && select.songCard.y == 87, "song card origin");
    expect(select.songCard.w == 528 && select.songCard.h == 216, "song card size");
    expect(select.songData.x == 439 && select.songData.y == 332, "song data origin");
    for (const char* name : {"back", "next", "play", "exit"}) {
        expect(select.buttons.count(name) == 1,
               std::string("select button present: ") + name);
    }
    if (pack.screens.title.items.size() == 8) {
        const char* expectedSprites[8] = {
            "title_start", "title_load", "title_album", "title_music",
            "title_free", "title_score", "title_option", "title_quit"};
        for (int i = 0; i < 8; ++i) {
            expect(pack.screens.title.items[i].sprite == expectedSprites[i],
                   "title sprite name[" + std::to_string(i) + "]");
            expect(pack.sprites.count(expectedSprites[i]) == 1,
                   "title sprite texture present: " + std::string(expectedSprites[i]));
        }
    }

    expect(pack.screens.option.present, "option screen present");
    expect(pack.screens.option.background == "cfg_back", "option background sprite");
    expect(pack.screens.option.parts == "cfg_parts", "option parts sprite");
    expect(pack.screens.option.mesbox == "cfg_mesbox", "option mesbox sprite");
    for (const char* sprite : {"cfg_back", "cfg_parts", "cfg_mesbox",
                               "fade_swirl", "fade_windmill", "now_loading"}) {
        expect(pack.sprites.count(sprite) == 1,
               std::string("sprite texture present: ") + sprite);
    }

    const auto validation = sr::ui::validateUiPack(pack);
    expect(validation.errorCount() == 0, "default pack validates without errors");

    if (failures == 0) {
        std::cout << "ui_pack_test: ok\n";
    }
    return failures == 0 ? 0 : 1;
}
