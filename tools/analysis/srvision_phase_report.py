#!/usr/bin/env python3
"""Summarize clone phase_trace.csv (and optional live judge margins).

Reports active-playback audio-cursor drift, deltaTicks histogram, scan-window
widths, and (if clone_live_judge.csv exists) the worst Perfect-window distance
using the same distance rule as RhythmJudge::handleKeyWindow.
"""

from __future__ import annotations

import argparse
import collections
import csv
import json
import math
from pathlib import Path


def percentile(values, p):
    if not values:
        return 0.0
    ordered = sorted(values)
    if len(ordered) == 1:
        return ordered[0]
    pos = p * (len(ordered) - 1)
    lo = int(pos)
    hi = min(lo + 1, len(ordered) - 1)
    frac = pos - lo
    return ordered[lo] * (1.0 - frac) + ordered[hi] * frac


def slope(xs, ys):
    n = len(xs)
    if n < 2:
        return 0.0
    mx = sum(xs) / n
    my = sum(ys) / n
    den = sum((x - mx) ** 2 for x in xs)
    if den <= 0.0:
        return 0.0
    return sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / den


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run", help="run directory containing phase_trace.csv")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args()
    run = Path(args.run)
    trace_path = run / "phase_trace.csv"
    with open(trace_path, newline="", encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    active = [r for r in rows if r["playing"] == "1" and r["audio_playing"] == "1"]
    if not active:
        raise SystemExit("no active playback rows in phase_trace.csv")
    t = [float(r["time_ms"]) / 1000.0 for r in active]
    drift = [float(r["audio_drift_ms"]) for r in active]
    age = [float(r["anchor_age_ms"]) for r in active]
    delta_hist = collections.Counter(int(r["delta_ticks"]) for r in active)
    widths = []
    for r in active:
        if int(r["scan"]) and int(r["delta_ticks"]) > 0:
            widths.append((int(r["judge_hi_words"]) - int(r["judge_lo_words"])) / 88.2)
    width_hist = collections.Counter(round(w, 1) for w in widths)
    slope_ms_per_s = slope(t, drift)
    report = {
        "run": str(run),
        "active_rows": len(active),
        "time_range_s": [t[0], t[-1]],
        "drift_ms": {
            "start": drift[0], "end": drift[-1],
            "min": min(drift), "max": max(drift),
            "slope_ms_per_s": slope_ms_per_s,
            "slope_ppm": slope_ms_per_s * 1000.0,
            "total_over_song_ms": slope_ms_per_s * (t[-1] - t[0]),
        },
        "anchor_age_ms": {
            "mean": sum(age) / len(age),
            "std": math.sqrt(sum((x - sum(age) / len(age)) ** 2 for x in age) / len(age)),
            "max": max(age),
        },
        "delta_ticks": dict(sorted(delta_hist.items())),
        "scan_window_width_ms": {
            "count": len(widths),
            "mean": sum(widths) / len(widths) if widths else 0.0,
            "p50": percentile(widths, 0.5),
            "p95": percentile(widths, 0.95),
            "min": min(widths) if widths else 0.0,
            "max": max(widths) if widths else 0.0,
            "hist": dict(sorted(width_hist.items())),
        },
    }
    live_path = run / "clone_live_judge.csv"
    if live_path.exists():
        with open(live_path, newline="", encoding="utf-8") as f:
            live = list(csv.DictReader(f))
        distances = []
        grades = collections.Counter()
        for r in live:
            note = int(r["note_tick"])
            lo = int(r["lo_words"])
            hi = int(r["hi_words"])
            d = lo - note + 1 if note < lo else (note - hi if note > hi else 0)
            distances.append(d / 88.2)
            grades[r["grade"]] += 1
        report["judge"] = {
            "grades": dict(grades),
            "max_distance_ms": max(distances) if distances else 0.0,
            "min_margin_ms": 13.333333 - max(distances) if distances else 0.0,
            "p99_9_distance_ms": percentile(distances, 0.999),
        }
    if args.json:
        print(json.dumps(report, indent=2))
        return
    print(f"run={run} active_rows={len(active)} time={t[0]:.2f}..{t[-1]:.2f}s")
    print(f"drift: start={drift[0]:.3f} end={drift[-1]:.3f} min={min(drift):.3f} "
          f"max={max(drift):.3f} slope={slope_ms_per_s*1000.0:.2f}ppm "
          f"over_song={slope_ms_per_s*(t[-1]-t[0]):.3f}ms")
    print(f"anchor_age_ms: mean={report['anchor_age_ms']['mean']:.2f} "
          f"std={report['anchor_age_ms']['std']:.2f} max={max(age):.2f}")
    print(f"delta_ticks={dict(sorted(delta_hist.items()))}")
    print(f"scan_window_ms: n={len(widths)} mean={report['scan_window_width_ms']['mean']:.2f} "
          f"p50={report['scan_window_width_ms']['p50']:.2f} "
          f"p95={report['scan_window_width_ms']['p95']:.2f} "
          f"min={report['scan_window_width_ms']['min']:.2f} "
          f"max={report['scan_window_width_ms']['max']:.2f}")
    if "judge" in report:
        j = report["judge"]
        print(f"judge: {j['grades']} max_distance={j['max_distance_ms']:.3f}ms "
              f"min_margin={j['min_margin_ms']:.3f}ms p99.9={j['p99_9_distance_ms']:.2f}ms")


if __name__ == "__main__":
    main()
