#pragma once

#include "core/chart.h"
#include "format/song_package.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sr::game {

enum class Grade {
    Perfect,
    Great,
    Good,
    Miss,
};

const char* gradeName(Grade grade);

struct Judgement {
    Grade grade = Grade::Miss;
    std::string sample;
    bool autoPlay = false;
    std::size_t noteIndex = static_cast<std::size_t>(-1);
};

struct HitRecord {
    std::int64_t noteTick = 0;
    int lane = -1;
    Grade grade = Grade::Miss;
    std::int64_t offsetWords = 0;
    std::string sample;
    bool autoPlay = false;
    std::size_t noteIndex = static_cast<std::size_t>(-1);
};

class RhythmJudge {
public:
    void load(const format::SongPackage& package, Difficulty difficulty = Difficulty::Hard);
    void setInitial(int score, int gauge);
    void setAllAuto(bool enabled);
    void skipBefore(std::int64_t tick);

    // Optional judge-window overrides in 88200-Hz words. Defaults are the
    // retail constants (Perfect 1176, Great 4704, Good 9408). scanPadWords
    // expands the Original-clock [lo,hi] scan window only; Precise single-
    // tick calls are unaffected.
    void setWindowConfig(std::int64_t perfectWords, std::int64_t greatWords,
                         std::int64_t goodWords,
                         std::int64_t scanPadWords = 0);

    // Returns the note consumed by this key, if any. A valid key-down with
    // no matching note is still a Miss in the original 0x452000 path: it
    // consumes the lane for this input scan, clears the Perfect streak and
    // removes one gauge point without touching the score or any note.
    // handleKey is the single-tick form (Precise / trainer); the Original mode
    // judges against the [lo, hi] audio window of the scan frame.
    std::optional<Judgement> handleKey(int lane, std::int64_t nowTick);
    std::optional<Judgement> handleKeyWindow(int lane, std::int64_t loTick,
                                             std::int64_t hiTick);

    // Retail 0x451870 resets the per-lane pending slots once per scan and
    // 0x452000 marks a lane consumed (grade=-1) after its first key-down.
    // Call once before processing the buffered keys of an update.
    void beginInputFrame();

    // Processes auto notes and automatic misses. missGraceWords delays the
    // automatic miss so timestamped input can still reach notes that are
    // slightly behind the current cursor (precise timing mode).
    std::vector<Judgement> update(std::int64_t nowTick,
                                  std::int64_t missGraceWords = 0);

    // Retail 0x451870 automatic path: misses only execute on delta>0
    // updates and compare the note against the previous committed tick
    // [0x1b38] (TimelineClock::Window::loWords), not the per-frame clock.
    std::vector<Judgement> updateWithClock(std::int64_t autoTick,
                                           std::int64_t committedTick,
                                           int deltaTicks,
                                           std::int64_t missGraceWords = 0);

    int score() const { return score_; }
    int gauge() const { return gauge_; }
    int perfectStreak() const { return perfectStreak_; }
    std::size_t judgedCount() const { return judgedCount_; }
    std::size_t noteCount() const { return notes_.size(); }
    // Full-chart score with every manual note Perfect (gauge starts at 20,
    // Perfect streak caps at 10, +96 when gauge is already 59 before scoring,
    // Auto notes add gauge only). Matches tools/analysis/srplayer_max_score.py.
    int theoreticalMaxScore() const { return theoreticalMaxScore_; }
    int gradeCount(Grade grade) const;
    int autoCount() const { return autoCount_; }
    const std::vector<std::int64_t>& hitOffsets() const { return hitOffsets_; }
    const std::vector<HitRecord>& hitRecords() const { return hitRecords_; }
    double meanOffsetMs(int tickRate = 88200) const;

private:
    struct NoteState {
        std::int64_t tick = 0;
        int lane = -1;
        std::string sample;
        bool autoPlay = false;
        bool judged = false;
        std::size_t index = 0;
    };

    void applyGrade(Grade grade);
    void applyAuto();
    std::optional<Judgement> judgeWindow(int lane, std::int64_t loTick,
                                         std::int64_t hiTick,
                                         std::int64_t padWords);

    std::vector<NoteState> notes_;
    Difficulty difficulty_ = Difficulty::Hard;
    int score_ = 0;
    int gauge_ = 20;
    int perfectStreak_ = 0;
    std::size_t judgedCount_ = 0;
    std::array<int, 4> gradeCounts_{};
    int autoCount_ = 0;
    int theoreticalMaxScore_ = 0;
    std::vector<std::int64_t> hitOffsets_;
    std::vector<HitRecord> hitRecords_;
    std::array<bool, 30> laneConsumed_{};
    std::int64_t lastWindowLo_ = 0;
    std::int64_t lastWindowHi_ = 0;
    bool windowValid_ = false;
    std::int64_t perfectWords_ = 1176;
    std::int64_t greatWords_ = 4704;
    std::int64_t goodWords_ = 9408;
    std::int64_t scanPadWords_ = 0;
};

} // namespace sr::game
