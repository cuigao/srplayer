#pragma once

#include "window_target.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <future>

namespace srvision {

struct FrameView {
    const std::uint8_t* bgra = nullptr;
    int pitch = 0;
    int width = 0;
    int height = 0;
    int originX = 0;  // output coordinates in virtual desktop
    int originY = 0;
    long long qpc = 0;        // QueryPerformanceCounter after AcquireNextFrame
    long long presentQpc = 0; // DXGI LastPresentTime (may be 0)
};

// DXGI Desktop Duplication capture. The ROI argument is in virtual desktop
// coordinates and is only used to select/validate the output; callbacks receive
// the full output surface and its origin so the player crops client-relative
// regions itself.
class DxgiCapture {
public:
    using Callback = std::function<void(const FrameView&)>;

    DxgiCapture() = default;
    ~DxgiCapture();

    DxgiCapture(const DxgiCapture&) = delete;
    DxgiCapture& operator=(const DxgiCapture&) = delete;

    bool start(const RectI& absRoi, Callback callback, std::string& error);
    void stop();
    bool running() const { return running_.load(); }
    std::string error() const;

private:
    struct InitResult {
        bool ok = false;
        std::string error;
    };
    void run(std::shared_ptr<std::promise<InitResult>> init, int absCenterX, int absCenterY);
    void setError(const std::string& error);

    std::atomic<bool> running_{false};
    std::thread thread_;
    Callback callback_;
    mutable std::mutex errorMutex_;
    std::string error_;
};

} // namespace srvision
