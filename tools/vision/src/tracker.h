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

// One tracked note / alphabet observation. The regression and prediction
// mirror srpn-cpp key_inst_t so the legacy profile behaves identically.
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
