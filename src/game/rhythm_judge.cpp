#include "game/rhythm_judge.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace sr::game {
namespace {

constexpr std::int64_t kPerfectWords = 1176;
constexpr std::int64_t kGreatWords = 4704;
constexpr std::int64_t kGoodWords = 9408;

int noteLane(const format::PackageNote& note, Difficulty difficulty) {
    int lane = note.lane;
    if (lane < 0 && !note.key.empty()) {
        lane = laneForChar(note.key.front());
    }
    if (lane < 0) {
        return -1;
    }
    return collapseLane(lane, difficulty);
}

bool noteAuto(const format::PackageNote& note, Difficulty difficulty) {
    const int lane = noteLane(note, difficulty);
    if (note.hasAuto && note.autoPlay) {
        return true;
    }
    return difficulty == Difficulty::Easy && (lane < 2 || lane > 5);
}

} // namespace

const char* gradeName(Grade grade) {
    switch (grade) {
    case Grade::Perfect: return "Perfect";
    case Grade::Great: return "Great";
    case Grade::Good: return "Good";
    case Grade::Miss: return "Miss";
    }
    return "?";
}

void RhythmJudge::load(const format::SongPackage& package, Difficulty difficulty) {
    difficulty_ = difficulty;
    notes_.clear();
    score_ = 0;
    gauge_ = 20;
    perfectStreak_ = 0;
    judgedCount_ = 0;
    gradeCounts_.fill(0);
    autoCount_ = 0;
    hitOffsets_.clear();
    hitRecords_.clear();

    for (std::size_t noteIndex = 0; noteIndex < package.notes.size(); ++noteIndex) {
        const auto& note = package.notes[noteIndex];
        const int lane = noteLane(note, difficulty);
        if (lane < 0) {
            continue;
        }
        NoteState state;
        state.tick = note.tick;
        state.lane = lane;
        state.sample = note.sample;
        state.autoPlay = noteAuto(note, difficulty);
        state.index = noteIndex;
        notes_.push_back(state);
    }
}

void RhythmJudge::setAllAuto(bool enabled) {
    for (auto& note : notes_) {
        note.autoPlay = enabled;
    }
}

void RhythmJudge::setInitial(int score, int gauge) {    score_ = std::clamp(score, 0, 999999999);
    gauge_ = std::clamp(gauge, 0, 59);
}

void RhythmJudge::skipBefore(std::int64_t tick) {
    for (auto& note : notes_) {
        if (!note.judged && note.tick < tick - kGoodWords) {
            note.judged = true;
            ++judgedCount_;
        }
    }
}

std::optional<Judgement> RhythmJudge::handleKey(int lane, std::int64_t nowTick) {
    return handleKeyWindow(lane, nowTick, nowTick);
}

std::optional<Judgement> RhythmJudge::handleKeyWindow(int lane, std::int64_t loTick,
                                                      std::int64_t hiTick) {
    if (loTick > hiTick) {
        std::swap(loTick, hiTick);
    }
    const int physical = lane % 10;
    if (difficulty_ != Difficulty::Hard) {
        if (physical >= 8) {
            return std::nullopt;
        }
        if (difficulty_ == Difficulty::Easy && (physical < 2 || physical > 5)) {
            return std::nullopt;
        }
    }
    lane = collapseLane(lane, difficulty_);

    NoteState* best = nullptr;
    std::int64_t bestDistance = kGoodWords + 1;

    for (auto& note : notes_) {
        if (note.judged || note.autoPlay || note.lane != lane) {
            continue;
        }
        const std::int64_t distance =
            note.tick < loTick ? loTick - note.tick + 1
                               : (note.tick > hiTick ? note.tick - hiTick : 0);
        if (distance <= kGoodWords && distance < bestDistance) {
            best = &note;
            bestDistance = distance;
        }
    }

    if (best == nullptr) {
        return std::nullopt;
    }

    const Grade grade = bestDistance <= kPerfectWords ? Grade::Perfect
                      : bestDistance <= kGreatWords   ? Grade::Great
                                                       : Grade::Good;
    best->judged = true;
    ++judgedCount_;
    const std::int64_t offset = best->tick - hiTick;
    hitOffsets_.push_back(offset);
    hitRecords_.push_back(HitRecord{best->tick, best->lane, grade, offset, best->sample, false,
                                    best->index});
    applyGrade(grade);
    return Judgement{grade, best->sample, false, best->index};
}

