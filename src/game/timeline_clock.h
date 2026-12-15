#pragma once

#include <cstdint>

namespace sr::game {

// How the judge clock is derived from the audio cursor.
//
// Original mirrors the retail build: the play cursor is quantized to 882-word
// (10 ms) steps and input is only consumed on a scan tick.
// Precise keeps the raw cursor; it is intended for the trainer and is opt-in.
enum class ClockMode {
    Original,
    Precise,
};

class TimelineClock {
public:
    static constexpr std::int64_t kOriginalQuantumWords = 882;

    void setMode(ClockMode mode) { mode_ = mode; }
    ClockMode mode() const { return mode_; }

    void reset(std::int64_t rawWords = 0);

    struct Sample {
        std::int64_t judgeWords = 0;
        bool scanNow = true;
        // Lower edge of the scan window. The Original judge measures the
        // distance to [loWords, judgeWords], not to judgeWords alone.
        std::int64_t loWords = 0;
    };

    // rawWords is the unquantized playback position.
    // deltaTicks is the 30 Hz logic delta for this frame (0 or more).
    Sample sample(std::int64_t rawWords, int deltaTicks);

    static std::int64_t quantizeOriginal(std::int64_t rawWords);

    // Maps a monotonic timestamp to audio words using an (anchorWords,
    // anchorSeconds) pair. Timestamps before the anchor are allowed so
    // timestamped input can be reordered; the result is clamped to
    // [0, maxWords].
    static std::int64_t wordsAt(std::int64_t anchorWords, double anchorSeconds,
                                double targetSeconds, int tickRate,
                                std::int64_t maxWords);

private:
    ClockMode mode_ = ClockMode::Original;
    std::int64_t lastScanWords_ = -1;
};

} // namespace sr::game
