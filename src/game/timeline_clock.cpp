#include "game/timeline_clock.h"

#include <algorithm>
#include <cmath>

namespace sr::game {

void TimelineClock::reset(std::int64_t rawWords) {
    rawWords = std::max<std::int64_t>(0, rawWords);
    if (mode_ == ClockMode::Precise) {
        loWords_ = rawWords;
        nowWords_ = rawWords;
        return;
    }
    nowWords_ = quantizeOriginal(rawWords);
    loWords_ = nowWords_;
}

std::int64_t TimelineClock::quantizeOriginal(std::int64_t rawWords) {
    if (rawWords <= 0) {
        return 0;
    }
    // The retail stream position is biased by +2 words (4 bytes) after the
    // first bucket; align the clone's word clock with the original traces.
    return (rawWords / kOriginalQuantumWords) * kOriginalQuantumWords + 2;
}

std::int64_t TimelineClock::timerWordsFromMs(std::int64_t elapsedMs) {
    elapsedMs = std::max<std::int64_t>(0, elapsedMs);
    return elapsedMs * 88 + elapsedMs / 5;
}

bool TimelineClock::needsUpdate(std::int64_t rawWords, int deltaTicks) const {
    if (mode_ == ClockMode::Precise) {
        return true;
    }
    if (deltaTicks > 0) {
        return true;
    }
    return quantizeOriginal(std::max<std::int64_t>(0, rawWords)) != nowWords_;
}

void TimelineClock::advance(std::int64_t rawWords, int deltaTicks) {
    rawWords = std::max<std::int64_t>(0, rawWords);
    if (mode_ == ClockMode::Precise) {
        loWords_ = rawWords;
        nowWords_ = rawWords;
        return;
    }
    const auto now = quantizeOriginal(rawWords);
    if (deltaTicks <= 0 && now == nowWords_) {
        return;
    }
    nowWords_ = now;
    if (deltaTicks > 0) {
        loWords_ = now;
    }
    if (loWords_ > nowWords_) {
        loWords_ = nowWords_;
    }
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

} // namespace sr::game
