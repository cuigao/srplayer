#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include "audio/audio_clock.h"

#include "audio/time_stretch.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

extern "C" int stb_vorbis_decode_filename(const char* filename, int* channels,
                                           int* sample_rate, short** output);

namespace sr::audio {
namespace {

struct DecodedAudio {
    std::vector<float> samples;
    std::uint32_t sampleRate = 0;
    std::uint32_t channels = 0;
};

void setError(std::string* error, const std::string& message) {
    if (error != nullptr) {
        *error = message;
    }
}

std::string maError(ma_result result) {
    const char* text = ma_result_description(result);
    return text != nullptr ? text : "unknown miniaudio error";
}

bool decodeAudio(const std::filesystem::path& path, DecodedAudio& decoded,
                 std::string* error) {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (extension == ".ogg") {
        int channels = 0;
        int sampleRate = 0;
        short* output = nullptr;
        const int frames =
            stb_vorbis_decode_filename(path.string().c_str(), &channels, &sampleRate, &output);
        if (frames < 0 || output == nullptr || channels <= 0 || sampleRate <= 0) {
            setError(error, "cannot decode Ogg Vorbis: " + path.string());
            return false;
        }
        decoded.channels = static_cast<std::uint32_t>(channels);
        decoded.sampleRate = static_cast<std::uint32_t>(sampleRate);
        decoded.samples.resize(static_cast<std::size_t>(frames) * decoded.channels);
        for (std::size_t i = 0; i < decoded.samples.size(); ++i) {
            decoded.samples[i] = static_cast<float>(output[i]) / 32768.0f;
        }
        std::free(output);
        return true;
    }

    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
    ma_decoder decoder{};
    const ma_result init = ma_decoder_init_file(path.string().c_str(), &config, &decoder);
    if (init != MA_SUCCESS) {
        setError(error, "cannot open audio " + path.string() + ": " + maError(init));
        return false;
    }
    decoded.channels = decoder.outputChannels;
    decoded.sampleRate = decoder.outputSampleRate;
    ma_uint64 length = 0;
    if (ma_decoder_get_length_in_pcm_frames(&decoder, &length) != MA_SUCCESS || length == 0) {
        length = static_cast<ma_uint64>(decoder.outputSampleRate) * 60;
    }
    decoded.samples.resize(static_cast<std::size_t>(length) * decoded.channels);
    ma_uint64 read = 0;
    const ma_result result =
        ma_decoder_read_pcm_frames(&decoder, decoded.samples.data(), length, &read);
    ma_decoder_uninit(&decoder);
    if (result != MA_SUCCESS && result != MA_AT_END) {
        setError(error, "cannot read audio " + path.string() + ": " + maError(result));
        return false;
    }
    decoded.samples.resize(static_cast<std::size_t>(read) * decoded.channels);
    return true;
}

DecodedAudio convertFormat(const DecodedAudio& source, std::uint32_t targetRate,
                           std::uint32_t targetChannels) {
    if (source.channels == 0 || source.sampleRate == 0) {
        return {};
    }
    const std::uint64_t sourceFrames = source.samples.size() / source.channels;
    const std::uint64_t targetFrames =
        sourceFrames * targetRate / source.sampleRate;

    DecodedAudio result;
    result.sampleRate = targetRate;
    result.channels = targetChannels;
    result.samples.resize(static_cast<std::size_t>(targetFrames) * targetChannels);

    for (std::uint64_t frame = 0; frame < targetFrames; ++frame) {
        const double sourcePosition =
            static_cast<double>(frame) * source.sampleRate / targetRate;
        const auto index = static_cast<std::uint64_t>(sourcePosition);
        const auto next = std::min<std::uint64_t>(index + 1, sourceFrames - 1);
        const float fraction = static_cast<float>(sourcePosition - index);
        for (std::uint32_t channel = 0; channel < targetChannels; ++channel) {
            const std::uint32_t sourceChannel =
                channel < source.channels ? channel : (source.channels == 1 ? 0 : channel % source.channels);
            const float a = source.samples[index * source.channels + sourceChannel];
            const float b = source.samples[next * source.channels + sourceChannel];
            result.samples[frame * targetChannels + channel] = a + (b - a) * fraction;
        }
    }
    return result;
}

std::string stemLower(const std::filesystem::path& path) {
    std::string stem = path.stem().string();
    std::transform(stem.begin(), stem.end(), stem.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return stem;
}

std::uint64_t steadyNowNs() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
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
    std::uint64_t outputLatencyFrames = 0;

    struct Voice {
        const DecodedAudio* sample = nullptr;
        std::size_t cursor = 0;
        float gain = 1.0f;
    };

    std::map<std::string, DecodedAudio> sampleBank;
    std::mutex voiceMutex;
    std::vector<Voice> voices;

    std::atomic<std::uint64_t> cursor{0};
    // Seqlock-protected callback cursor anchor: writes happen only on the
    // audio callback thread; readers retry if a write overlaps.
    std::atomic<std::uint64_t> anchorSeq{0};
    std::atomic<std::uint64_t> anchorFrames{0};
    std::atomic<std::uint64_t> anchorTimeNs{0};
    std::atomic<bool> playing{false};
    std::atomic<float> musicVolume{1.0f};
    std::atomic<float> sampleVolume{1.0f};
    std::atomic<float> playbackRate{1.0f};

    // Pitch-preserving time stretch for non-1.0 playback speed. Only touched by
    // the audio thread; the UI asks for a re-align through `seekRequest`.
    TimeStretch stretch;
    std::atomic<bool> stretchReady{false};
    std::atomic<std::uint64_t> seekRequest{static_cast<std::uint64_t>(-1)};

    void publishCallbackCursor(std::uint64_t frames) {
        const std::uint64_t seq = anchorSeq.load(std::memory_order_relaxed);
        anchorSeq.store(seq + 1, std::memory_order_release);
        anchorFrames.store(frames, std::memory_order_relaxed);
        anchorTimeNs.store(steadyNowNs(), std::memory_order_relaxed);
        anchorSeq.store(seq + 2, std::memory_order_release);
    }

    void storeCallbackCursor(std::uint64_t frames) {
        cursor.store(frames, std::memory_order_relaxed);
        publishCallbackCursor(frames);
    }

    bool readCallbackAnchor(std::uint64_t& frames, double& seconds) const {
        for (int attempt = 0; attempt < 8; ++attempt) {
            const std::uint64_t seq1 = anchorSeq.load(std::memory_order_acquire);
            if ((seq1 & 1U) != 0U) {
                continue;
            }
            const std::uint64_t f = anchorFrames.load(std::memory_order_relaxed);
            const std::uint64_t t = anchorTimeNs.load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            const std::uint64_t seq2 = anchorSeq.load(std::memory_order_acquire);
            if (seq1 == seq2) {
                frames = f;
                seconds = static_cast<double>(t) / 1e9;
                return seq1 != 0;
            }
        }
        return false;
    }

    static void dataCallback(ma_device* device, void* output, const void* input,
                             ma_uint32 frameCount) {
        (void)input;
        auto* self = static_cast<Impl*>(device->pUserData);
        auto* out = static_cast<float*>(output);
        const std::uint64_t requested =
            static_cast<std::uint64_t>(frameCount) * self->channels;
        std::memset(out, 0, static_cast<std::size_t>(requested) * sizeof(float));

        if (self->playing.load(std::memory_order_relaxed)) {
            const std::uint64_t pendingSeek = self->seekRequest.exchange(
                static_cast<std::uint64_t>(-1), std::memory_order_relaxed);
            if (pendingSeek != static_cast<std::uint64_t>(-1)) {
                self->storeCallbackCursor(pendingSeek);
                if (self->stretchReady.load(std::memory_order_relaxed)) {
                    self->stretch.seek(pendingSeek, self->samples.data(), self->frameCount,
                                       self->playbackRate.load(std::memory_order_relaxed));
                }
            }

            const std::uint64_t current = self->cursor.load(std::memory_order_relaxed);
            const float rate =
                std::clamp(self->playbackRate.load(std::memory_order_relaxed), 0.25f, 2.0f);
            const float gain = self->musicVolume.load(std::memory_order_relaxed);

            if (rate == 1.0f || !self->stretchReady.load(std::memory_order_relaxed)) {
                if (rate == 1.0f) {
                    const std::uint64_t remaining =
                        current < self->frameCount ? self->frameCount - current : 0;
                    const std::uint64_t availableFrames =
                        (std::min)(static_cast<std::uint64_t>(frameCount), remaining);
                    const std::uint64_t availableSamples = availableFrames * self->channels;
                    if (availableSamples > 0) {
                        std::memcpy(out, self->samples.data() + current * self->channels,
                                    static_cast<std::size_t>(availableSamples) * sizeof(float));
                        for (std::uint64_t i = 0; i < availableSamples; ++i) {
                            out[i] *= gain;
                        }
                        self->storeCallbackCursor(current + availableFrames);
                    }
                    if (availableSamples < requested) {
                        self->playing.store(false, std::memory_order_relaxed);
                    }
                } else {
                    // Fallback when the stretcher is unavailable: resampling, which
                    // changes pitch.
                    for (ma_uint32 frame = 0; frame < frameCount; ++frame) {
                        const double sourcePosition = static_cast<double>(current) +
                                                      static_cast<double>(frame) * rate;
                        if (sourcePosition >= static_cast<double>(self->frameCount)) {
                            break;
                        }
                        const auto index = static_cast<std::uint64_t>(sourcePosition);
                        const auto next = (std::min)(index + 1, self->frameCount - 1);
                        const float fraction = static_cast<float>(sourcePosition - index);
                        for (std::uint32_t channel = 0; channel < self->channels; ++channel) {
                            const float a =
                                self->samples[index * self->channels + channel];
                            const float b =
                                self->samples[next * self->channels + channel];
                            out[frame * self->channels + channel] =
                                (a + (b - a) * fraction) * gain;
                        }
                    }
                    const auto advance = static_cast<std::uint64_t>(
                        std::llround(static_cast<double>(frameCount) * rate));
                    const auto nextCursor = (std::min)(self->frameCount, current + advance);
                    self->storeCallbackCursor(nextCursor);
                    if (nextCursor >= self->frameCount) {
                        self->playing.store(false, std::memory_order_relaxed);
                    }
                }
            } else {
                std::uint64_t advancing = current;
                self->stretch.process(advancing, self->samples.data(), self->frameCount, rate, out,
                                      static_cast<std::size_t>(frameCount), gain);
                self->storeCallbackCursor(advancing);
                if (advancing >= self->frameCount) {
                    self->playing.store(false, std::memory_order_relaxed);
                }
            }
        }

        const float sampleGain = self->sampleVolume.load(std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(self->voiceMutex);
        for (auto it = self->voices.begin(); it != self->voices.end();) {
            const Voice& voice = *it;
            if (voice.sample == nullptr || voice.sample->channels != self->channels) {
                it = self->voices.erase(it);
                continue;
            }
            const std::size_t totalFrames = voice.sample->samples.size() / self->channels;
            const std::size_t available =
                std::min<std::size_t>(
                    frameCount, totalFrames - (std::min)(voice.cursor, totalFrames));
            for (std::size_t frame = 0; frame < available; ++frame) {
                for (std::uint32_t channel = 0; channel < self->channels; ++channel) {
                    out[frame * self->channels + channel] +=
                        voice.sample->samples[(voice.cursor + frame) * self->channels + channel] *
                        voice.gain * sampleGain;
                }
            }
            it->cursor += available;
            if (it->cursor >= totalFrames) {
                it = self->voices.erase(it);
            } else {
                ++it;
            }
        }
        for (std::uint64_t i = 0; i < requested; ++i) {
            out[i] = std::clamp(out[i], -1.0f, 1.0f);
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

    DecodedAudio decoded;
    if (!decodeAudio(path, decoded, error)) {
        return false;
    }
    impl_->samples = std::move(decoded.samples);
    impl_->channels = decoded.channels;
    impl_->sampleRate = decoded.sampleRate;
    impl_->frameCount = impl_->channels > 0 ? impl_->samples.size() / impl_->channels : 0;

    if (impl_->channels == 0 || impl_->sampleRate == 0 || impl_->frameCount == 0) {
        setError(error, "decoded audio is empty: " + path.string());
        return false;
    }
    const bool stretchReady = impl_->stretch.prepare(impl_->channels, impl_->sampleRate);
    impl_->stretchReady.store(stretchReady);
    impl_->seekRequest.store(0);
    return true;
}

bool AudioClock::loadSilence(double seconds, std::uint32_t sampleRate,
                             std::uint32_t channels, std::string* error) {
    if (seconds <= 0.0 || sampleRate == 0 || channels == 0) {
        setError(error, "invalid silence configuration");
        return false;
    }
    stop();
    impl_->sampleRate = sampleRate;
    impl_->channels = channels;
    impl_->frameCount = static_cast<std::uint64_t>(seconds * sampleRate);
    impl_->samples.assign(static_cast<std::size_t>(impl_->frameCount) * channels, 0.0f);
    impl_->cursor.store(0);
    impl_->playing.store(false);
    return true;
}

bool AudioClock::loadSamples(const std::filesystem::path& directory, std::string* error) {
    if (impl_ == nullptr || impl_->sampleRate == 0 || impl_->channels == 0) {
        setError(error, "audio must be loaded before samples");
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(impl_->voiceMutex);
        impl_->voices.clear();
        impl_->sampleBank.clear();
    }
    if (!std::filesystem::exists(directory)) {
        return true;
    }

    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        std::string extension = entry.path().extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (extension != ".ogg" && extension != ".wav") {
            continue;
        }
        DecodedAudio decoded;
        std::string sampleError;
        if (!decodeAudio(entry.path(), decoded, &sampleError)) {
            continue;
        }
        DecodedAudio converted = convertFormat(decoded, impl_->sampleRate, impl_->channels);
        if (!converted.samples.empty()) {
            std::lock_guard<std::mutex> lock(impl_->voiceMutex);
            impl_->sampleBank[stemLower(entry.path())] = std::move(converted);
        }
    }
    return true;
}

void AudioClock::playSample(const std::string& name) {
    if (impl_ == nullptr) {
        return;
    }
    std::string key = name;
    std::transform(key.begin(), key.end(), key.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::lock_guard<std::mutex> lock(impl_->voiceMutex);
    const auto it = impl_->sampleBank.find(key);
    if (it == impl_->sampleBank.end() || it->second.samples.empty()) {
        return;
    }
    impl_->voices.push_back(Impl::Voice{&it->second, 0, 1.0f});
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
    {
        const auto period = impl_->device.playback.internalPeriodSizeInFrames;
        const auto periods = impl_->device.playback.internalPeriods;
        impl_->outputLatencyFrames =
            static_cast<std::uint64_t>(period) *
            static_cast<std::uint64_t>(periods > 0 ? periods : 1);
        std::fprintf(stderr,
                     "audio: period=%u frames periods=%u buffer=%u frames\n",
                     period, periods, period * periods);
    }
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
    const auto target = (std::min)(frame, impl_->frameCount);
    impl_->cursor.store(target);
    impl_->seekRequest.store(target);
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
    return ticksFromFrames(cursor, impl_->sampleRate, tickRate);
}

bool AudioClock::positionAnchor(bool audible, int tickRate,
                                std::int64_t& words, double& seconds) const {
    if (impl_ == nullptr || impl_->sampleRate == 0) {
        return false;
    }
    std::uint64_t frames = 0;
    double timeSeconds = 0.0;
    if (!impl_->readCallbackAnchor(frames, timeSeconds)) {
        return false;
    }
    const auto position = audible
                              ? audibleFrames(frames, impl_->outputLatencyFrames)
                              : frames;
    words = ticksFromFrames(position, impl_->sampleRate, tickRate);
    seconds = timeSeconds;
    return true;
}

double AudioClock::monotonicSeconds() {
    return static_cast<double>(steadyNowNs()) / 1e9;
}

double AudioClock::outputLatencySeconds() const {
    if (impl_ == nullptr || impl_->sampleRate == 0) {
        return 0.0;
    }
    return static_cast<double>(impl_->outputLatencyFrames) /
           static_cast<double>(impl_->sampleRate);
}

double AudioClock::playPositionSeconds() const {
    if (impl_ == nullptr || impl_->sampleRate == 0) {
        return 0.0;
    }
    const auto cursor = impl_->cursor.load();
    const auto position = audibleFrames(cursor, impl_->outputLatencyFrames);
    return static_cast<double>(position) / static_cast<double>(impl_->sampleRate);
}

std::int64_t AudioClock::playPositionTicks(int tickRate) const {
    if (impl_ == nullptr || impl_->sampleRate == 0) {
        return 0;
    }
    const auto cursor = impl_->cursor.load();
    const auto position = audibleFrames(cursor, impl_->outputLatencyFrames);
    return ticksFromFrames(position, impl_->sampleRate, tickRate);
}

std::uint32_t AudioClock::sampleRate() const {
    return impl_ != nullptr ? impl_->sampleRate : 0;
}

std::size_t AudioClock::sampleCount() const {
    if (impl_ == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(impl_->voiceMutex);
    return impl_->sampleBank.size();
}

void AudioClock::setMusicVolume(float volume) {
    if (impl_ != nullptr) {
        impl_->musicVolume.store(std::clamp(volume, 0.0f, 2.0f));
    }
}

void AudioClock::setSampleVolume(float volume) {
    if (impl_ != nullptr) {
        impl_->sampleVolume.store(std::clamp(volume, 0.0f, 2.0f));
    }
}

void AudioClock::setPlaybackRate(float rate) {
    if (impl_ != nullptr) {
        const float clamped = std::clamp(rate, 0.25f, 2.0f);
        const float previous = impl_->playbackRate.exchange(clamped);
        if (previous != clamped) {
            // Re-align the stretcher at the current position so that a rate
            // change (or leaving the 1.0 fast path) does not shift the timeline.
            impl_->seekRequest.store(impl_->cursor.load());
        }
    }
}

bool AudioClock::isPitchPreserving() const {
    return impl_ != nullptr && impl_->stretchReady.load();
}

} // namespace sr::audio
