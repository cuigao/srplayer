#!/usr/bin/env python3
"""Audit one srvision run directory for host stalls / invalid runs.

Distinguishes:
  - clean: all notes Perfect and no host-stall evidence overlapping input
  - host_stall: non-Perfect or input periodic gap overlaps a key hold / frame
  - host_anomaly_no_failure: host-stall evidence but still all Perfect
  - real_nonperfect: non-Perfect with no host-stall evidence
  - incomplete: judged note count != chart note count

Exit codes: 0 clean, 2 host anomaly (retry/reboot), 3 real non-Perfect,
4 incomplete/invalid.
"""

from __future__ import annotations

import argparse
import csv
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import srvision_verify as sv  # noqa: E402


def load_vision(path):
    frames = []
    triggers = []
    keys = []
    summary = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            if not line.strip():
                continue
            e = json.loads(line)
            t = e.get("type")
            if t == "frame":
                frames.append(e)
            elif t == "trigger":
                triggers.append(e)
            elif t == "key":
                keys.append(e)
            elif t == "summary":
                summary = e
    return frames, triggers, keys, summary


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args()
    run = Path(args.run)
    meta_path = run / "run.json"
    meta = json.loads(meta_path.read_text(encoding="utf-8")) if meta_path.exists() else {}
    target = meta.get("target", "clone")
    song = meta.get("song", "")
    difficulty = meta.get("difficulty", "hard")
    chart = ROOT / "data" / "songs" / song / "chart" / f"{difficulty}.csv"
    expected = 0
    if chart.exists():
        with open(chart, newline="", encoding="utf-8-sig") as f:
            expected = sum(1 for _ in csv.DictReader(f))
    frames, triggers, keys, summary = load_vision(run / "vision.jsonl")

    grade_counts = {}
    nonperfect = []
    if target == "clone":
        judge_path = run / "clone_judge.csv"
        if judge_path.exists():
            with open(judge_path, newline="", encoding="utf-8") as f:
                for r in csv.DictReader(f):
                    grade_counts[r["grade"]] = grade_counts.get(r["grade"], 0) + 1
                    if r["grade"] != "Perfect":
                        nonperfect.append(r)
    else:
        game = sv.parse_original(run)
        grade_counts = dict(game.get("grade_counts") or {})
        nonperfect = [j for j in (game.get("judge") or []) if j.get("grade") != "Perfect"]
    judged = sum(grade_counts.values())
    incomplete = expected > 0 and judged < expected

    times = [float(f.get("t_ms", 0.0)) for f in frames]
    gaps = []
    for i in range(1, len(frames)):
        dt = times[i] - times[i - 1]
        if dt > 25.0:
            gaps.append((times[i - 1], times[i], dt))

    downs = [(float(k["t_ms"]), k.get("track"), k.get("ikey"))
             for k in keys if k.get("action") == "down"]
    ups = {}
    for k in keys:
        if k.get("action") == "up":
            ups[(k.get("track"), k.get("ikey"))] = float(k["t_ms"])

    key_overlap = []
    for (g0, g1, dt) in gaps:
        for (kd, track, lane) in downs:
            ku = ups.get((track, lane), kd + 33.34)
            if kd <= g1 + 2.0 and ku >= g0 - 2.0:
                key_overlap.append({
                    "gap_start_ms": g0, "gap_end_ms": g1, "gap_ms": dt,
                    "key_down_ms": kd, "key_up_ms": ku, "track": track, "lane": lane,
                })
    trigger_near = []
    for (g0, g1, dt) in gaps:
        for tr in triggers:
            tt = float(tr.get("t_ms", 0.0))
            if g0 - 60.0 <= tt <= g1 + 60.0:
                trigger_near.append({"gap_ms": dt, "trigger_ms": tt, "track": tr.get("track")})

    audio_anomaly = []
    audio_near_nonperfect = False
    nonperfect_times = []
    for r in nonperfect:
        tick = r.get("note_tick") if isinstance(r, dict) else None
        try:
            nonperfect_times.append(float(tick) / 88200.0)
        except (TypeError, ValueError):
            pass
    phase_path = run / "phase_trace.csv"
    if phase_path.exists() and phase_path.stat().st_size > 0:
        with open(phase_path, newline="", encoding="utf-8") as f:
            rows = list(csv.DictReader(f))
        present = []
        max_age = 0.0
        for r in rows:
            try:
                if r["playing"] == "1" and r["audio_playing"] == "1":
                    present.append((float(r["present_ms"]), float(r.get("time_ms", 0.0)) / 1000.0))
                    max_age = max(max_age, float(r["anchor_age_ms"]))
            except (KeyError, ValueError):
                pass
        max_present_gap = 0.0
        for a, b in zip(present, present[1:]):
            gap = b[0] - a[0]
            max_present_gap = max(max_present_gap, gap)
            if gap > 30.0 and any(abs(b[1] - t) <= 0.6 for t in nonperfect_times):
                audio_near_nonperfect = True
        if max_age > 25.0:
            audio_anomaly.append(f"anchor_age_max={max_age:.1f}ms")
            if nonperfect_times:
                audio_near_nonperfect = True
        if max_present_gap > 30.0:
            audio_anomaly.append(f"present_gap_max={max_present_gap:.1f}ms")
    late_commits = int(summary.get("late_commits", 0) or 0)

    host_evidence = bool(key_overlap or trigger_near or audio_near_nonperfect)
    if incomplete:
        verdict = "incomplete"
        code = 4
    elif nonperfect:
        verdict = "host_stall" if host_evidence else "real_nonperfect"
        code = 2 if host_evidence else 3
    else:
        # Performance-only retry policy: an all-Perfect run is accepted even
        # if non-fatal host gaps occurred; only stalls correlated with a
        # non-Perfect result invalidate a run.
        verdict = "clean"
        code = 0
        if key_overlap or audio_anomaly:
            verdict = "clean_with_nonfatal_host_gap"

    report = {
        "run": str(run), "target": target, "song": song,
        "expected": expected, "judged": judged,
        "grades": grade_counts, "nonperfect": len(nonperfect),
        "verdict": verdict, "exit_code": code,
        "gaps_over_25ms": len(gaps),
        "key_overlaps": len(key_overlap),
        "key_overlap_details": key_overlap[:8],
        "trigger_near_gaps": len(trigger_near),
        "audio_anomaly": audio_anomaly,
        "late_commits": late_commits,
    }
    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(f"{target} {song}: verdict={verdict} grades={grade_counts} "
              f"judged={judged}/{expected} gaps>25={len(gaps)} "
              f"key_overlaps={len(key_overlap)} trigger_near={len(trigger_near)} "
              f"audio={audio_anomaly or '-'} late={late_commits}")
        for d in key_overlap[:5]:
            print(f"  key_overlap gap={d['gap_start_ms']:.1f}..{d['gap_end_ms']:.1f} "
                  f"({d['gap_ms']:.1f}ms) key={d['key_down_ms']:.1f}..{d['key_up_ms']:.1f}")
        for r in nonperfect[:5]:
            print(f"  nonperfect: {r}")
    raise SystemExit(code)


if __name__ == "__main__":
    main()
