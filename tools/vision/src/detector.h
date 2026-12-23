#pragma once

#include "profile.h"
#include "tracker.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace srvision {

class Detector {
public:
    Detector();
    ~Detector();

    Detector(const Detector&) = delete;
    Detector& operator=(const Detector&) = delete;

    bool load(const std::string& modelPath, const std::string& deviceSpec, const ModelProfile& profile,
              std::string& error);
    bool warmup(int frames, std::string& error);

    // crop is w*h BGRA (pitch in bytes), normally 128x224.
    std::vector<Detection> detect(const std::uint8_t* cropBgra, int pitch, int w, int h);

    const std::string& deviceName() const { return deviceName_; }
    const std::string& modelPath() const { return modelPath_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::string deviceName_;
    std::string modelPath_;
};

} // namespace srvision
