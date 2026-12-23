#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace sr::render {

// 1280x720 8-bit luminance mask used by the original Free Play transitions
// (`FadeMask07_Swirl.bmp` on entry, `FadeMask14_Windmill.bmp` on exit).
struct FadeMask {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> values;

    bool valid() const {
        return width > 0 && height > 0 &&
               values.size() == static_cast<std::size_t>(width) *
                                    static_cast<std::size_t>(height);
    }
};

bool loadFadeMask(const std::filesystem::path& path, int expectedWidth,
                  int expectedHeight, FadeMask& out);

// Original mask transition model (SR.exe 0x433010 / 0x4150F0):
//   controller progress p in 0..31 -> threshold = p * 8
//   new screen is visible where mask > 255 - threshold (i.e. p==0: old only)
//   progress >= 32 reveals the complete new screen.
// The renderer overlays the old screen as an RGBA texture: alpha=0 where the
// new screen has been revealed, alpha=255 where the old screen remains.
class MaskTransition {
public:
    static constexpr int kMaxProgress = 32;

    bool begin(const FadeMask& mask, const std::vector<std::uint8_t>* fromRgba,
               bool blackFrom);
    void reset();

    bool active() const { return active_; }
    int progress() const { return progress_; }
    int width() const { return width_; }
    int height() const { return height_; }

    void setProgress(int ticks);
    bool buildOverlay();
    const std::vector<std::uint8_t>& overlay() const { return overlay_; }

    static bool pixelRevealed(std::uint8_t maskValue, int progress) {
        if (progress >= kMaxProgress) {
            return true;
        }
        const int threshold = (progress <= 0 ? 0 : progress) * 8;
        return static_cast<int>(maskValue) > 255 - threshold;
    }

private:
    bool active_ = false;
    int width_ = 0;
    int height_ = 0;
    int progress_ = 0;
    std::vector<std::uint8_t> mask_;
    std::vector<std::uint8_t> from_;
    std::vector<std::uint8_t> overlay_;
};

} // namespace sr::render
