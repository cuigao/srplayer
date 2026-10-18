#pragma once

#include <array>
#include <cstddef>

namespace sr::game {

enum class ClefTrigger {
    Perfect,
    Great,
    Good,
    Miss,
    Idle,
};

struct ClefSize {
    int width = 0;
    int height = 0;
};

struct ClefPoint {
    int x = 0;
    int y = 0;
};

// Mirrors TMusicUnit's GClef feedback animation:
//   level 6 = Perfect, 4 = Great, 0 = Good/Miss, 2 = idle.
//   level decays one step toward 2 every 4 update ticks.
//   At 60Hz rendering the feedback tick is 30Hz: 8 rendered frames per level.
//   native texture is 84x232 (level 2); level 6 is 126x348; level 0 is 64x174.
class ClefAnimation {
public:
    static constexpr int kIdleLevel = 2;
    static constexpr int kPerfectLevel = 6;
    static constexpr int kGreatLevel = 4;
    static constexpr int kBadLevel = 0;
    static constexpr int kDecayTicks = 4;

    // Screen-space center of the GClef panel:
    //   x = 261 + 126/2, y = 412 + 348/2.
    static constexpr ClefPoint kCenter{324, 586};

    ClefAnimation() = default;

    int level() const { return level_; }
    int counter() const { return counter_; }

    void trigger(ClefTrigger trigger);
    void update(int steps);

    // Test/reader helper: jump directly to a level and reset the tick counter.
    void setLevel(int level);

    ClefSize size() const;
    ClefPoint topLeft() const;

    static ClefSize sizeForLevel(int level);
    static constexpr std::size_t kLevelCount = 7;

private:
    int level_ = kIdleLevel;
    int counter_ = 0;
};

} // namespace sr::game