std::vector<Judgement> RhythmJudge::update(std::int64_t nowTick,
                                           std::int64_t missGraceWords) {
    std::vector<Judgement> events;
    for (auto& note : notes_) {
        if (note.judged) {
            continue;
        }
        if (note.autoPlay && note.tick <= nowTick) {
            note.judged = true;
            ++judgedCount_;
            applyAuto();
            hitRecords_.push_back(HitRecord{note.tick, note.lane, Grade::Perfect, 0,
                                            note.sample, true, note.index});
            events.push_back(Judgement{Grade::Perfect, note.sample, true, note.index});
        } else if (!note.autoPlay && nowTick > note.tick + kGoodWords + missGraceWords) {
            note.judged = true;
            ++judgedCount_;
            applyGrade(Grade::Miss);
            hitRecords_.push_back(HitRecord{note.tick, note.lane, Grade::Miss, 0, {}, false,
                                            note.index});
            events.push_back(Judgement{Grade::Miss, {}, false, note.index});
        }
    }
    return events;
}

std::vector<Judgement> RhythmJudge::updateWithClock(std::int64_t autoTick,
                                                    std::int64_t committedTick,
                                                    int deltaTicks,
                                                    std::int64_t missGraceWords) {
    std::vector<Judgement> events;
    for (auto& note : notes_) {
        if (note.judged) {
            continue;
        }
        if (note.autoPlay && note.tick <= autoTick) {
            note.judged = true;
            ++judgedCount_;
            applyAuto();
            hitRecords_.push_back(HitRecord{note.tick, note.lane, Grade::Perfect, 0,
                                            note.sample, true, note.index});
            events.push_back(Judgement{Grade::Perfect, note.sample, true, note.index});
        } else if (!note.autoPlay && deltaTicks > 0 && !note.sample.empty() &&
                   committedTick - note.tick >= kGoodWords + missGraceWords) {
            note.judged = true;
            ++judgedCount_;
            applyGrade(Grade::Miss);
            hitRecords_.push_back(HitRecord{note.tick, note.lane, Grade::Miss, 0, {}, false,
                                            note.index});
            events.push_back(Judgement{Grade::Miss, {}, false, note.index});
        }
    }
    return events;
}

int RhythmJudge::gradeCount(Grade grade) const {
    return gradeCounts_[static_cast<std::size_t>(grade)];
}

double RhythmJudge::meanOffsetMs(int tickRate) const {
    if (hitOffsets_.empty() || tickRate <= 0) {
        return 0.0;
    }
    std::int64_t total = 0;
    for (const auto offset : hitOffsets_) {
        total += offset;
    }
    return static_cast<double>(total) * 1000.0 /
           (static_cast<double>(tickRate) * static_cast<double>(hitOffsets_.size()));
}

void RhythmJudge::applyGrade(Grade grade) {
    ++gradeCounts_[static_cast<std::size_t>(grade)];
    switch (grade) {
    case Grade::Perfect: {
        perfectStreak_ = std::min(perfectStreak_ + 1, 10);
        int points = 20 * perfectStreak_ + 15;
        if (gauge_ == 59) {
            points += 96;
        }
        score_ = std::min(999999999, score_ + points);
        gauge_ = std::min(59, gauge_ + 1);
        break;
    }
    case Grade::Great:
        score_ = std::min(999999999, score_ + 8);
        perfectStreak_ = 0;
        break;
    case Grade::Good:
    case Grade::Miss:
        perfectStreak_ = 0;
        gauge_ = std::max(0, gauge_ - 1);
        break;
    }
}

void RhythmJudge::applyAuto() {
    ++autoCount_;
    gauge_ = std::min(59, gauge_ + 1);
}

} // namespace sr::game
