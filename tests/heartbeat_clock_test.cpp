#include "game/heartbeat_clock.h"

#include <cstdint>
#include <iostream>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

int consumeSecond(sr::game::HeartbeatMode mode, sr::game::TimerSource source,
                  int hz) {
    sr::game::HeartbeatClock clock;
    clock.setMode(mode);
    clock.setTimerSource(source);
    clock.reset(0.0);
    int ticks = 0;
    for (int i = 1; i <= hz; ++i) {
        const double now = static_cast<double>(i) / hz;
        ticks += clock.advance(now, 1.0 / hz);
    }
    return ticks;
}

} // namespace

int main() {
    using sr::game::HeartbeatClock;
    using sr::game::HeartbeatMode;
    using sr::game::TimerSource;

    // Legacy offsets.
    {
        std::int64_t first = 0;
        std::int64_t second = 0;
        std::int64_t third = 0;
        HeartbeatClock::legacyOffsetsUs(HeartbeatMode::Legacy5, first, second, third);
        expect(first == 30000 && second == 65000 && third == 100000,
               "legacy5 offsets are 30/65/100 ms");
        HeartbeatClock::legacyOffsetsUs(HeartbeatMode::Legacy10, first, second, third);
        expect(first == 30000 && second == 60000 && third == 100000,
               "legacy10 offsets are 30/60/100 ms");
    }

    // Exact nominal legacy5 schedule.
    {
        HeartbeatClock clock;
        clock.setMode(HeartbeatMode::Legacy5);
        clock.setTimerSource(TimerSource::Simulated);
        clock.reset(0.0);
        expect(clock.advance(0.029, 0.0) == 0, "no tick before 30 ms");
        expect(clock.advance(0.030, 0.0) == 1, "tick at 30 ms");
        expect(clock.advance(0.064, 0.0) == 0, "no tick before 65 ms");
        expect(clock.advance(0.065, 0.0) == 1, "tick at 65 ms");
        expect(clock.advance(0.099, 0.0) == 0, "no tick before 100 ms");
        expect(clock.advance(0.100, 0.0) == 1, "tick at 100 ms");
        expect(clock.advance(0.130, 0.0) == 1, "next tick at 130 ms");
    }

    // One second at different frame rates.
    {
        expect(consumeSecond(HeartbeatMode::Legacy5, TimerSource::Simulated, 30) == 30,
               "legacy5 30 Hz second");
        expect(consumeSecond(HeartbeatMode::Legacy5, TimerSource::Simulated, 60) == 30,
               "legacy5 60 Hz second");
        expect(consumeSecond(HeartbeatMode::Legacy5, TimerSource::Simulated, 144) == 30,
               "legacy5 144 Hz second");
        expect(consumeSecond(HeartbeatMode::Legacy10, TimerSource::Simulated, 60) == 30,
               "legacy10 60 Hz second");
        expect(consumeSecond(HeartbeatMode::Smooth30, TimerSource::Simulated, 60) == 30,
               "smooth30 60 Hz second");
        expect(consumeSecond(HeartbeatMode::Render30, TimerSource::Simulated, 60) == 30,
               "render30 60 Hz second");
        expect(consumeSecond(HeartbeatMode::Render30, TimerSource::Simulated, 144) == 30,
               "render30 144 Hz second");
    }

    if (failures != 0) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "heartbeat clock ok\n";
    return 0;
}
