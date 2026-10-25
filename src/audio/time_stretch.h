#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace sr::audio {

// Pitch-preserving time stretch used by the trainer's playback speed control.
//
// Wraps Signalsmith Stretch (MIT, header-only). When the dependency is not
// available `prepare()` returns false and the caller falls back to plain
// resampling.
class TimeStretch {
public:
    TimeStretch();
    ~TimeStretch();

    TimeStretch(const TimeStretch&) = delete;
    TimeStretch& operator=(const TimeStretch&) = delete;

    bool prepare(std::uint32_t channels, std::uint32_t sampleRate);
    bool isReady() const;

    // Prepares the stretcher so that the next processed output is aligned to
    // source frame `start`. `source` is interleaved and `sourceFrames` long.
    void seek(std::uint64_t start, const float* source, std::uint64_t sourceFrames, float rate);

    // Produces `outFrames` interleaved frames, advancing `cursor` by the number
    // of source frames consumed.
    void process(std::uint64_t& cursor, const float* source, std::uint64_t sourceFrames,
                 float rate, float* out, std::size_t outFrames, float gain);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace sr::audio
