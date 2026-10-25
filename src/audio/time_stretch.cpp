#include "audio/time_stretch.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#ifdef SR_HAVE_TIMESTRETCH
#include "signalsmith-stretch.h"
#endif

namespace sr::audio {

struct TimeStretch::Impl {
    std::uint32_t channels = 2;
    std::uint32_t sampleRate = 48000;
    bool ready = false;
    std::size_t capacity = 0;
    std::vector<float> input;   // planar: channel * capacity + frame
    std::vector<float> output;  // planar
    std::vector<float*> inputPointers;
    std::vector<float*> outputPointers;

#ifdef SR_HAVE_TIMESTRETCH
    signalsmith::stretch::SignalsmithStretch<float> stretcher;
#endif

    void ensureBuffers(std::uint32_t channelCount) {
        channels = channelCount;
        capacity = 0;
        inputPointers.resize(channels);
        outputPointers.resize(channels);
        reserve(8192);
    }

    void reserve(std::size_t frames) {
        if (frames <= capacity) {
            return;
        }
        capacity = frames;
        input.assign(static_cast<std::size_t>(channels) * capacity, 0.0f);
        output.assign(static_cast<std::size_t>(channels) * capacity, 0.0f);
        for (std::uint32_t c = 0; c < channels; ++c) {
            inputPointers[c] = input.data() + static_cast<std::size_t>(c) * capacity;
            outputPointers[c] = output.data() + static_cast<std::size_t>(c) * capacity;
        }
    }
};

TimeStretch::TimeStretch() : impl_(std::make_unique<Impl>()) {}
TimeStretch::~TimeStretch() = default;

bool TimeStretch::prepare(std::uint32_t channels, std::uint32_t sampleRate) {
    impl_->sampleRate = sampleRate;
    impl_->ensureBuffers(channels);
#ifdef SR_HAVE_TIMESTRETCH
    impl_->stretcher.presetDefault(static_cast<int>(channels), static_cast<float>(sampleRate));
    impl_->stretcher.setTransposeFactor(1.0f);
    impl_->ready = true;
    return true;
#else
    impl_->ready = false;
    return false;
#endif
}

bool TimeStretch::isReady() const {
    return impl_->ready;
}

void TimeStretch::seek(std::uint64_t start, const float* source, std::uint64_t sourceFrames,
                       float rate) {
    if (!impl_->ready) {
        return;
    }
#ifdef SR_HAVE_TIMESTRETCH
    impl_->stretcher.reset();
    const float clamped = std::clamp(rate, 0.25f, 2.0f);
    const int length = std::max(1, impl_->stretcher.outputSeekLength(clamped));
    impl_->reserve(static_cast<std::size_t>(length));
    const std::size_t channels = impl_->channels;

    for (std::size_t c = 0; c < channels; ++c) {
        float* channel = impl_->inputPointers[c];
        for (int i = 0; i < length; ++i) {
            const std::uint64_t frame = start + static_cast<std::uint64_t>(i);
            channel[i] = frame < sourceFrames
                             ? source[frame * channels + c]
                             : 0.0f;
        }
    }
    impl_->stretcher.outputSeek(impl_->inputPointers.data(), length);
#else
    (void)start;
    (void)source;
    (void)sourceFrames;
    (void)rate;
#endif
}

void TimeStretch::process(std::uint64_t& cursor, const float* source, std::uint64_t sourceFrames,
                          float rate, float* out, std::size_t outFrames, float gain) {
    if (!impl_->ready || outFrames == 0) {
        return;
    }
#ifdef SR_HAVE_TIMESTRETCH
    const std::size_t channels = impl_->channels;
    const float clamped = std::clamp(rate, 0.25f, 2.0f);
    std::size_t needed = static_cast<std::size_t>(
        std::llround(static_cast<double>(outFrames) * static_cast<double>(clamped)));
    impl_->reserve(std::max<std::size_t>(outFrames, needed));
    needed = std::min<std::size_t>(needed, impl_->capacity);

    for (std::size_t c = 0; c < channels; ++c) {
        float* channel = impl_->inputPointers[c];
        for (std::size_t i = 0; i < needed; ++i) {
            const std::uint64_t frame = cursor + i;
            channel[i] = frame < sourceFrames ? source[frame * channels + c] : 0.0f;
        }
    }

    impl_->stretcher.process(impl_->inputPointers.data(), static_cast<int>(needed),
                             impl_->outputPointers.data(), static_cast<int>(outFrames));

    for (std::size_t i = 0; i < outFrames; ++i) {
        for (std::size_t c = 0; c < channels; ++c) {
            out[i * channels + c] = impl_->outputPointers[c][i] * gain;
        }
    }
    cursor += needed;
#else
    (void)cursor;
    (void)source;
    (void)sourceFrames;
    (void)rate;
    (void)out;
    (void)outFrames;
    (void)gain;
#endif
}

} // namespace sr::audio
