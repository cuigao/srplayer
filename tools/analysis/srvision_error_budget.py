#!/usr/bin/env python3
"""Decompose srvision precise-run timing error from an existing run directory.

Inputs:
  vision.jsonl          trigger/key/meta logs from srvision_player
  clone_judge.csv       per-note grade + offset_words
  clone_live_judge.csv  precise-clock mapping metadata (event_ts/handle/anchor)

For each judged note, exact identity:
  -offset_ms = plan_error_ms + key_error_ms + poll_latency_ms
where
  plan_error_ms = planned_due in steady clock - ideal note time from the audio anchor
  key_error_ms  = actual keydown QPC - planned_due QPC
  poll_latency_ms = input-poller QPC - actual keydown QPC

Only rows with nonzero live-judge metadata are analyzed (precise clock runs).
No PyTorch or game process is required.
"""

from __future__ import annotations

import argparse
import collections
import csv
import json
import statistics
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


def stats(values):
    if not values:
        return {"n": 0}
    return {
        "n": len(values),
        "mean": statistics.fmean(values),
        "std": statistics.pstdev(values),
        "min": min(values),
        "max": max(values),
        "p1": percentile(values, 0.01),
        "p99": percentile(values, 0.99),
    }


def load_jsonl(path):
    with open(path, encoding="utf-8") as f:
        return [json.loads(line) for line in f if line.strip()]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run", help="run directory (contains vision.jsonl, clone_judge.csv, clone_live_judge.csv)")
    ap.add_argument("--json", action="store_true", help="emit JSON instead of text")
    args = ap.parse_args()

    run = Path(args.run)
    events = load_jsonl(run / "vision.jsonl")
    meta = next((e for e in events if e.get("type") == "meta"), {})
    freq = float(meta.get("qpc_freq", 0) or 0)
    triggers = [e for e in events if e.get("type") == "trigger"]
    keys = [e for e in events if e.get("type") == "key" and e.get("action") == "down"]
    key_by_track = {k.get("track"): k for k in keys}

    with open(run / "clone_judge.csv", newline="", encoding="utf-8") as f:
        judge = list(csv.DictReader(f))
    with open(run / "clone_live_judge.csv", newline="", encoding="utf-8") as f:
        live = list(csv.DictReader(f))
    if len(judge) != len(live):
        raise SystemExit(f"judge/live row mismatch: {len(judge)} != {len(live)}")
    for j, l in zip(judge, live):
        if j["note_tick"] != l["note_tick"] or j["lane"] != l["lane"]:
            raise SystemExit("judge and live rows are not aligned")
    if not any(float(r.get("anchor_ms") or 0) > 0 for r in live):
        raise SystemExit("live judge trace has no precise-clock metadata (original clock?)")
    if freq <= 0:
        raise SystemExit("vision meta qpc_freq missing")

    triggers_by_lane = collections.defaultdict(list)
    live_by_lane = collections.defaultdict(list)
    judge_by_lane = collections.defaultdict(list)
    for t in triggers:
        triggers_by_lane[int(t["ikey"])].append(t)
    for j, l in zip(judge, live):
        lane = int(j["lane"])
        judge_by_lane[lane].append(j)
        live_by_lane[lane].append(l)

    rows = []
    for lane in sorted(judge_by_lane):
        ts = sorted(triggers_by_lane.get(lane, []), key=lambda e: e["t_ms"])
        js = sorted(judge_by_lane[lane], key=lambda r: int(r["note_tick"]))
        ls = sorted(live_by_lane[lane], key=lambda r: int(r["note_tick"]))
        if not (len(ts) == len(js) == len(ls)):
            raise SystemExit(f"lane {lane}: triggers/judge/live counts {len(ts)}/{len(js)}/{len(ls)} differ")
        for t, j, l in zip(ts, js, ls):
            k = key_by_track.get(t.get("track"))
            if k is None or not t.get("planned_due_qpc"):
                continue
            offset = int(j["offset_words"]) / 88.2
            key_err = (int(k["qpc"]) - int(t["planned_due_qpc"])) / freq * 1000.0
            poll_lat = (int(l["handle_qpc"]) - int(k["qpc"])) / freq * 1000.0
            anchor_ms = float(l["anchor_ms"])
            anchor_words = int(l["anchor_words"])
            note = int(j["note_tick"])
            ideal_ms = anchor_ms + (note - anchor_words) / 88.2
            event_ts = float(l["event_ts_ms"])
            clock_offset_ms = event_ts - int(l["handle_qpc"]) / freq * 1000.0
            planned_ms = int(t["planned_due_qpc"]) / freq * 1000.0 + clock_offset_ms
            plan_err = planned_ms - ideal_ms
            rows.append({
                "lane": lane, "grade": j["grade"], "offset_ms": offset,
                "plan_err_ms": plan_err, "key_err_ms": key_err,
                "poll_lat_ms": poll_lat, "late_commit_ms": float(t.get("late_commit_ms", 0) or 0),
                "anchor_zero_jitter_ms": anchor_ms - anchor_words / 88.2,
                "v": float(t["v"]), "x": float(t["x"]),
                "fit_x": float(t.get("fit_x", t["x"])),
                "fit_rmse": float(t.get("fit_rmse", 0) or 0),
                "schedule_margin_ms": float(t.get("schedule_margin_ms", 0) or 0),
            })

    identity = [abs((-r["offset_ms"]) - (r["plan_err_ms"] + r["key_err_ms"] + r["poll_lat_ms"]))
                for r in rows]
    budget = {key: stats([r[key] for r in rows]) for key in (
        "offset_ms", "plan_err_ms", "key_err_ms", "poll_lat_ms",
        "late_commit_ms", "anchor_zero_jitter_ms", "v", "x", "fit_x",
        "fit_rmse", "schedule_margin_ms")}
    ontime = [r for r in rows if r["late_commit_ms"] <= 0]
    late = [r for r in rows if r["late_commit_ms"] > 0]
    report = {
        "run": str(run),
        "judged_rows": len(rows),
        "late_fraction": len(late) / len(rows) if rows else 0.0,
        "max_identity_residual_ms": max(identity) if identity else 0.0,
        "all": budget,
        "on_time": stats([r["offset_ms"] for r in ontime]),
        "late": stats([r["offset_ms"] for r in late]),
        "plan_error_on_time": stats([r["plan_err_ms"] for r in ontime]),
        "late_commits": sum(1 for r in rows if r["late_commit_ms"] > 0),
    }
    if args.json:
        print(json.dumps(report, indent=2))
        return
    print(f"run={run} judged={len(rows)} late={report['late_commits']} "
          f"max_identity_residual={report['max_identity_residual_ms']:.4f}ms")
    for name in ("offset_ms", "plan_err_ms", "key_err_ms", "poll_lat_ms",
                 "late_commit_ms", "anchor_zero_jitter_ms"):
        s = budget[name]
        print(f"{name:22s} n={s['n']:4d} mean={s['mean']:9.3f} std={s['std']:7.3f} "
              f"p1={s['p1']:8.3f} p99={s['p99']:8.3f} min={s['min']:8.3f} max={s['max']:8.3f}")


if __name__ == "__main__":
    main()
