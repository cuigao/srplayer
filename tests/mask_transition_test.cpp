#include "render/mask_transition.h"

#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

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
    for (const fs::path& base : {fs::path{"."}, fs::path{".."}, fs::path{"../.."},
                                 fs::path{"../../.."}}) {
        const fs::path candidate = base / "assets" / "ui" / "default";
        if (fs::exists(candidate / "ui.json")) {
            return candidate;
        }
    }
    return {};
}

} // namespace

int main() {
    using sr::render::FadeMask;
    using sr::render::MaskTransition;
    using sr::render::loadFadeMask;

    // Pure progress contract: threshold = progress * 8, reveal when
    // mask > 255 - threshold, progress >= 32 shows everything.
    expect(!MaskTransition::pixelRevealed(255, 0),
           "progress 0 keeps even a 255 mask hidden (old screen only)");
    expect(MaskTransition::pixelRevealed(248, 1),
           "progress 1 reveals mask 248 (> 247)");
    expect(!MaskTransition::pixelRevealed(247, 1),
           "progress 1 keeps mask 247 (<= 247)");
    expect(MaskTransition::pixelRevealed(8, 31),
           "progress 31 reveals mask 8 (> 7)");
    expect(!MaskTransition::pixelRevealed(7, 31),
           "progress 31 keeps mask 7 (<= 7)");
    for (int value = 0; value <= 255; ++value) {
        expect(MaskTransition::pixelRevealed(static_cast<std::uint8_t>(value), 32),
               "progress 32 reveals every mask value");
    }

    const std::filesystem::path pack = findPack();
    expect(!pack.empty(), "assets/ui/default pack found");
    if (pack.empty()) {
        return 1;
    }

    FadeMask swirl;
    FadeMask windmill;
    expect(loadFadeMask(pack / "textures" / "fade_swirl.png", 1280, 720, swirl),
           "default fade_swirl.png loads as 1280x720 luminance mask");
    expect(loadFadeMask(pack / "textures" / "fade_windmill.png", 1280, 720,
                        windmill),
           "default fade_windmill.png loads as 1280x720 luminance mask");
    FadeMask wrongDimensions;
    expect(!loadFadeMask(pack / "textures" / "fade_swirl.png", 640, 360,
                         wrongDimensions),
           "wrong expected dimensions are rejected");
    if (!swirl.valid() || !windmill.valid()) {
        return 1;
    }

    // Default packs ship project-made equivalents with the retail luminance
    // ranges: Swirl bright centre / 54..255, Windmill 0..255 with the bright
    // horizontal midline.
    const auto minmax = [](const FadeMask& mask) {
        std::uint8_t lo = 255;
        std::uint8_t hi = 0;
        for (const auto value : mask.values) {
            if (value < lo) {
                lo = value;
            }
            if (value > hi) {
                hi = value;
            }
        }
        return std::pair<int, int>{lo, hi};
    };
    const auto [swirlMin, swirlMax] = minmax(swirl);
    const auto [windMin, windMax] = minmax(windmill);
    expect(swirlMin == 54 && swirlMax == 255, "swirl luminance span 54..255");
    expect(windMin == 0 && windMax == 255, "windmill luminance span 0..255");
    expect(swirl.values[360 * 1280 + 640] == 255, "swirl centre is 255");
    bool midlineBright = true;
    for (int x = 0; x < 1280; ++x) {
        midlineBright =
            midlineBright && windmill.values[360 * 1280 + x] == 255;
    }
    expect(midlineBright, "windmill horizontal midline is fully bright");

    // Black-from transition: p=0 overlay is opaque old black; alpha 0 where
    // revealed, 255 where the old screen remains; RGB stays old frame colour.
    MaskTransition black;
    expect(black.begin(swirl, nullptr, true), "blackFrom transition begins");
    int previousRevealed = -1;
    for (int progress = 0; progress <= 31; ++progress) {
        black.setProgress(progress);
        expect(black.active(), "transition active before progress 32");
        expect(black.buildOverlay(), "overlay builds at every progress");
        const auto& overlay = black.overlay();
        expect(overlay.size() == 1280u * 720u * 4u, "overlay RGBA size");
        int revealed = 0;
        for (std::size_t i = 0; i < overlay.size(); i += 4) {
            const auto value = swirl.values[i / 4];
            const bool shouldReveal =
                MaskTransition::pixelRevealed(value, progress);
            const std::uint8_t expectedAlpha = shouldReveal ? 0 : 255;
            if (overlay[i] != 0 || overlay[i + 1] != 0 || overlay[i + 2] != 0 ||
                overlay[i + 3] != expectedAlpha) {
                expect(false, "black overlay RGB/alpha mismatches at progress " +
                                  std::to_string(progress));
                break;
            }
            if (shouldReveal) {
                ++revealed;
            }
        }
        expect(revealed >= previousRevealed, "revealed pixel count monotonic");
        previousRevealed = revealed;
        if (progress == 0) {
            expect(revealed == 0, "progress 0 reveals nothing");
        }
    }
    expect(previousRevealed > 0, "swirl reveals pixels before progress 32");
    black.setProgress(32);
    expect(!black.active(), "progress 32 completes the transition");

    // Frame-from transition copies the previous frame texture into RGB and
    // keys only alpha by the mask.
    std::vector<std::uint8_t> from(1280u * 720u * 4u, 255);
    for (std::size_t i = 0; i < from.size(); i += 4) {
        from[i] = static_cast<std::uint8_t>((i / 4) % 251);
        from[i + 1] = static_cast<std::uint8_t>(((i / 4) / 251) % 241);
        from[i + 2] = static_cast<std::uint8_t>(((i / 4) / 251 / 241) % 239);
    }
    MaskTransition frame;
    expect(frame.begin(windmill, &from, false), "frameFrom transition begins");
    frame.setProgress(8);
    expect(frame.buildOverlay(), "frame overlay builds");
    const auto& overlay = frame.overlay();
    bool frameOk = true;
    for (std::size_t i = 0; i < overlay.size(); i += 4) {
        const bool revealed = MaskTransition::pixelRevealed(windmill.values[i / 4], 8);
        if (overlay[i] != from[i] || overlay[i + 1] != from[i + 1] ||
            overlay[i + 2] != from[i + 2] ||
            overlay[i + 3] != (revealed ? 0 : 255)) {
            frameOk = false;
            break;
        }
    }
    expect(frameOk, "frame overlay preserves old RGB and applies mask alpha");

    MaskTransition invalid;
    FadeMask bad;
    expect(!invalid.begin(bad, nullptr, true), "invalid mask rejected");
    expect(!invalid.active(), "failed begin stays inactive");

    if (failures == 0) {
        std::cout << "mask_transition_test: ok\n";
    }
    return failures == 0 ? 0 : 1;
}
