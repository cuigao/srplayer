#!/usr/bin/env python3
"""Summarise C2 (logic update) cadence from an srhook tick trace.

Usage:
    python tools/analysis/clock_cadence.py out/game-run/tick.log

Run the game with:

    SRHOOK_TICK_WATCH=1
    SRHOOK_TICK_SET=1   # update/clefcall/input/lamp
    SRHOOK_TICK_SET=2   # automiss/scan/judge/clefdec
    SRHOOK_TICK_SET=3   # event/judgeret/grade/panel

Collect one file per set (and per FPSMode/refresh rate).  The script reports
per-function call rate, inter-arrival gaps, and the ratio against Present.
"""

from __future__ import annotations

import json
import math
import statistics
import sys


def load(path):
    rows = []
    with open(path, encoding="utf-8", errors="ignore") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                rows.append(json.loads(line))
            except json.JSONDecodeError:
                pass
    return rows


def percentile(values, p):
    if not values:
        return 0.0
    ordered = sorted(values)
    index = min(len(ordered) - 1, max(0, int(round((p / 100.0) * (len(ordered) - 1)))))
    return ordered[index]


def cadence(rows):
    if not rows:
        return None
    rows.sort(key=lambda r: r.get("t", 0.0))
    times = [r["t"] for r in rows if "t" in r]
    if len(times) < 2:
        return None
    window = times[-1] - times[0]
    if window <= 0:
        return None
    gaps = [(b - a) * 1000.0 for a, b in zip(times, times[1:]) if b > a]
    return {
        "n": len(times),
        "window": window,
        "rate": len(times) / window,
        "gap_median": statistics.median(gaps),
        "gap_p95": percentile(gaps, 95),
        "gap_min": min(gaps),
        "gap_max": max(gaps),
    }


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 1
    rows = load(argv[1])

    ops = {}
    for row in rows:
        key = row.get("op", "?")
        ops[key] = ops.get(key, 0) + 1
    print("ops:", ", ".join(f"{k}={v}" for k, v in sorted(ops.items()))[:2000])

    frames = [r for r in rows if r.get("op") == "frame"]
    present = cadence(frames)
    print("\n== Present ==")
    if present:
        print(f"frames={present['n']} rate={present['rate']:.2f}/s "
              f"gap_median={present['gap_median']:.1f}ms p95={present['gap_p95']:.1f}ms")
    else:
        print("no frame rows")

    ticks = [r for r in rows if r.get("op") == "clock.tick"]
    by_fn = {}
    for row in ticks:
        by_fn.setdefault(row.get("fn", "?"), []).append(row)

    print("\n== clock.tick ==")
    if not ticks:
        print("none (SRHOOK_TICK_WATCH not enabled?)")
    for fn, group in sorted(by_fn.items()):
        info = cadence(group)
        if info is None:
            print(f"{fn}: too few samples")
            continue
        ratio = info["rate"] / present["rate"] if present and present["rate"] else 0.0
        print(f"{fn}: n={info['n']} rate={info['rate']:.2f}/s "
              f"ratio_vs_present={ratio:.2f} "
              f"gap_median={info['gap_median']:.1f}ms "
              f"p95={info['gap_p95']:.1f}ms "
              f"min={info['gap_min']:.1f} max={info['gap_max']:.1f}")

    print("\n== verdict hints ==")
    if present:
        for fn, group in sorted(by_fn.items()):
            info = cadence(group)
            if info is None:
                continue
            ratio = info["rate"] / present["rate"]
            if 0.9 <= ratio <= 1.1:
                hint = "same cadence as Present (per-frame)"
            elif 0.4 <= ratio <= 0.6:
                hint = "half of Present (30Hz divider or 30Hz timer)"
            elif 0.2 <= ratio <= 0.3:
                hint = "quarter of Present (15Hz divider?)"
            else:
                hint = "independent of Present (timer?)"
            print(f"  {fn}: {hint}")

    print("\n== timeSetEvent ==")
    for row in rows:
        if row.get("op") == "winmm.timer":
            print(f"  delay={row.get('delay')} resolution={row.get('resolution')} "
                  f"callback={row.get('callback')} cbRva={row.get('cbRva')} "
                  f"caller={row.get('caller')}")
            break

    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
