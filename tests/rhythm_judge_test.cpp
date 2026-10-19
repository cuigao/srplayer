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

    if (failures == 0) {
        std::cout << "rhythm_judge_test: ok\n";
        return 0;
    }
    return 1;
}
