#include "game/timeline_clock.h"

#include <algorithm>
#include <cmath>

namespace sr::game {

void TimelineClock::reset(std::int64_t) {
    lastScanWords_ = -1;
}

std::int64_t TimelineClock::quantizeOriginal(std::int64_t rawWords) {
    if (rawWords <= 0) {
        return 0;
    }
    return (rawWords / kOriginalQuantumWords) * kOriginalQuantumWords;
}

std::int64_t TimelineClock::wordsAt(std::int64_t anchorWords, double anchorSeconds,
                                    double targetSeconds, int tickRate,
                                    std::int64_t maxWords) {
    if (tickRate <= 0) {
        return 0;
    }
    const double words = static_cast<double>(anchorWords) +
                         (targetSeconds - anchorSeconds) *
                             static_cast<double>(tickRate);
    const auto rounded = static_cast<std::int64_t>(std::llround(words));
    if (targetSeconds < anchorSeconds) {
        return std::clamp<std::int64_t>(rounded, 0, anchorWords);
    }
    return std::clamp<std::int64_t>(rounded, anchorWords, std::max<std::int64_t>(0, maxWords));
}

TimelineClock::Sample TimelineClock::sample(std::int64_t rawWords, int deltaTicks) {
    rawWords = std::max<std::int64_t>(0, rawWords);

    if (mode_ == ClockMode::Precise) {
        lastScanWords_ = rawWords;
        return {rawWords, true, rawWords};
    }

    const auto judgeWords = quantizeOriginal(rawWords);
    const bool changed = judgeWords != lastScanWords_;
    const bool scanNow = changed || deltaTicks > 0;
    const auto loWords = lastScanWords_ >= 0 ? lastScanWords_ : judgeWords;
    if (scanNow) {
        lastScanWords_ = judgeWords;
    }
    return {judgeWords, scanNow, loWords};
}

} // namespace sr::game
