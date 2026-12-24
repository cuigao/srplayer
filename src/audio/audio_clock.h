#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace sr::audio {

// Audio playback and integer word clock.
//
// The playback cursor is the authoritative chart time. Rendering may run at
// any refresh rate; note positions must use positionTicks()/positionSeconds().
class AudioClock {
public:
    AudioClock();
    ~AudioClock();

    AudioClock(const AudioClock&) = delete;
    AudioClock& operator=(const AudioClock&) = delete;

    bool load(const std::filesystem::path& path, std::string* error = nullptr);
    bool loadSilence(double seconds, std::uint32_t sampleRate = 48000,
                     std::uint32_t channels = 2, std::string* error = nullptr);
    bool loadSamples(const std::filesystem::path& directory, std::string* error = nullptr);
    void playSample(const std::string& name);
    void setMusicVolume(float volume);
    void setSampleVolume(float volume);
    void setPlaybackRate(float rate);
    bool isPitchPreserving() const;
    bool startDevice(std::string* error = nullptr);
    void stop();

    void play();
    void pause();
    void toggle();
    bool isPlaying() const;
    bool isReady() const;

    void seekSeconds(double seconds);
    double durationSeconds() const;
    double positionSeconds() const;
    std::int64_t positionTicks(int tickRate = 88200) const;
    // Audio-callback anchor for the write cursor: the cursor value and the
    // monotonic timestamp (AudioClock::monotonicSeconds domain) when the last
    // callback published it. Returns false before the first callback.
    bool positionAnchor(bool audible, int tickRate,
                        std::int64_t& words, double& seconds) const;
    static double monotonicSeconds();
    // Write cursor minus one output period: closer to what the device is
    // actually playing. positionSeconds/Ticks remain the write position.
    double outputLatencySeconds() const;
    double playPositionSeconds() const;
    std::int64_t playPositionTicks(int tickRate = 88200) const;

    // Explicit clock-chain names. "submitted" is the cursor handed to the
    // audio device; "audible" subtracts the device buffer estimate.
    double submittedSeconds() const { return positionSeconds(); }
    std::int64_t submittedTicks(int tickRate = 88200) const {
        return positionTicks(tickRate);
    }
    double audibleSeconds() const { return playPositionSeconds(); }
    std::int64_t audibleTicks(int tickRate = 88200) const {
        return playPositionTicks(tickRate);
    }
    double bufferLatencySeconds() const { return outputLatencySeconds(); }
    // Pure device-cursor helpers used by submitted/audible clocks and tests.
    static std::uint64_t audibleFrames(std::uint64_t cursorFrames,
                                       std::uint64_t latencyFrames) {
        return cursorFrames > latencyFrames ? cursorFrames - latencyFrames : 0;
    }
    static std::int64_t ticksFromFrames(std::uint64_t frames,
                                        std::uint32_t sampleRate,
                                        int tickRate = 88200) {
        if (sampleRate == 0) {
            return 0;
        }
        return static_cast<std::int64_t>(
            (frames * static_cast<std::uint64_t>(tickRate)) / sampleRate);
    }
    std::uint32_t sampleRate() const;
    std::size_t sampleCount() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace sr::audio
