#include "tracker.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace srvision {
namespace {

std::pair<double, double> linearRegression(const std::deque<PointF>& points) {
    const std::size_t n = points.size();
    if (n < 2) {
        return {0.0, 0.0};
    }
    double sumT = 0.0;
    double sumX = 0.0;
    double sumTX = 0.0;
    double sumT2 = 0.0;
    for (const auto& p : points) {
        sumT += p.t;
        sumX += p.x;
        sumTX += p.t * p.x;
        sumT2 += p.t * p.t;
    }
    const double denominator = static_cast<double>(n) * sumT2 - sumT * sumT;
    if (denominator == 0.0) {
        return {0.0, 0.0};
    }
    const double slope = (static_cast<double>(n) * sumTX - sumT * sumX) / denominator;
    const double intercept = (sumX - slope * sumT) / static_cast<double>(n);
    return {slope, intercept};
}

} // namespace

void NoteTrack::feed(const TrackerProfile& profile, double t, double pos) {
    if (visited) {
        return;
    }
    visited = true;

    recent.push_back({t, pos});
    xLast = x;
    x = pos;

    while (static_cast<int>(recent.size()) > profile.historyDepth) {
        recent.pop_front();
    }

    if (recent.size() > 1) {
        const auto [slope, intercept] = linearRegression(recent);
        (void)intercept;
        v = slope;
        const double tFirst = recent.front().t;
        const double tLast = recent.back().t;
        if (tLast > tFirst) {
            fps = (static_cast<double>(recent.size()) - 1.0) / (tLast - tFirst);
        } else {
            fps = 60.0;
        }
    }

    xPreLast = xPre;
    xPre = x + v / fps;
}

TriggerResult evaluateTrigger(const NoteTrack& track, const TriggerProfile& profile) {
    TriggerResult result;
    const double leadShift = track.v * (profile.leadMs / 1000.0);
    const double xEff = track.x + leadShift;
    const double xPreEff = track.xPre + leadShift;
    const double low = profile.minXBase + profile.playOfsPx;
    const double high = profile.maxXBase + profile.playOfsPx;
    const double pre = profile.preXBase + profile.playOfsPx;
    result.x = xEff;
    result.xPre = xPreEff;
    result.leadPx = -leadShift;
    const bool crossed = xEff < high || (profile.preLookahead && xPreEff < pre);
    result.fire = xEff > low && crossed && track.x0 >= profile.startMinX;
    return result;
}

NoteTracker::NoteTracker(TrackerProfile tracker, LifecycleProfile lifecycle)
    : profile_(tracker), lifecycle_(lifecycle) {}

void NoteTracker::beginFrame() {
    for (auto& track : tracks_) {
        track->visited = false;
    }
}

NoteTrack* NoteTracker::feed(double t, double x, int ikey) {
    NoteTrack* found = nullptr;
    for (auto& track : tracks_) {
        if (std::abs(x - track->nextX()) <= profile_.distancePx && track->ikey == ikey) {
            found = track.get();
            break;
        }
    }
    if (found == nullptr) {
        auto created = std::make_unique<NoteTrack>();
        created->id = nextId_++;
        created->ikey = ikey;
        created->x0 = x;
        created->x = x;
        created->xPre = x;
        created->fps = profile_.initialFps;
        found = created.get();
        tracks_.push_back(std::move(created));
    }
    found->feed(profile_, t, x);
    return found;
}

void NoteTracker::endFrame() {
    tracks_.erase(
        std::remove_if(tracks_.begin(), tracks_.end(), [this](const std::unique_ptr<NoteTrack>& track) {
            if (!track->visited) {
                ++track->lost;
                if (track->lost > lifecycle_.lostFrames || track->nextX() < lifecycle_.minAliveX) {
                    return true;
                }
            } else {
                ++track->active;
                track->lost = 0;
            }
            return false;
        }),
        tracks_.end());
}

} // namespace srvision
