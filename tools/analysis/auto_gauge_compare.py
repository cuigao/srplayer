#!/usr/bin/env python3
"""Compare AutoFree gauge-step timing between an original flow log and clone CSV.

Both sides are aligned by their first Play frame (original state 3 / clone Play).
Gauge changes are one per auto-hit until the gauge caps. The intervals show
whether note timing matches; the mean signed offset is the clock phase.

Usage:
  python tools/analysis/auto_gauge_compare.py \
    out/game-run/flow_sr01_judge.log \
    out/traces/clone_sr01_clear.csv
"""

from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path


def load_original(path: Path) -> tuple[float, list[int]]:
    rows = []
    with path.open(encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if not line.startswith("{"):
                continue
            try:
                item = json.loads(line)
            except json.JSONDecodeError:
                continue
            if item.get("op") == "flow.trace" and int(item.get("state", 0)) == 3:
                rows.append(item)
    play = next((float(row["t"]) for row in rows if "t" in row), 0.0)
    times: list[int] = []
    last = None
    for row in rows:
        gauge = int(row.get("gauge", 0))
        if gauge == last:
            continue
        last = gauge
        times.append(round((float(row.get("t", play)) - play) * 1000.0))
    return play, times


def load_clone(path: Path) -> tuple[float, list[int]]:
    rows = []
    with path.open(newline="", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            if row.get("phase") != "Play":
                continue
            rows.append(row)
    play_ms = float(rows[0]["t_ms"]) if rows else 0.0
    times: list[int] = []
    last = None
    for row in rows:
        gauge = int(row["gauge"])
        if gauge == last:
            continue
        last = gauge
        times.append(round(float(row["t_ms"]) - play_ms))
    return play_ms / 1000.0, times


def intervals(values: list[int]) -> list[int]:
    return [b - a for a, b in zip(values, values[1:])]


def stats(values: list[int]) -> tuple[float, int, int]:
    if not values:
        return 0.0, 0, 0
    absolute = [abs(value) for value in values]
    return sum(absolute) / len(absolute), max(absolute), min(absolute)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("original", type=Path)
    parser.add_argument("clone", type=Path)
    parser.add_argument("--tick-ms", type=float, default=1000.0 / 30.0)
    args = parser.parse_args()

    original_play, original_times = load_original(args.original)
    clone_play, clone_times = load_clone(args.clone)
    if not original_times or not clone_times:
        print("missing gauge changes")
        return 2

    count = min(len(original_times), len(clone_times))
    time_diffs = [
        clone_times[index] - original_times[index] for index in range(count)
    ]
    originals = intervals(original_times)
    clones = intervals(clone_times)
    count_intervals = min(len(originals), len(clones))
    interval_diffs = [
        clones[index] - originals[index] for index in range(count_intervals)
    ]
    mean_time, max_time, min_time = stats(time_diffs)
    mean_interval, max_interval, min_interval = stats(interval_diffs)

    print(f"original_play={original_play:.3f}s clone_play={clone_play:.3f}s")
    print(f"gauge_steps original={len(original_times)} clone={len(clone_times)}")
    print(f"first_change_ms original={original_times[0]} clone={clone_times[0]}")
    print(
        f"phase_diff_ms mean={sum(time_diffs) / len(time_diffs):+.1f} "
        f"abs_mean={mean_time:.1f} max={max_time} min={min_time}"
    )
    print(
        f"interval_diff_ms abs_mean={mean_interval:.2f} "
        f"max={max_interval} min={min_interval}"
    )
    print("first steps:")
    for index in range(min(8, count)):
        print(
            f"  step {index:2d} original={original_times[index]:6d} "
            f"clone={clone_times[index]:6d} diff={time_diffs[index]:+5d}"
        )
    limit = round(args.tick_ms)
    okay = max_interval <= limit
    print(
        f"verdict: interval max {max_interval} ms vs one logic tick {limit} ms "
        f"-> {'OK' if okay else 'DIFF'}"
    )
    return 0 if okay else 1


if __name__ == "__main__":
    raise SystemExit(main())
