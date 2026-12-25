#pragma once

#include "profile.h"

#include <deque>
#include <memory>
#include <utility>
#include <vector>

namespace srvision {

struct PointF {
    double t = 0.0;
    double x = 0.0;
};

struct Detection {
    float x = 0.0f;
    int cls = 0;
    float conf = 0.0f;
    float prob = 0.0f;
    float score = 0.0f;
};

// One tracked note / alphabet observation. The regression and trigger
// thresholds mirror srpn-cpp key_inst_t; the fitted OLS line both bridges
// association across real frame gaps and supplies the scheduled crossing
// position so rendered-pixel quantization does not enter the firing time.
struct NoteTrack {
    int id = 0;
    int ikey = 0;
    double x0 = 0.0;
    double x = 0.0;
    double xLast = 0.0;
    double xPre = 0.0;
    double xPreLast = 0.0;
    double xPlay = 0.0;
    double xPrePlay = 0.0;
    double xPlayPre = 0.0;
    double v = 0.0;
    double fps = 60.0;
    std::deque<PointF> recent;
    bool played = false;
    bool visited = false;
    int lost = 0;
    int active = 1;

    // OLS line through `recent`, used for gap-aware association, diagnostics,
    // and the scheduled trigger's fitted position at the current frame.
    // `fitX` is the fitted position at `fitT`; velocity remains the same OLS
    // slope so position and velocity are from one consistent model.
    bool hasFit = false;
    double fitT = 0.0;
    double fitX = 0.0;
    double fitV = 0.0;
    double fitRmse = 0.0;
    int fitInliers = 0;

    double predictX(double t) const {
        return hasFit ? fitX + fitV * (t - fitT) : x;
    }
    double nextX() const { return x + v / fps; }
    void feed(const TrackerProfile& profile, double t, double pos);
};

struct TriggerResult {
    bool fire = false;
    double x = 0.0;
    double xPre = 0.0;
    double leadPx = 0.0;  // positive = trigger shifted earlier by leadMs
};

TriggerResult evaluateTrigger(const NoteTrack& track, const TriggerProfile& profile);

struct ScheduledDecision {
    bool arm = false;
    double timeToLineMs = 0.0;
    double dueRelMs = 0.0;
};

// Scheduled trigger: predict the line crossing, then apply lead_ms to obtain
// the fire time. `dueRelMs` is the time until that fire time. Arming uses the
// horizon relative to dueRelMs, so lead shifts the due time and the line-
// relative arming point together; it does not take away planning time before
// the actual scheduled fire.
ScheduledDecision evaluateScheduledTrigger(const NoteTrack& track, const TriggerProfile& profile);

class NoteTracker {
public:
    NoteTracker(TrackerProfile tracker, LifecycleProfile lifecycle);

    void beginFrame();
    NoteTrack* feed(double t, double x, int ikey);
    void endFrame();

    const std::vector<std::unique_ptr<NoteTrack>>& tracks() const { return tracks_; }
    int nextId() const { return nextId_; }

private:
    TrackerProfile profile_;
    LifecycleProfile lifecycle_;
    std::vector<std::unique_ptr<NoteTrack>> tracks_;
    int nextId_ = 1;
};

} // namespace srvision
