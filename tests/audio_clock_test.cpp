#include "audio/audio_clock.h"

#include <cstdint>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

} // namespace

int main() {
    using sr::audio::AudioClock;

    // Submitted (write cursor) vs audible (write cursor minus device buffer
    // latency) on 44.1 kHz and 48 kHz clocks.
    expect(AudioClock::ticksFromFrames(44100, 44100, 88200) == 88200,
           "1 s at 44.1 kHz is 88200 words");
    expect(AudioClock::ticksFromFrames(48000, 48000, 88200) == 88200,
           "1 s at 48 kHz is 88200 words");
    expect(AudioClock::ticksFromFrames(0, 44100, 88200) == 0,
           "zero frames is zero words");
    expect(AudioClock::ticksFromFrames(1234, 0, 88200) == 0,
           "zero sample rate yields zero words");

    // 20 ms buffer latency at 44.1 kHz = 882 frames; audible lags submitted by
    // exactly 1764 words at 88.2 kHz.
    const std::uint64_t latency = 882;
    const std::uint64_t cursor = 44100;
    expect(AudioClock::audibleFrames(cursor, latency) == 43218,
           "audible frames subtract buffer latency");
    expect(AudioClock::ticksFromFrames(AudioClock::audibleFrames(cursor, latency),
                                       44100, 88200) == 86436,
           "audible clock lags submitted by 1764 words");
    expect(AudioClock::ticksFromFrames(cursor, 44100, 88200) == 88200,
           "submitted clock is at cursor");
    expect(AudioClock::audibleFrames(100, 1000) == 0,
           "audible clock clamps at zero before latency elapses");

    // A-priori self-test with no audio device: silence load and seek are pure
    // cursor operations, so both clock views are testable without hardware.
    AudioClock clock;
    expect(clock.loadSilence(2.0, 48000, 2), "load 2 s silence");
    clock.seekSeconds(1.0);
    expect(clock.positionTicks(88200) == 88200, "write clock at 1.0 s");
    expect(clock.submittedTicks(88200) == 88200, "submitted alias");
    expect(clock.audibleTicks(88200) == 88200,
           "audible equals submitted when no device latency is active");
    expect(clock.bufferLatencySeconds() == 0.0, "no device latency before start");

    if (failures == 0) {
        std::cout << "audio_clock_test: ok\n";
    }
    return failures == 0 ? 0 : 1;
}
