"""Compare original judge.hit records with the clone judge rules.

The hook's `judge.hit` record contains `delta = noteTime - now`, where `now` is
the audio cursor of the *frame* that processed the key. That is not the input
timestamp used by the original judge: replaying `now` through the clone's
thresholds does not reproduce the original grades. The score path is still
comparable, because it only depends on the grade sequence.

This tool therefore:
  * applies the clone's score/gauge rules to the original grade sequence and
    prints the score (should match the original score panel);
  * replays `now` through the clone's nearest-note matching as a diagnostic,
    and reports how many grades would differ (frame clock is not judge clock).

Usage:
  python tools/analysis/judge_replay_compare.py <hook.log> <chart.csv>
"""

from __future__ import annotations

import csv
import json
import sys

from out_paths import out_path

PERFECT = 1176
GREAT = 4704
GOOD = 9408

LANE_BY_CHAR = {
    "a": 0, "s": 1, "d": 2, "f": 3, "g": 8, "h": 9,
    "j": 4, "k": 5, "l": 6, ";": 7,
    "q": 10, "w": 11, "e": 12, "r": 13, "t": 18, "y": 19,
    "u": 14, "i": 15, "o": 16, "p": 17,
    "z": 20, "x": 21, "c": 22, "v": 23, "b": 28, "n": 29,
    "m": 24, ",": 25, ".": 26, "/": 27,
}

GRADE_NAME = {0: "Miss", 1: "Good", 2: "Great", 3: "Perfect"}


def load_notes(path: str):
    notes = []
    with open(path, newline="", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            key = (row.get("key") or "").strip().lower()
            lane = LANE_BY_CHAR.get(key)
            if lane is None:
                lane = int(row["lane"])
            notes.append({"tick": int(row["tick"]), "lane": lane, "judged": False})
    return notes


def load_hits(path: str):
    hits = []
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if '"op":"judge.hit"' not in line:
                continue
            hits.append(json.loads(line))
    hits.sort(key=lambda h: h["noteTime"])
    return hits


def grade_for(distance: int) -> int:
    if distance <= PERFECT:
        return 3
    if distance <= GREAT:
        return 2
    if distance <= GOOD:
        return 1
    return 0


def apply_grade(grade: int, state: dict) -> int:
    points = 0
    if grade == 3:
        state["streak"] = min(state["streak"] + 1, 10)
        points = 20 * state["streak"] + 15
        if state["gauge"] == 59:
            points += 96
        state["score"] += points
        state["gauge"] = min(59, state["gauge"] + 1)
    elif grade == 2:
        points = 8
        state["score"] += points
        state["streak"] = 0
    else:
        state["streak"] = 0
        state["gauge"] = max(0, state["gauge"] - 1)
    return points


def main() -> int:
    log_path = (sys.argv[1] if len(sys.argv) > 1
                else str(out_path("game-run/flow_retry4.log")))
    chart_path = sys.argv[2] if len(sys.argv) > 2 else "data/songs/SR01/chart/hard.csv"

    hits = load_hits(log_path)
    notes = load_notes(chart_path)

    # 1) Score/gauge from the original grade sequence (the valid comparison).
    state = {"score": 0, "gauge": 20, "streak": 0}
    for hit in hits:
        apply_grade(hit["grade"], state)
    print("hits=%d" % len(hits))
    print("original grades: %s" % {GRADE_NAME[g]: sum(1 for h in hits if h["grade"] == g)
                                   for g in sorted({h["grade"] for h in hits})})
    print("clone score rules on original grades: score=%d gauge=%d" %
          (state["score"], state["gauge"]))

    # 2) Diagnostic: replay the judge time window [nowLo, now].
    # The original computes distance to the window, not to `now`:
    #   note < lo -> lo - note + 1; note > hi -> note - hi; inside -> 0.
    state = {"score": 0, "gauge": 20, "streak": 0}
    grade_match = 0
    for hit in hits:
        lo = hit["nowLo"]
        hi = hit["now"]
        note = hit["noteTime"]
        if note < lo:
            distance = lo - note + 1
        elif note > hi:
            distance = note - hi
        else:
            distance = 0
        for n in notes:
            if not n["judged"] and n["tick"] < lo - GOOD:
                n["judged"] = True
                apply_grade(0, state)
        best = None
        best_distance = GOOD + 1
        for n in notes:
            if n["judged"] or n["lane"] != hit["lane"]:
                continue
            d = abs(n["tick"] - note)
            if d <= GOOD and d < best_distance:
                best = n
                best_distance = d
        if best is None:
            continue
        best["judged"] = True
        grade = grade_for(distance)
        apply_grade(grade, state)
        if grade == hit["grade"]:
            grade_match += 1
    print("window replay: grade_match=%d/%d score=%d gauge=%d" %
          (grade_match, len(hits), state["score"], state["gauge"]))
    print("window = [nowLo, now]; grade distance is measured to this window")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
