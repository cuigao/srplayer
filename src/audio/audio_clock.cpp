#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include "audio/audio_clock.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

extern "C" int stb_vorbis_decode_filename(const char* filename, int* channels,
                                           int* sample_rate, short** output);

namespace sr::audio {
namespace {

void setError(std::string* error, const std::string& message) {
    if (error != nullptr) {
        *error = message;
    }
}

std::string maError(ma_result result) {
    const char* text = ma_result_description(result);
    return text != nullptr ? text : "unknown miniaudio error";
}

} // namespace

struct AudioClock::Impl {
    ma_device device{};
    bool deviceInitialized = false;
    bool deviceStarted = false;

    std::vector<float> samples;
    std::uint32_t sampleRate = 0;
    std::uint32_t channels = 0;
    std::uint64_t frameCount = 0;

    std::atomic<std::uint64_t> cursor{0};
    std::atomic<bool> playing{false};

    static void dataCallback(ma_device* device, void* output, const void* input,
                             ma_uint32 frameCount) {
        (void)input;
        auto* self = static_cast<Impl*>(device->pUserData);
        auto* out = static_cast<float*>(output);
        const std::uint64_t requested =
            static_cast<std::uint64_t>(frameCount) * self->channels;

        if (!self->playing.load(std::memory_order_relaxed)) {
            std::memset(out, 0, static_cast<std::size_t>(requested) * sizeof(float));
            return;
        }

        const std::uint64_t current = self->cursor.load(std::memory_order_relaxed);
        const std::uint64_t remaining = current < self->frameCount ? self->frameCount - current : 0;
        const std::uint64_t availableFrames =
            std::min<std::uint64_t>(frameCount, remaining);
        const std::uint64_t availableSamples = availableFrames * self->channels;

        if (availableSamples > 0) {
            std::memcpy(out, self->samples.data() + current * self->channels,
                        static_cast<std::size_t>(availableSamples) * sizeof(float));
            self->cursor.store(current + availableFrames, std::memory_order_relaxed);
        }
        if (availableSamples < requested) {
            std::memset(out + availableSamples, 0,
                        static_cast<std::size_t>(requested - availableSamples) * sizeof(float));
            self->playing.store(false, std::memory_order_relaxed);
        }
    }
};

AudioClock::AudioClock() : impl_(std::make_unique<Impl>()) {}

AudioClock::~AudioClock() {
    stop();
}

bool AudioClock::load(const std::filesystem::path& path, std::string* error) {
    stop();
    impl_->samples.clear();
    impl_->sampleRate = 0;
    impl_->channels = 0;
    impl_->frameCount = 0;
    impl_->cursor.store(0);
    impl_->playing.store(false);

    const std::string extension = path.extension().string();
    std::string lower = extension;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    if (lower == ".ogg") {
        int channels = 0;
        int sampleRate = 0;
        short* decoded = nullptr;
        const int frames =
            stb_vorbis_decode_filename(path.string().c_str(), &channels, &sampleRate, &decoded);
        if (frames < 0 || decoded == nullptr || channels <= 0 || sampleRate <= 0) {
            setError(error, "cannot decode Ogg Vorbis: " + path.string());
            return false;
        }
        impl_->channels = static_cast<std::uint32_t>(channels);
        impl_->sampleRate = static_cast<std::uint32_t>(sampleRate);
        impl_->frameCount = static_cast<std::uint64_t>(frames);
        impl_->samples.resize(static_cast<std::size_t>(frames) * impl_->channels);
        for (std::size_t i = 0; i < impl_->samples.size(); ++i) {
            impl_->samples[i] = static_cast<float>(decoded[i]) / 32768.0f;
        }
        std::free(decoded);
    } else {
        ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
        ma_decoder decoder{};
        const ma_result init = ma_decoder_init_file(path.string().c_str(), &config, &decoder);
        if (init != MA_SUCCESS) {
            setError(error, "cannot open audio " + path.string() + ": " + maError(init));
            return false;
        }
        impl_->channels = decoder.outputChannels;
        impl_->sampleRate = decoder.outputSampleRate;
        ma_uint64 length = 0;
        if (ma_decoder_get_length_in_pcm_frames(&decoder, &length) != MA_SUCCESS || length == 0) {
            length = static_cast<ma_uint64>(decoder.outputSampleRate) * 60;
        }
        impl_->samples.resize(static_cast<std::size_t>(length) * impl_->channels);
        ma_uint64 read = 0;
        const ma_result result =
            ma_decoder_read_pcm_frames(&decoder, impl_->samples.data(), length, &read);
        ma_decoder_uninit(&decoder);
        if (result != MA_SUCCESS && result != MA_AT_END) {
            setError(error, "cannot read audio " + path.string() + ": " + maError(result));
            return false;
        }
        impl_->frameCount = read;
        impl_->samples.resize(static_cast<std::size_t>(read) * impl_->channels);
    }

    if (impl_->channels == 0 || impl_->sampleRate == 0 || impl_->frameCount == 0) {
        setError(error, "decoded audio is empty: " + path.string());
        return false;
    }
    return true;
}

bool AudioClock::startDevice(std::string* error) {
    if (impl_->deviceInitialized) {
        return true;
    }
    if (impl_->samples.empty()) {
        setError(error, "audio is not loaded");
        return false;
    }

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = impl_->channels;
    config.sampleRate = impl_->sampleRate;
    config.dataCallback = Impl::dataCallback;
    config.pUserData = impl_.get();

    const ma_result result = ma_device_init(nullptr, &config, &impl_->device);
    if (result != MA_SUCCESS) {
        setError(error, "cannot initialize audio device: " + maError(result));
        return false;
    }
    impl_->deviceInitialized = true;
    const ma_result startResult = ma_device_start(&impl_->device);
    if (startResult != MA_SUCCESS) {
        setError(error, "cannot start audio device: " + maError(startResult));
        ma_device_uninit(&impl_->device);
        impl_->deviceInitialized = false;
        return false;
    }
    impl_->deviceStarted = true;
    return true;
}

void AudioClock::stop() {
    if (impl_ == nullptr) {
        return;
    }
    impl_->playing.store(false);
    if (impl_->deviceInitialized) {
        ma_device_stop(&impl_->device);
        ma_device_uninit(&impl_->device);
        impl_->deviceInitialized = false;
        impl_->deviceStarted = false;
    }
}

void AudioClock::play() {
    if (impl_ != nullptr && impl_->deviceInitialized) {
        impl_->playing.store(true);
    }
}

void AudioClock::pause() {
    if (impl_ != nullptr) {
        impl_->playing.store(false);
    }
}

void AudioClock::toggle() {
    if (impl_ != nullptr && impl_->deviceInitialized) {
        impl_->playing.store(!impl_->playing.load());
    }
}

bool AudioClock::isPlaying() const {
    return impl_ != nullptr && impl_->playing.load();
}

bool AudioClock::isReady() const {
    return impl_ != nullptr && impl_->deviceInitialized;
}

void AudioClock::seekSeconds(double seconds) {
    if (impl_ == nullptr || impl_->sampleRate == 0) {
        return;
    }
    const double duration = durationSeconds();
    seconds = std::clamp(seconds, 0.0, duration);
    const auto frame = static_cast<std::uint64_t>(seconds * impl_->sampleRate);
    impl_->cursor.store((std::min)(frame, impl_->frameCount));
}

double AudioClock::durationSeconds() const {
    if (impl_ == nullptr || impl_->sampleRate == 0) {
        return 0.0;
    }
    return static_cast<double>(impl_->frameCount) / static_cast<double>(impl_->sampleRate);
}

double AudioClock::positionSeconds() const {
    if (impl_ == nullptr || impl_->sampleRate == 0) {
        return 0.0;
    }
    return static_cast<double>(impl_->cursor.load()) / static_cast<double>(impl_->sampleRate);
}

std::int64_t AudioClock::positionTicks(int tickRate) const {
    if (impl_ == nullptr || impl_->sampleRate == 0) {
        return 0;
    }
    const auto cursor = impl_->cursor.load();
    return static_cast<std::int64_t>(
        (cursor * static_cast<std::uint64_t>(tickRate)) / impl_->sampleRate);
}

std::uint32_t AudioClock::sampleRate() const {
    return impl_ != nullptr ? impl_->sampleRate : 0;
}

} // namespace sr::audio
