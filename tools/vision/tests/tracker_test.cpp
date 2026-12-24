#include "profile.h"
#include "tracker.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace srvision;

namespace {

void expect(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void expectNear(double actual, double expected, double eps, const std::string& message) {
    if (std::fabs(actual - expected) > eps) {
        throw std::runtime_error(message + ": got " + std::to_string(actual) + " expected " +
                                 std::to_string(expected));
    }
}

void testProfileDefaultsAndRounding() {
    const Profile defaults = Profile::defaults();
    const Profile parsed = [&]() {
        Profile p;
        p.applyJson(defaults.resolvedJson());
        return p;
    }();
    expectNear(parsed.capture.roiX, 352, 0, "profile roi_x");
    expectNear(parsed.capture.roiY, 472, 0, "profile roi_y");
    expectNear(parsed.trigger.playOfsPx, 12, 0, "profile play_ofs_px");
    expectNear(parsed.trigger.leadMs, 0, 0, "profile lead_ms");
    expect(parsed.trigger.holdFrames == 2, "profile hold_frames");
    expect(parsed.score.digits == 9, "profile score digits");

    Profile custom;
    custom.applyJson(R"({"trigger":{"play_ofs_px":8,"lead_ms":6.5,"hold_frames":3},
                         "score":{"enabled":false},"runtime":{"warmup_frames":0}})");
    expectNear(custom.trigger.playOfsPx, 8, 0, "custom play_ofs_px");
    expectNear(custom.trigger.leadMs, 6.5, 0, "custom lead_ms");
    expect(custom.trigger.holdFrames == 3, "custom hold_frames");
    expect(!custom.score.enabled, "custom score disabled");
    expect(custom.runtime.warmupFrames == 0, "custom warmup");
}

NoteTrack makeTrack(double x0, double x, double xPre, double v) {
    NoteTrack track;
    track.x0 = x0;
    track.x = x;
    track.xPre = xPre;
    track.v = v;
    track.fps = 60.0;
    return track;
}

void testLegacyTrigger() {
    const TriggerProfile trigger = Profile::defaults().trigger;
    // high = 59 + 12 = 71, pre = 57.5 + 12 = 69.5, low = 17 + 12 = 29.
    const auto before = evaluateTrigger(makeTrack(100, 72.0, 70.0, -240.0), trigger);
    expect(!before.fire, "legacy: not yet crossed 71 and pre not below 69.5");
    const auto preFire = evaluateTrigger(makeTrack(100, 71.5, 69.0, -240.0), trigger);
    expect(preFire.fire, "legacy: x_pre below 69.5 triggers one frame early");
    const auto crossing = evaluateTrigger(makeTrack(100, 70.0, 66.0, -240.0), trigger);
    expect(crossing.fire, "legacy: crossing 71 triggers");
    const auto tooLate = evaluateTrigger(makeTrack(100, 28.5, 24.0, -240.0), trigger);
    expect(!tooLate.fire, "legacy: below low bound 29 does not trigger");
    const auto notFromRight = evaluateTrigger(makeTrack(59, 70.0, 66.0, -240.0), trigger);
    expect(!notFromRight.fire, "legacy: x0 must start at >= 60");
    // lead_ms shifts effective x by v * lead_ms / 1000 (concave toward earlier).
    TriggerProfile lead = trigger;
    lead.leadMs = 50.0;
    const auto leadFire = evaluateTrigger(makeTrack(100, 80.0, 76.0, -300.0), lead);
    expect(leadFire.fire, "lead_ms=50 at v=-300px/s shifts by 15px and fires at x=80");
    expectNear(leadFire.leadPx, 15.0, 1e-9, "lead_px");

    // Single-crossing mode: pre_lookahead=false suppresses the x_pre branch.
    TriggerProfile single = trigger;
    single.preLookahead = false;
    const auto earlyBranch = evaluateTrigger(makeTrack(100, 71.5, 69.0, -240.0), single);
    expect(!earlyBranch.fire, "single crossing: x_pre branch is disabled");
    const auto normalBranch = evaluateTrigger(makeTrack(100, 70.0, 66.0, -240.0), single);
    expect(normalBranch.fire, "single crossing: direct x crossing still fires");
    single.leadMs = 50.0;
    const auto leadSingle = evaluateTrigger(makeTrack(100, 80.0, 76.0, -300.0), single);
    expect(leadSingle.fire, "single crossing + lead_ms fires by effective x");
}

void testTrackerVelocityAndAssociation() {
    const Profile p = Profile::defaults();
    NoteTracker tracker(p.tracker, p.lifecycle);
    tracker.beginFrame();
    NoteTrack* a = tracker.feed(0.0, 100.0, 3);
    expect(a != nullptr && a->id == 1, "first track created");
    tracker.endFrame();

    tracker.beginFrame();
    NoteTrack* a2 = tracker.feed(1.0 / 60.0, 96.0, 3);
    expect(a2 == a, "same class within distance associates with existing track");
    expectNear(a2->v, -240.0, 1e-6, "regression slope px/s");
    expectNear(a2->fps, 60.0, 1e-6, "fps estimate");
    expectNear(a2->xPre, 92.0, 1e-6, "one-frame prediction x + v/fps");
    tracker.endFrame();

    tracker.beginFrame();
    NoteTrack* a3 = tracker.feed(2.0 / 60.0, 92.0, 3);
    expect(a3 == a2, "prediction keeps association");
    expectNear(a3->v, -240.0, 1e-6, "steady slope");
    // A second observation close enough to the same track is ignored (visited).
    NoteTrack* dup = tracker.feed(2.0 / 60.0, 92.0, 3);
    expect(dup == a3, "visited track returned unchanged");
    expectNear(a3->x, 92.0, 1e-9, "duplicate detection does not update x");
    tracker.endFrame();

    tracker.beginFrame();
    NoteTrack* b = tracker.feed(3.0 / 60.0, 70.0, 3);
    expect(b != a3 && b->id == 2, "far-away observation creates a new track");
    NoteTrack* c = tracker.feed(3.0 / 60.0, 88.0, 4);
    expect(c->id == 3, "different class creates a new track");
    tracker.endFrame();
    expect(tracker.nextId() == 4, "track id sequence");
}

void testTrackerLostCleanup() {
    Profile p = Profile::defaults();
    p.lifecycle.lostFrames = 2;
    p.lifecycle.minAliveX = -10.0;
    NoteTracker tracker(p.tracker, p.lifecycle);
    tracker.beginFrame();
    NoteTrack* t = tracker.feed(0.0, 100.0, 0);
    expect(t != nullptr, "cleanup track created");
    tracker.endFrame();
    for (int i = 0; i < 2; ++i) {
        tracker.beginFrame();
        tracker.endFrame();
        expect(tracker.tracks().size() == 1, "kept during missing grace frames");
    }
    tracker.beginFrame();
    tracker.endFrame();
    expect(tracker.tracks().empty(), "removed after lost_frames exceeded");

    // A track whose prediction leaves the left side is removed immediately.
    tracker.beginFrame();
    NoteTrack* left = tracker.feed(1.0, -15.0, 1);
    expect(left->x == -15.0, "left track created");
    tracker.endFrame();
    tracker.beginFrame();
    // missing next frame -> nextX < -10 removes it
    tracker.endFrame();
    expect(tracker.tracks().empty(), "removed when next_x < min_alive_x");
}

void testTriggerHoldTimingReference() {
    // The player uses hold_frames=2 to reproduce srpn-cpp: down on frame k,
    // up at the start of frame k+2.
    int remaining = 2;
    int upFrame = -1;
    for (int frame = 1; frame <= 4; ++frame) {
        if (remaining > 0) {
            --remaining;
            if (remaining == 0) {
                upFrame = frame;
            }
        }
    }
    expect(upFrame == 2, "hold_frames=2 releases two frame intervals after press");
}

} // namespace

int main() {
    try {
        testProfileDefaultsAndRounding();
        testLegacyTrigger();
        testTrackerVelocityAndAssociation();
        testTrackerLostCleanup();
        testTriggerHoldTimingReference();
    } catch (const std::exception& e) {
        std::cerr << "srvision_tracker_test FAILED: " << e.what() << "\n";
        return 1;
    }
    std::cout << "srvision_tracker_test OK\n";
    return 0;
}
