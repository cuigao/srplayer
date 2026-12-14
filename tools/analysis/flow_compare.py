#!/usr/bin/env python3
"""Compare a clone Free Play trace with an original flow trace.

Clone trace is CSV from `srreader --flow-trace`.
Original trace is JSONL from srhook with SRHOOK_FLOW_WATCH=1.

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


def frame_intervals(rows: list[tuple[int, int]]) -> list[int]:
    """rows are (frame, tick) in order; returns tick deltas between frames."""
    unique: list[tuple[int, int]] = []
    for frame, tick in rows:
        if frame < 0:
            continue
        if not unique or unique[-1][0] != frame:
            unique.append((frame, tick))
    intervals: list[int] = []
    for index in range(1, len(unique)):
        if unique[index][0] != unique[index - 1][0] + 1:
            continue
        intervals.append(unique[index][1] - unique[index - 1][1])
    return intervals


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("clone", type=Path)
    parser.add_argument("original", type=Path)
    parser.add_argument("--tolerance", type=int, default=2)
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

    clone_frames = [
        (row["frame"], row["logic"]) for row in clone if row["phase"] == "RetryWait"
    ]
    original_frames = [
        (int(item.get("sub", -1)), int(item.get("f318", 0)))
        for item in original
        if int(item.get("state", 0)) == 6
    ]
    clone_intervals = frame_intervals(clone_frames)
    original_intervals = frame_intervals(original_frames)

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
    if clone_seq != original_seq:
        ok = False
        print("  DIFF: state sequence")
    print(f"frame_intervals clone={clone_intervals}")
    print(f"frame_intervals original={original_intervals}")
    if clone_intervals and original_intervals:
        if len(clone_intervals) != len(original_intervals) or any(
            abs(a - b) > args.tolerance
            for a, b in zip(clone_intervals, original_intervals)
        ):
            ok = False
            print("  DIFF: frame intervals")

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
