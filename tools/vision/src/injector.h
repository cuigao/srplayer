#pragma once

#include <windows.h>

#include <array>
#include <cstdint>
#include <string>

namespace srvision {

// Interception is loaded dynamically from an external DLL; no headers or import
// library from the driver project are required in this repository.
class Injector {
public:
    Injector() = default;
    ~Injector();

    Injector(const Injector&) = delete;
    Injector& operator=(const Injector&) = delete;

    bool init(const std::string& dllPath, int requestedDevice, bool dryRun, std::string& error);
    bool press(int ikey, std::string& error);
    bool release(int ikey, std::string& error);
    void releaseAll();

    bool dryRun() const { return dryRun_; }
    int device() const { return device_; }
    const std::string& deviceName() const { return deviceName_; }
    const std::string& dllPath() const { return dllPath_; }
    const std::string& lastError() const { return lastError_; }

    static constexpr int kKeyCount = 30;
    static char keyChar(int ikey);
    bool isKeyDown(int ikey) const;
    static bool isKeyValid(int ikey) { return ikey >= 0 && ikey < kKeyCount; }

private:
    struct InterceptionApi;
    bool sendStroke(int ikey, bool down, std::string& error);

    InterceptionApi* api_ = nullptr;
    std::array<bool, kKeyCount> down_{};
    bool dryRun_ = true;
    int device_ = 0;
    std::string deviceName_;
    std::string dllPath_;
    std::string lastError_;
};

} // namespace srvision
