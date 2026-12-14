#include "game/timeline_clock.h"

#include <algorithm>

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

TimelineClock::Sample TimelineClock::sample(std::int64_t rawWords, int deltaTicks) {
    rawWords = std::max<std::int64_t>(0, rawWords);

    if (mode_ == ClockMode::Precise) {
        lastScanWords_ = rawWords;
        return {rawWords, true};
    }

    const auto judgeWords = quantizeOriginal(rawWords);
    const bool changed = judgeWords != lastScanWords_;
    const bool scanNow = changed || deltaTicks > 0;
    if (scanNow) {
        lastScanWords_ = judgeWords;
    }
    return {judgeWords, scanNow};
}

} // namespace sr::game
