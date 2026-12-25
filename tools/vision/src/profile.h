#pragma once

#include <string>

namespace srvision {

struct CaptureProfile {
    int roiX = 352;
    int roiY = 472;
    int roiW = 128;
    int roiH = 224;
};

struct ModelProfile {
    double confThresh = 0.5;
    double clsThresh = 0.06;
    double minDistance = 24.0;
    int maxPosActive = 2;
};

struct TrackerProfile {
    double distancePx = 12.0;
    int historyDepth = 12;
    double initialFps = 60.0;
};

// Legacy trigger (matches srpn-cpp with leadMs == 0):
//   x > 17 + ofs && (x < 59 + ofs || x_pre < 57.5 + ofs) && x0 >= 60
// leadMs adds a velocity-based early shift in the same units as x.
struct TriggerProfile {
    double playOfsPx = 12.0;
    double minXBase = 17.0;
    double maxXBase = 59.0;
    double preXBase = 57.5;
    double startMinX = 60.0;
    double leadMs = 0.0;
    int holdFrames = 2;
    // Legacy srpn-cpp fires on (x < high || x_pre < pre), which produces two
    // timing branches one frame apart. Disable this for a single crossing.
    bool preLookahead = true;
    // Predicted-time trigger: compute the QPC crossing time from x/v and let
    // a high-priority scheduler inject the key between captured frames.
    // leadMs only offsets the final fire time.
    bool scheduledTrigger = false;
    double holdMs = 33.34;
    // Arm horizon measured against the fire time (line crossing + lead), never
    // against the raw line crossing. It must cover one capture interval plus
    // inference latency, otherwise a normal frame step commits an overdue
    // target and falls back to immediate injection.
    double scheduleHorizonMs = 30.0;
    // Use DXGI LastPresentTime as the frame-content clock for tracking and
    // scheduled triggers (falls back to capture QPC if absent/invalid).
    bool usePresentQpc = true;
};

struct LifecycleProfile {
    int lostFrames = 5;
    double minAliveX = -10.0;
};

struct ScoreProfile {
    bool enabled = true;
    int digit0X = 221;  // client-local, units digit segment A
    int digit0Y = 547;
    int dx = 22;
    int digits = 9;
    double brightness = 160.0;
};

struct RuntimeProfile {
    int warmupFrames = 3;
};

struct Profile {
    int schema = 1;
    CaptureProfile capture;
    ModelProfile model;
    TrackerProfile tracker;
    TriggerProfile trigger;
    LifecycleProfile lifecycle;
    ScoreProfile score;
    RuntimeProfile runtime;

    static Profile defaults();
    static Profile load(const std::string& path);
    void applyJson(const std::string& text);
    std::string resolvedJson() const;
};

} // namespace srvision
