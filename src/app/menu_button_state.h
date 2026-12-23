#pragma once

#include <cstdint>

namespace sr::app {

// THyRGBBtn frame layout (DFM NumBlock / PatFocus / PatDown / PatDisable):
//   frame 0                       normal
//   frames 1 .. focusFrames       focus/hover (1 = static frame, >1 = sweep loop)
//   frame 1 + focusFrames         down/pressed
//   frame frameCount - 1          disabled (when disableFrames > 0)
// Focus animation is advanced every AnimeWait ticks of the 30 Hz menu clock
// (Song Select buttons: 3 focus frames, AnimeWait = 4; Title: 1 focus frame).
struct MenuButtonFrameSpec {
    int focusFrames = 1;
    int downFrames = 1;
    int disableFrames = 0;
    int animeWaitTicks = 4;
};

inline std::uint64_t menuUiTick30(int elapsedMilliseconds) {
    if (elapsedMilliseconds <= 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(elapsedMilliseconds) * 30 / 1000;
}

inline int menuButtonFrame(int frameCount, const MenuButtonFrameSpec& spec,
                           bool hovered, bool pressed, bool disabled,
                           std::uint64_t uiTick30) {
    if (frameCount <= 0) {
        return 0;
    }
    if (disabled && spec.disableFrames > 0) {
        return frameCount - 1;
    }
    if (pressed && spec.downFrames > 0) {
        return (1 + spec.focusFrames) % frameCount;
    }
    if (hovered) {
        if (spec.focusFrames <= 1) {
            return 1 % frameCount;
        }
        const std::uint64_t wait =
            static_cast<std::uint64_t>(spec.animeWaitTicks > 0 ? spec.animeWaitTicks : 1);
        return 1 + static_cast<int>((uiTick30 / wait) % spec.focusFrames);
    }
    return 0;
}

// Title menu focus: hover dominates while the pointer is on an item; leaving
// the item area clears highlight unless keyboard Up/Down is actively driving
// focus. Clicking an item never persists a sticky focus index.
struct TitleFocusState {
    int keyIndex = -1;
    int activeIndex = -1;

    void reset() {
        keyIndex = -1;
        activeIndex = -1;
    }

    void onMouseActivity() { keyIndex = -1; }

    void onKeyUp(int menuCount) {
        if (menuCount <= 0) {
            activeIndex = -1;
            return;
        }
        keyIndex = (keyIndex <= 0 ? menuCount : keyIndex) - 1;
        activeIndex = keyIndex;
    }

    void onKeyDown(int menuCount) {
        if (menuCount <= 0) {
            activeIndex = -1;
            return;
        }
        keyIndex = (keyIndex + 1) % menuCount;
        activeIndex = keyIndex;
    }

    void update(int hoveredTitle) {
        if (hoveredTitle >= 0) {
            keyIndex = -1;
            activeIndex = hoveredTitle;
        } else {
            activeIndex = keyIndex;
        }
    }
};

// Title button press lifecycle measured from the retail Title menu:
//   left mouse down on item -> that item stays green (frame 2) for the whole
//   hold, even if the cursor leaves the item; release over the same item
//   triggers its action on release, release elsewhere cancels. Hover/focus
//   state is separate, so a canceled press returns to normal hover rules.
struct TitlePressState {
    int pressedIndex = -1;

    bool isPressed() const { return pressedIndex >= 0; }

    void press(int itemIndex) { pressedIndex = itemIndex >= 0 ? itemIndex : -1; }

    int release(int hoveredTitle) {
        const int action =
            pressedIndex >= 0 && pressedIndex == hoveredTitle ? pressedIndex : -1;
        pressedIndex = -1;
        return action;
    }

    void cancel() { pressedIndex = -1; }

    int visualIndex(int hoveredIndex) const {
        return pressedIndex >= 0 ? pressedIndex : hoveredIndex;
    }

    bool pressedForVisual(int itemIndex) const {
        return pressedIndex >= 0 && pressedIndex == itemIndex;
    }
};

inline constexpr MenuButtonFrameSpec kTitleButtonFrameSpec{1, 1, 0, 8};
inline constexpr MenuButtonFrameSpec kSongButtonFrameSpec{3, 1, 1, 4};
inline constexpr MenuButtonFrameSpec kSongExitFrameSpec{1, 1, 1, 4};

} // namespace sr::app
