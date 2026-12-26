#include "game/rhythm_judge.h"

#include <cstdint>
#include <iostream>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

} // namespace

int main() {
    sr::format::SongPackage package;

    sr::format::PackageNote a;
    a.tick = 1000;
    a.lane = 0;
    a.sample = "a";
    package.notes.push_back(a);

    sr::format::PackageNote s;
    s.tick = 1000;
    s.lane = 1;
    s.sample = "s";
    package.notes.push_back(s);

    sr::format::PackageNote d;
    d.tick = 5000;
    d.lane = 2;
    d.sample = "d";
    package.notes.push_back(d);

    sr::game::RhythmJudge judge;
    judge.load(package, sr::Difficulty::Hard);
    judge.setInitial(0, 20);

    const auto perfectA = judge.handleKey(0, 1000);
    expect(perfectA.has_value() && perfectA->grade == sr::game::Grade::Perfect,
           "lane A at tick 1000 is Perfect");
    expect(judge.score() == 35, "first Perfect score");
    expect(judge.gauge() == 21, "first Perfect gauge");
    expect(judge.perfectStreak() == 1, "first Perfect streak");

    const auto perfectS = judge.handleKey(1, 1000);
    expect(perfectS.has_value() && perfectS->grade == sr::game::Grade::Perfect,
           "lane S at tick 1000 is Perfect");
    expect(judge.score() == 90, "second Perfect score");
    expect(judge.gauge() == 22, "second Perfect gauge");
    expect(judge.perfectStreak() == 2, "second Perfect streak");

    const auto greatD = judge.handleKey(2, 5000 + 2000);
    expect(greatD.has_value() && greatD->grade == sr::game::Grade::Great,
           "lane D at +2000 words is Great");
    expect(judge.score() == 98, "Great score");
    expect(judge.gauge() == 22, "Great leaves gauge unchanged");
    expect(judge.perfectStreak() == 0, "Great clears streak");

    sr::format::SongPackage latePackage;
    sr::format::PackageNote later;
    later.tick = 20000;
    later.lane = 3;
    later.sample = "f";
    latePackage.notes.push_back(later);
    judge.load(latePackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto misses = judge.update(20000 + 9409);
    expect(misses.size() == 1 && misses.front().grade == sr::game::Grade::Miss,
           "late note is automatic Miss");
    expect(judge.gauge() == 19, "Miss removes one gauge");

    sr::format::SongPackage collapsePackage;
    sr::format::PackageNote g;
    g.tick = 1000;
    g.lane = 8;
    g.sample = "g";
    collapsePackage.notes.push_back(g);
    judge.load(collapsePackage, sr::Difficulty::Normal);
    expect(!judge.handleKey(8, 1000).has_value(),
           "Normal ignores physical lane G/H group");
    const auto collapsed = judge.handleKey(3, 1000);
    expect(collapsed.has_value() && collapsed->grade == sr::game::Grade::Perfect,
           "Normal lane 8 collapses to lane 3");

    sr::format::SongPackage easyPackage;
    sr::format::PackageNote autoNote;
    autoNote.tick = 1000;
    autoNote.lane = 0;
    autoNote.sample = "a";
    easyPackage.notes.push_back(autoNote);
    judge.load(easyPackage, sr::Difficulty::Easy);
    judge.setInitial(0, 20);
    expect(!judge.handleKey(0, 1000).has_value(),
           "Easy ignores lane 0 input");
    const auto autoEvents = judge.update(1000);
    expect(autoEvents.size() == 1 && autoEvents.front().autoPlay,
           "Easy lane 0 is automatic");
    expect(judge.score() == 0 && judge.gauge() == 21,
           "Auto note adds gauge only");

    sr::format::SongPackage gracePackage;
    sr::format::PackageNote graceNote;
    graceNote.tick = 20000;
    graceNote.lane = 3;
    graceNote.sample = "f";
    gracePackage.notes.push_back(graceNote);
    judge.load(gracePackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto beforeGrace = judge.update(20000 + 9408, 1764);
    expect(beforeGrace.empty(), "miss grace delays automatic Miss");
    const auto afterGrace = judge.update(20000 + 9408 + 1765, 1764);
    expect(afterGrace.size() == 1 && afterGrace.front().grade == sr::game::Grade::Miss,
           "automatic Miss fires after the grace window");

    sr::format::SongPackage windowPackage;
    sr::format::PackageNote windowNote;
    windowNote.tick = 10000;
    windowNote.lane = 4;
    windowNote.sample = "j";
    windowPackage.notes.push_back(windowNote);
    judge.load(windowPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto windowPerfect = judge.handleKeyWindow(4, 11000, 12000);
    expect(windowPerfect.has_value() &&
               windowPerfect->grade == sr::game::Grade::Perfect,
           "window: note 1000 before lo is Perfect (lo - note + 1)");

    sr::format::SongPackage singlePackage;
    sr::format::PackageNote singleNote;
    singleNote.tick = 10000;
    singleNote.lane = 4;
    singleNote.sample = "j";
    singlePackage.notes.push_back(singleNote);
    judge.load(singlePackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto singleGreat = judge.handleKey(4, 12000);
    expect(singleGreat.has_value() &&
               singleGreat->grade == sr::game::Grade::Great,
           "single tick: 2000 after the note is Great");

    sr::format::SongPackage insidePackage;
    sr::format::PackageNote insideNote;
    insideNote.tick = 10000;
    insideNote.lane = 4;
    insideNote.sample = "j";
    insidePackage.notes.push_back(insideNote);
    judge.load(insidePackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto insidePerfect = judge.handleKeyWindow(4, 9000, 11000);
    expect(insidePerfect.has_value() &&
               insidePerfect->grade == sr::game::Grade::Perfect,
           "window: note inside [lo,hi] is Perfect");

    sr::format::SongPackage boundaryPackage;
    sr::format::PackageNote boundaryNote;
    boundaryNote.tick = 50000;
    boundaryNote.lane = 4;
    boundaryNote.sample = "j";
    boundaryPackage.notes.push_back(boundaryNote);

    judge.load(boundaryPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto perfectEdge = judge.handleKey(4, 50000 - 1176);
    expect(perfectEdge.has_value() &&
               perfectEdge->grade == sr::game::Grade::Perfect,
           "dist == 1176 is Perfect (cmp/jg)");

    judge.load(boundaryPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto greatEdge = judge.handleKey(4, 50000 - 1177);
    expect(greatEdge.has_value() && greatEdge->grade == sr::game::Grade::Great,
           "dist == 1177 is Great");

    judge.load(boundaryPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto greatEdge2 = judge.handleKey(4, 50000 - 4704);
    expect(greatEdge2.has_value() && greatEdge2->grade == sr::game::Grade::Great,
           "dist == 4704 is Great");

    judge.load(boundaryPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto goodEdge = judge.handleKey(4, 50000 - 4705);
    expect(goodEdge.has_value() && goodEdge->grade == sr::game::Grade::Good,
           "dist == 4705 is Good");

    judge.load(boundaryPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto goodEdge2 = judge.handleKey(4, 50000 - 9408);
    expect(goodEdge2.has_value() && goodEdge2->grade == sr::game::Grade::Good,
           "dist == 9408 is Good");

    judge.load(boundaryPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto missEdge = judge.handleKey(4, 50000 - 9409);
    expect(missEdge.has_value() && missEdge->grade == sr::game::Grade::Miss &&
               missEdge->noteIndex == static_cast<std::size_t>(-1),
           "dist == 9409 consumes no note but is an empty-key Miss");
    expect(judge.gauge() == 19 && judge.score() == 0 &&
               judge.judgedCount() == 0,
           "empty-key Miss lowers gauge only");
    expect(!judge.hitRecords().empty() && judge.hitRecords().back().noteTick == 0 &&
               judge.hitRecords().back().lane == 4 &&
               judge.hitRecords().back().noteIndex ==
                   static_cast<std::size_t>(-1),
           "empty-key Miss records noteTick 0 and no note index");

    sr::format::SongPackage clockPackage;
    sr::format::PackageNote clockNote;
    clockNote.tick = 10000;
    clockNote.lane = 4;
    clockNote.sample = "j";
    clockPackage.notes.push_back(clockNote);

    // Retail automatic miss path (0x451870): only delta>0 updates run the
    // miss scan, and the threshold compares against the previously committed
    // timeline tick, not the per-frame clock.
    judge.load(clockPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    expect(judge.updateWithClock(50000, 10000 + 9408, 0).empty(),
           "delta==0 suppresses automatic Miss");
    expect(judge.gauge() == 20, "delta==0 Miss leaves gauge unchanged");
    expect(judge.updateWithClock(50000, 10000 + 9407, 1).empty(),
           "committed tick below Good window is not Miss");
    const auto clockMiss =
        judge.updateWithClock(50000, 10000 + 9408, 1);
    expect(clockMiss.size() == 1 &&
               clockMiss.front().grade == sr::game::Grade::Miss,
           "committed tick at Good window boundary is Miss on delta>0");
    expect(judge.gauge() == 19, "clock Miss removes one gauge");
    expect(judge.updateWithClock(50000, 10000 + 20000, 1).empty(),
           "judged note is not missed twice");

    judge.load(clockPackage, sr::Difficulty::Hard);
    judge.setAllAuto(true);
    expect(judge.updateWithClock(9999, 50000, 1).empty(),
           "auto note before its tick is not consumed");
    const auto clockAuto = judge.updateWithClock(10000, 0, 0);
    expect(clockAuto.size() == 1 && clockAuto.front().autoPlay &&
               clockAuto.front().grade == sr::game::Grade::Perfect,
           "auto note triggers on auto clock even with delta==0");
    expect(judge.score() == 0 && judge.gauge() == 21,
           "auto note leaves score 0 and adds one gauge");

    sr::format::SongPackage emptyPackage;
    sr::format::PackageNote futureNote;
    futureNote.tick = 50000;
    futureNote.lane = 4;
    futureNote.sample = "j";
    emptyPackage.notes.push_back(futureNote);
    judge.load(emptyPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto emptyMiss = judge.handleKey(0, 1000);
    expect(emptyMiss.has_value() &&
               emptyMiss->grade == sr::game::Grade::Miss &&
               emptyMiss->noteIndex == static_cast<std::size_t>(-1) &&
               emptyMiss->sample.empty() && !emptyMiss->autoPlay,
           "empty key before any note is Miss");
    expect(judge.score() == 0 && judge.gauge() == 19 &&
               judge.judgedCount() == 0,
           "empty key before any note: score/judged unchanged, gauge-1");
    const auto laterPerfect = judge.handleKey(4, 50000);
    expect(laterPerfect.has_value() &&
               laterPerfect->grade == sr::game::Grade::Perfect &&
               judge.score() == 35 && judge.gauge() == 20,
           "empty key does not consume a future note");

    sr::format::SongPackage wrongLanePackage;
    sr::format::PackageNote laneZero;
    laneZero.tick = 10000;
    laneZero.lane = 0;
    laneZero.sample = "a";
    wrongLanePackage.notes.push_back(laneZero);
    judge.load(wrongLanePackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto wrongLane = judge.handleKey(1, 10000);
    expect(wrongLane.has_value() &&
               wrongLane->grade == sr::game::Grade::Miss &&
               judge.gauge() == 19 && judge.score() == 0,
           "wrong lane at a note tick is an empty-key Miss");
    const auto rightLane = judge.handleKey(0, 10000);
    expect(rightLane.has_value() &&
               rightLane->grade == sr::game::Grade::Perfect &&
               judge.score() == 35 && judge.gauge() == 20 &&
               judge.judgedCount() == 1,
           "correct lane in the same scan still hits after wrong-lane Miss");

    judge.load(emptyPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto emptyFirst = judge.handleKey(2, 1000);
    expect(emptyFirst.has_value() &&
               emptyFirst->grade == sr::game::Grade::Miss &&
               judge.gauge() == 19,
           "first empty key in a scan is Miss");
    const auto emptyRepeat = judge.handleKey(2, 1000);
    expect(!emptyRepeat.has_value() && judge.gauge() == 19 &&
               judge.score() == 0,
           "same lane key-down in one scan is ignored");
    const auto emptyOtherLane = judge.handleKey(3, 1000);
    expect(emptyOtherLane.has_value() &&
               emptyOtherLane->grade == sr::game::Grade::Miss &&
               judge.gauge() == 18,
           "other lane in the same scan still gets its own empty-key Miss");
    judge.beginInputFrame();
    const auto emptyNextScan = judge.handleKey(2, 1000);
    expect(emptyNextScan.has_value() &&
               emptyNextScan->grade == sr::game::Grade::Miss &&
               judge.gauge() == 17,
           "same lane is judged again on the next input scan");

    sr::format::SongPackage autoLanePackage;
    sr::format::PackageNote autoLane;
    autoLane.tick = 10000;
    autoLane.lane = 0;
    autoLane.sample = "a";
    autoLane.hasAuto = true;
    autoLane.autoPlay = true;
    autoLanePackage.notes.push_back(autoLane);
    judge.load(autoLanePackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    const auto autoLaneKey = judge.handleKey(0, 10000);
    expect(autoLaneKey.has_value() &&
               autoLaneKey->grade == sr::game::Grade::Miss &&
               judge.gauge() == 19 && judge.judgedCount() == 0,
           "key-down on an auto note's lane is an empty-key Miss");
    const auto autoLaneEvents = judge.updateWithClock(10000, 0, 0);
    expect(autoLaneEvents.size() == 1 && autoLaneEvents.front().autoPlay &&
               judge.gauge() == 20 && judge.score() == 0 &&
               judge.autoCount() == 1,
           "auto note still fires after the lane key-down penalty");

    sr::format::SongPackage filterPackage;
    sr::format::PackageNote filterNote;
    filterNote.tick = 1000;
    filterNote.lane = 8;
    filterNote.sample = "g";
    filterPackage.notes.push_back(filterNote);
    judge.load(filterPackage, sr::Difficulty::Normal);
    judge.setInitial(0, 20);
    expect(!judge.handleKey(8, 1000).has_value() && judge.gauge() == 20,
           "filtered physical lane is ignored without an empty-key penalty");

    // Configurable judge windows: defaults unchanged, explicit overrides work
    // for both single-tick (Precise) and windowed (Original) calls.
    judge.load(boundaryPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    judge.setWindowConfig(5000, 6000, 7000, 0);
    const auto customPerfect = judge.handleKey(4, 50000 + 4999);
    expect(customPerfect.has_value() &&
               customPerfect->grade == sr::game::Grade::Perfect,
           "configured Perfect threshold is applied");

    judge.load(boundaryPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    judge.setWindowConfig(5000, 6000, 7000, 0);
    const auto customGreat = judge.handleKey(4, 50000 + 5001);
    expect(customGreat.has_value() &&
               customGreat->grade == sr::game::Grade::Great,
           "configured Great threshold is applied");

    judge.load(boundaryPackage, sr::Difficulty::Hard);
    judge.setInitial(0, 20);
    judge.setWindowConfig(1176, 4704, 9408, 1600);
    // note 50000; raw window starts at 52001 => distance 2002 (Great).
    // With 1600-word pad the lower edge becomes 50401 => distance 402 (Perfect).
    const auto paddedWindow = judge.handleKeyWindow(4, 52001, 53000);
    expect(paddedWindow.has_value() &&
               paddedWindow->grade == sr::game::Grade::Perfect,
           "configured scan-window padding applies to windowed judge");

    bool rejectedInvalid = false;
    try {
        judge.setWindowConfig(5000, 4000, 7000, 0);
    } catch (const std::invalid_argument&) {
        rejectedInvalid = true;
    }
    expect(rejectedInvalid, "non-monotonic judge thresholds are rejected");

    // Theoretical maximum score: mirrors srplayer_max_score.py / applyGrade.
    {
        sr::format::SongPackage tenNotes;
        for (int i = 0; i < 10; ++i) {
            sr::format::PackageNote note;
            note.tick = 1000 + i * 1000;
            note.lane = 0;
            note.sample = "a";
            tenNotes.notes.push_back(note);
        }
        judge.load(tenNotes, sr::Difficulty::Hard);
        expect(judge.theoreticalMaxScore() == 1250,
               "theoretical max: 10 manual Perfect notes = 1250");

        sr::format::SongPackage fortyNotes;
        for (int i = 0; i < 40; ++i) {
            sr::format::PackageNote note;
            note.tick = 1000 + i * 1000;
            note.lane = 0;
            note.sample = "a";
            fortyNotes.notes.push_back(note);
        }
        judge.load(fortyNotes, sr::Difficulty::Hard);
        expect(judge.theoreticalMaxScore() == 7796,
               "theoretical max: 40 manual Perfect notes include full-gauge bonus");

        sr::format::SongPackage autoThenManual;
        for (int i = 0; i < 40; ++i) {
            sr::format::PackageNote note;
            note.tick = 1000 + i * 1000;
            note.lane = 2;
            note.sample = "d";
            if (i < 39) {
                note.hasAuto = true;
                note.autoPlay = true;
            }
            autoThenManual.notes.push_back(note);
        }
        judge.load(autoThenManual, sr::Difficulty::Hard);
        expect(judge.theoreticalMaxScore() == 131,
               "theoretical max: 39 Auto notes fill gauge; final Perfect gets +96");

        sr::format::SongPackage easyLane;
        sr::format::PackageNote edge;
        edge.tick = 1000;
        edge.lane = 0;
        edge.sample = "a";
        easyLane.notes.push_back(edge);
        judge.load(easyLane, sr::Difficulty::Easy);
        expect(judge.theoreticalMaxScore() == 0,
               "theoretical max: Easy edge lane is Auto and scores 0");
        judge.load(easyLane, sr::Difficulty::Hard);
        expect(judge.theoreticalMaxScore() == 35,
               "theoretical max: same note is manual on Hard");
    }

    if (failures == 0) {
        std::cout << "rhythm_judge_test: ok\n";
        return 0;
    }
    return 1;
}
