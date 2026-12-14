#pragma once

#include <cstdint>
#include <memory>

namespace sr::game {

enum class HeartbeatMode {
    Legacy5,   // 5 ms timer: ticks at 30 / 65 / 100 ms
    Legacy10,  // 10 ms timer: ticks at 30 / 60 / 100 ms
    Smooth30,  // uniform 1/30 s from the monotonic clock
    Render30,  // accumulate render dt into 30 Hz ticks
};

enum class TimerSource {
    Simulated, // deterministic nominal schedule
    Os,        // real multimedia timer where available
};

// Produces integer 30 Hz delta ticks for the Free Play flow, clef and HUD.
// Legacy modes reproduce the retail 100 ms, three-tick split. Precise modes use
// smooth30/render30 and never feed the judge clock.
class HeartbeatClock {
public:
    HeartbeatClock();
    ~HeartbeatClock();

    HeartbeatClock(const HeartbeatClock&) = delete;
    HeartbeatClock& operator=(const HeartbeatClock&) = delete;

    void setMode(HeartbeatMode mode);
    void setTimerSource(TimerSource source);
    HeartbeatMode mode() const;
    TimerSource timerSource() const;
    bool usingOsTimer() const;

    static bool osTimerSupported();

    // monotonicSeconds and deltaSeconds are both from the same monotonic clock.
    // deltaSeconds is only used by Render30.
    void reset(double monotonicSeconds);
    int advance(double monotonicSeconds, double deltaSeconds);

    // Nominal tick offsets in microseconds for the active legacy mode.
    // Useful for tests and diagnostics.
    static void legacyOffsetsUs(HeartbeatMode mode, std::int64_t& first,
                                std::int64_t& second, std::int64_t& third);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace sr::game
