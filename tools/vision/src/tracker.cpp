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
    if (std::abs(denominator) < 1e-15) {
        return {0.0, sumX / static_cast<double>(n)};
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

    fitT = t;
    if (recent.size() > 1) {
        // Keep the legacy OLS slope; it is stable on the normal rendered-pixel
        // staircase. The fitted line is only used to bridge real frame gaps
        // (association/extrapolation), not to replace the current raw x.
        const auto [slope, intercept] = linearRegression(recent);
        v = slope;
        fitV = slope;
        fitX = intercept + slope * t;
        double squared = 0.0;
        for (const auto& p : recent) {
            const double predicted = intercept + slope * p.t;
            const double residual = p.x - predicted;
            squared += residual * residual;
        }
        fitRmse = std::sqrt(squared / static_cast<double>(recent.size()));
        fitInliers = static_cast<int>(recent.size());
        hasFit = true;
        const double tFirst = recent.front().t;
        const double tLast = recent.back().t;
        if (tLast > tFirst) {
            fps = (static_cast<double>(recent.size()) - 1.0) / (tLast - tFirst);
        } else {
            fps = 60.0;
        }
    } else {
        v = 0.0;
        fitV = 0.0;
        fitX = pos;
        fitRmse = 0.0;
        fitInliers = 1;
        hasFit = true;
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

ScheduledDecision evaluateScheduledTrigger(const NoteTrack& track, const TriggerProfile& profile) {
    ScheduledDecision result;
    if (track.x0 < profile.startMinX || track.recent.size() < 4) {
        return result;
    }
    const double velocity = track.v;
    if (velocity >= -20.0) {
        return result;
    }
    const double line = profile.maxXBase + profile.playOfsPx;
    // Use the OLS line's position at the current frame. The OLS slope and
    // intercept are fitted to the same samples, so this removes the per-frame
    // integer-x quantization from the crossing prediction without the bias a
    // separate robust/velocity estimator introduced. Raw x remains the
    // fallback for a track with no fitted line.
    const double position = track.hasFit ? track.fitX : track.x;
    result.timeToLineMs = (line - position) / velocity * 1000.0;
    result.dueRelMs = result.timeToLineMs - profile.leadMs;
    if (result.dueRelMs > profile.scheduleHorizonMs || result.dueRelMs < -150.0) {
        return result;
    }
    result.arm = true;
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
        const double frameStep = track->fps > 1.0 ? 1.0 / track->fps : 1.0 / 60.0;
        const bool gap = track->hasFit && t - track->fitT > 1.5 * frameStep;
        // Normal adjacent frames keep the legacy one-frame association
        // exactly. After a dropped frame, extrapolate the fitted line over
        // the actual elapsed time so a larger displacement is not mistaken
        // for a new note with x0 < start_min_x.
        const double predicted = gap ? track->predictX(t) : track->nextX();
        if (std::abs(x - predicted) <= profile_.distancePx && track->ikey == ikey) {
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
        created->fitT = t;
        created->fitX = x;
        created->fitV = 0.0;
        created->hasFit = true;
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
