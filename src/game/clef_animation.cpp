#include "game/clef_animation.h"

#include <algorithm>

namespace sr::game {

void ClefAnimation::trigger(ClefTrigger trigger) {
    switch (trigger) {
    case ClefTrigger::Perfect:
        level_ = kPerfectLevel;
        break;
    case ClefTrigger::Great:
        level_ = kGreatLevel;
        break;
    case ClefTrigger::Good:
    case ClefTrigger::Miss:
        level_ = kBadLevel;
        break;
    case ClefTrigger::Idle:
        level_ = kIdleLevel;
        break;
    }
    counter_ = 0;
}

void ClefAnimation::setLevel(int level) {
    level_ = std::clamp(level, 0, 6);
    counter_ = 0;
}

void ClefAnimation::update(int steps) {
    if (steps <= 0 || level_ == kIdleLevel) {
        return;
    }
    for (int i = 0; i < steps; ++i) {
        ++counter_;
        if (counter_ < kDecayTicks) {
            continue;
        }
        counter_ = 0;
        if (level_ < kIdleLevel) {
            ++level_;
        } else {
            --level_;
        }
        if (level_ == kIdleLevel) {
            return;
        }
    }
}

ClefSize ClefAnimation::sizeForLevel(int level) {
    level = std::clamp(level, 0, 6);
    const int delta = 6 - level;
    const int width = 2 * (63 - (delta * 42) / 8);
    const int height = 2 * (174 - (delta * 116) / 8);
    return ClefSize{width, height};
}

ClefSize ClefAnimation::size() const {
    return sizeForLevel(level_);
}

ClefPoint ClefAnimation::topLeft() const {
    const ClefSize s = size();
    return ClefPoint{kCenter.x - s.width / 2, kCenter.y - s.height / 2};
}

} // namespace sr::game
