#!/usr/bin/env python3
"""Report the step size of the game's audio clock from srhook logs.

Usage:
  python tools/analysis/clock_steps.py out/game-run/trace.log
  python tools/analysis/clock_steps.py out/game-run/judge.log --op judge.hit

Reads JSONL produced by srhook. For each trace entry with a `now` field,
records the unique sequence and histograms the differences.
"""

from __future__ import annotations

import argparse
import collections
import json
from pathlib import Path

WORDS_PER_SECOND = 88200.0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("log", type=Path)
    ap.add_argument("--op", action="append", default=[])
    args = ap.parse_args()

    ops = set(args.op) or {"judge.trace", "judge.hit", "clock.sample"}
    values: list[int] = []
    n = 0
    with args.log.open("r", encoding="utf-8", errors="replace") as f:
        for line in f:
            try:
                obj = json.loads(line)
            except json.JSONDecodeError:
                continue
            if obj.get("op") not in ops:
                continue
            now = obj.get("now")
            if not isinstance(now, int) or now < 0:
                continue
            n += 1
            if not values or now != values[-1]:
                values.append(now)

    if len(values) < 2:
        print("not enough samples")
        return 1

    diffs = [b - a for a, b in zip(values, values[1:])]
    hist = collections.Counter(diffs)
    print(f"op={sorted(ops)} samples={n} unique={len(values)}")
    print("step_words  count  step_ms")
    for step, count in hist.most_common(20):
        print(f"{step:10d} {count:6d} {step / (WORDS_PER_SECOND / 1000.0):8.3f}")
    print(
        "min=%d max=%d  882-word multiples: %s"
        % (
            min(diffs),
            max(diffs),
            all(d % 882 == 0 for d in diffs),
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
