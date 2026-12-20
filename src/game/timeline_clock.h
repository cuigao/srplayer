#pragma once

#include <cstdint>

namespace sr::game {

// How the judge clock is derived from the audio cursor.
//
// Original mirrors the retail build: the stream position is quantized to
// 882-word (10 ms) steps. The update gate is delta > 0 or a new position;
// buffered key events are consumed only on delta > 0, and the judge uses the
// [lo, now] window stored by the previous update.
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

    // The Original judge uses the window stored at the end of the previous
    // update: [loWords, nowWords]. It is captured before advance().
    struct Window {
        std::int64_t loWords = 0;
        std::int64_t nowWords = 0;
    };

    Window window() const { return {loWords_, nowWords_}; }

    // The retail update returns early when delta == 0 and the stream position
    // did not change (0x4518DD/0x4518E5). This is the scan gate.
    bool needsUpdate(std::int64_t rawWords, int deltaTicks) const;

    // Call after judging. now always follows the stream position; lo only
    // collapses to now on a delta tick (0x451FD7).
    void advance(std::int64_t rawWords, int deltaTicks);

    static std::int64_t quantizeOriginal(std::int64_t rawWords);

    // Retail MusicTimingMode = TIMER uses the multimedia timer's accumulated
    // milliseconds since entering Play: [app+0x328] * 88.2 words/ms
    // (0x45187E..0x4518A5: ms*88 + ms/5). WAVE is the default and reads the
    // audio stream position instead.
    static std::int64_t timerWordsFromMs(std::int64_t elapsedMs);

    // Maps a monotonic timestamp to audio words using an (anchorWords,
    // anchorSeconds) pair. Timestamps before the anchor are allowed so
    // timestamped input can be reordered; the result is clamped to
    // [0, maxWords].
    static std::int64_t wordsAt(std::int64_t anchorWords, double anchorSeconds,
                                double targetSeconds, int tickRate,
                                std::int64_t maxWords);

private:
    ClockMode mode_ = ClockMode::Original;
    std::int64_t loWords_ = 0;
    std::int64_t nowWords_ = 0;
};

} // namespace sr::game
