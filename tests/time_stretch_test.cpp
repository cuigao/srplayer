#include "audio/time_stretch.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr int kRate = 48000;
constexpr int kChannels = 2;
constexpr double kTwoPi = 6.28318530717958647692;
constexpr double kFrequency = 440.0;
constexpr int kSourceFrames = kRate * 2;

int failures = 0;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

double measureFrequency(const std::vector<float>& interleaved, std::size_t startFrame,
                        std::size_t frames) {
    int crossings = 0;
    float previous = interleaved[startFrame * kChannels];
    for (std::size_t i = 1; i < frames; ++i) {
        const float current = interleaved[(startFrame + i) * kChannels];
        if (previous <= 0.0f && current > 0.0f) {
            ++crossings;
        }
        previous = current;
    }
    return static_cast<double>(crossings) * static_cast<double>(kRate) /
           static_cast<double>(frames);
}

double rms(const std::vector<float>& interleaved, std::size_t startFrame, std::size_t frames) {
    double sum = 0.0;
    for (std::size_t i = 0; i < frames; ++i) {
        const double value = interleaved[(startFrame + i) * kChannels];
        sum += value * value;
    }
    return std::sqrt(sum / static_cast<double>(frames));
}

void runCase(sr::audio::TimeStretch& stretch, float rate) {
    stretch.prepare(kChannels, kRate);
    std::uint64_t cursor = 0;

    std::vector<float> source(static_cast<std::size_t>(kSourceFrames) * kChannels);
    for (int i = 0; i < kSourceFrames; ++i) {
        const float value =
            static_cast<float>(0.5 * std::sin(kTwoPi * kFrequency * i / kRate));
        source[static_cast<std::size_t>(i) * kChannels] = value;
        source[static_cast<std::size_t>(i) * kChannels + 1] = value;
    }

    stretch.seek(0, source.data(), static_cast<std::uint64_t>(kSourceFrames), rate);

    const int blockFrames = 480;
    const int wantedFrames = static_cast<int>(
        std::lround(static_cast<double>(kSourceFrames) / static_cast<double>(rate)));
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(wantedFrames) * kChannels);

    std::vector<float> block(static_cast<std::size_t>(blockFrames) * kChannels);
    int produced = 0;
    while (produced < wantedFrames) {
        const int count = std::min(blockFrames, wantedFrames - produced);
        stretch.process(cursor, source.data(), static_cast<std::uint64_t>(kSourceFrames), rate,
                        block.data(), static_cast<std::size_t>(count), 1.0f);
        out.insert(out.end(), block.begin(), block.begin() + static_cast<std::size_t>(count) * kChannels);
        produced += count;
    }

    const std::string tag = "rate " + std::to_string(rate);

    expect(rms(out, 0, 4800) > 0.1, tag + ": output starts with audio (seek aligned)");

    const std::size_t window = 48000;
    const std::size_t start = out.size() / kChannels / 2 - window / 2;
    const double frequency = measureFrequency(out, start, window);
    expect(std::abs(frequency - kFrequency) < 15.0,
           tag + ": frequency preserved (" + std::to_string(static_cast<int>(frequency)) + " Hz)");

    const double expectedCursor = static_cast<double>(kSourceFrames);
    const double relativeError = std::abs(static_cast<double>(cursor) - expectedCursor) / expectedCursor;
    expect(relativeError < 0.02, tag + ": cursor reached the end");
}

} // namespace

int main() {
    sr::audio::TimeStretch stretch;
    if (!stretch.prepare(kChannels, kRate)) {
        std::cout << "time_stretch_test: skipped (Signalsmith Stretch not available)\n";
        return 0;
    }

    runCase(stretch, 0.5f);
    runCase(stretch, 0.75f);
    runCase(stretch, 1.5f);
    runCase(stretch, 2.0f);

    if (failures == 0) {
        std::cout << "time_stretch_test: ok\n";
        return 0;
    }
    std::cerr << "time_stretch_test: " << failures << " failure(s)\n";
    return 1;
}
