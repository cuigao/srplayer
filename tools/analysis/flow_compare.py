#!/usr/bin/env python3
"""Compare a clone Free Play trace with an original flow trace.

Clone trace is CSV from `srplayer --flow-trace`.
Original trace is JSONL from srhook with
`SRHOOK_FLOW_WATCH=1 SRHOOK_FLOW_DETOUR=1 SRHOOK_TICK_SET=6`.

Usage:
  python tools/analysis/flow_compare.py out/traces/clone.csv out/game-run/flow.log
"""

from __future__ import annotations

import argparse
import csv
import json
import sys
from pathlib import Path


def load_clone(path: Path) -> list[dict]:
    rows: list[dict] = []
    with path.open(newline="", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            try:
                rows.append(
                    {
                        "t": float(row["t_ms"]) / 1000.0,
                        "logic": int(row["logic_tick"]),
                        "phase": row["phase"],
                        "count": int(row["countdown_ticks"]),
                        "frame": int(row["overlay_frame"]),
                        "result": int(row["result_code"]),
                        "gauge": int(row["gauge"]),
                        "score": int(row["score"]),
                    }
                )
            except (KeyError, ValueError):
                continue
    return rows


def load_original(path: Path) -> tuple[list[dict], list[dict]]:
    flow: list[dict] = []
    results: list[dict] = []
    with path.open(encoding="utf-8", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                item = json.loads(line)
            except json.JSONDecodeError:
                continue
            op = item.get("op")
            if op == "flow.trace":
                flow.append(item)
            elif op == "flow.result":
                results.append(item)
    return flow, results


def state_sequence(values: list[int]) -> list[int]:
    out: list[int] = []
    for value in values:
        if not out or out[-1] != value:
            out.append(value)
    return out


def frame_intervals(rows: list[tuple[int, float]]) -> list[int]:
    """rows are (frame, t_ms) in order; returns ms between frame changes."""
    unique: list[tuple[int, float]] = []
    for frame, t_ms in rows:
        if frame < 0:
            continue
        if not unique or unique[-1][0] != frame:
            unique.append((frame, t_ms))
    intervals: list[int] = []
    for index in range(1, len(unique)):
        intervals.append(round(unique[index][1] - unique[index - 1][1]))
    return intervals


def continue_transitions(rows: list[tuple[int, float]]) -> list[tuple[int, float]]:
    """rows are (frame, t_ms); returns (frame, t_ms) at each frame change."""
    out: list[tuple[int, float]] = []
    for frame, t_ms in rows:
        if frame < 0:
            continue
        if not out or out[-1][0] != frame:
            out.append((frame, round(t_ms)))
    return out


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("clone", type=Path)
    parser.add_argument("original", type=Path)
    parser.add_argument("--wall-tolerance", type=int, default=250,
                        help="max ms difference between continue frame intervals")
    parser.add_argument("--span-tolerance", type=int, default=500,
                        help="max ms difference between whole countdown spans")
    args = parser.parse_args()

    clone = load_clone(args.clone)
    original, results = load_original(args.original)
    if not clone or not original:
        print("missing trace data", file=sys.stderr)
        return 2

    clone_states = [
        {"Idle": 0, "Intro": 1, "Track1": 2, "Play": 3, "Track3": 4,
         "Fade": 5, "RetryWait": 6, "Done": 0}.get(row["phase"], 0)
        for row in clone
    ]
    original_states = [int(item.get("state", 0)) for item in original]
    clone_seq = state_sequence(clone_states)
    original_seq = state_sequence(original_states)

    # Clone traces start at the first gameplay frame; original logs start at
    # state 1. Drop the clone's synthetic trailing Done/0 first, then align
    # both at the first shared state (normally Play/3).
    while clone_seq and clone_seq[-1] == 0:
        clone_seq.pop()
    while original_seq and original_seq[-1] == 0:
        original_seq.pop()

    aligned_seq = original_seq
    if clone_seq and original_seq and clone_seq[0] != original_seq[0]:
        if clone_seq[0] in original_seq:
            aligned_seq = original_seq[original_seq.index(clone_seq[0]):]

    # Continue frame timing. Clone `countdown_ticks` is cumulative; the original
    # logs the per-call `delta` (1/30 s units), so accumulate it across calls.
    # The frame list is compared exactly; per-frame tick counts and wall time are
    # reported because the original adds the whole delta in one step and can
    # overshoot a 30/60 tick boundary under timer jitter.
    clone_ticks: list[tuple[int, int]] = []
    seen_clone: set[int] = set()
    has_retry = any(row["phase"] == "RetryWait" for row in clone)
    for row in clone:
        frame = row["frame"] if row["phase"] == "RetryWait" else (
            12 if row["phase"] == "Fade" and has_retry else None)
        if frame is None or frame < 0 or frame in seen_clone:
            continue
        seen_clone.add(frame)
        clone_ticks.append((frame, row["count"]))

    original_ticks: list[tuple[int, int]] = []
    seen_original: set[int] = set()
    cumulative = 0
    for item in original:
        state = int(item.get("state", 0))
        if state == 6:
            if "delta" in item:
                cumulative += int(item["delta"])
            else:
                cumulative += 1
            frame = int(item.get("sub", -1))
            if frame >= 0 and frame not in seen_original:
                seen_original.add(frame)
                original_ticks.append((frame, cumulative))
        elif state == 5 and seen_original and 12 not in seen_original:
            if "delta" in item:
                cumulative += int(item["delta"])
            seen_original.add(12)
            original_ticks.append((12, cumulative))
            break

    def tick_intervals(rows: list[tuple[int, int]]) -> list[int]:
        return [b[1] - a[1] for a, b in zip(rows, rows[1:])]

    clone_tick_intervals = tick_intervals(clone_ticks)
    original_tick_intervals = tick_intervals(original_ticks)

    clone_frames = [
        (row["frame"], row["t"] * 1000.0)
        for row in clone if row["phase"] == "RetryWait"
    ]
    original_frames = [
        (int(item.get("sub", -1)), float(item.get("t", 0.0)) * 1000.0)
        for item in original
        if int(item.get("state", 0)) == 6
    ]
    clone_intervals = frame_intervals(clone_frames)
    original_intervals = frame_intervals(original_frames)
    print(f"continue_transitions clone={continue_transitions(clone_frames)}")
    print(f"continue_transitions original={continue_transitions(original_frames)}")

    clone_result = next((row["result"] for row in reversed(clone) if row["result"] >= 0), -1)
    original_result = -1
    if results:
        original_result = int(results[-1].get("result", -1))
    else:
        original_result = next(
            (int(item.get("result", -1)) for item in reversed(original)
             if int(item.get("result", -1)) >= 0), -1)

    clone_track3 = next((row for row in clone if row["phase"] == "Track3"), None)
    original_track3 = next(
        (item for item in original if int(item.get("state", 0)) == 4), None)

    ok = True
    print(f"clone_rows={len(clone)} original_rows={len(original)}")
    print(f"state_sequence clone={clone_seq} original={original_seq}")
    if clone_seq != aligned_seq:
        ok = False
        print(f"  DIFF: state sequence (aligned original={aligned_seq})")
    elif aligned_seq != original_seq:
        print(f"  aligned original sequence={aligned_seq}")
    print(f"continue_ticks clone={clone_ticks} original={original_ticks}")
    print(f"frame_intervals_ticks clone={clone_tick_intervals} "
          f"original={original_tick_intervals}")
    clone_frame_list = [frame for frame, _ in clone_ticks]
    original_frame_list = [frame for frame, _ in original_ticks]
    if clone_frame_list != original_frame_list:
        ok = False
        print("  DIFF: continue frame list")
    else:
        print(f"continue frame list={clone_frame_list}")
    if clone_tick_intervals != original_tick_intervals:
        print("  note: per-frame tick counts differ; original adds the elapsed "
              "delta in one step and can overshoot 30/60 tick boundaries")
    print(f"frame_intervals_ms clone={clone_intervals}")
    print(f"frame_intervals_ms original={original_intervals}")
    if clone_intervals and original_intervals:
        if len(clone_intervals) != len(original_intervals) or any(
            abs(a - b) > args.wall_tolerance
            for a, b in zip(clone_intervals, original_intervals)
        ):
            print("  note: continue wall intervals differ beyond tolerance "
                  "(timer jitter; frame sequence is authoritative)")

    clone_span = (clone_frames[-1][1] - clone_frames[0][1]) if clone_frames else 0
    original_span = (
        original_frames[-1][1] - original_frames[0][1]) if original_frames else 0
    print(f"countdown_span_ms clone={round(clone_span)} "
          f"original={round(original_span)}")
    if abs(clone_span - original_span) > args.span_tolerance:
        ok = False
        print("  DIFF: countdown span")

    print(f"result clone={clone_result} original={original_result}")
    if clone_result != original_result:
        ok = False
        print("  DIFF: result code")

    if clone_track3 is not None and original_track3 is not None:
        print(
            "track3 clone gauge/score="
            f"{clone_track3['gauge']}/{clone_track3['score']} "
            "original gauge/score="
            f"{original_track3.get('gauge')}/{original_track3.get('score')}"
        )
        if (clone_track3["gauge"] != int(original_track3.get("gauge", -1)) or
                clone_track3["score"] != int(original_track3.get("score", -1))):
            print("  note: gauge/score differ (may be expected if input differs)")

    print("RESULT:", "OK" if ok else "DIFF")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
