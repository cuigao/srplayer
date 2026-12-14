#!/usr/bin/env python3
"""Print Free Play state/countdown summaries from a hook JSONL or clone CSV.

Usage:
  python tools/analysis/flow_summary.py out/game-run/flow.log
  python tools/analysis/flow_summary.py out/traces/clone_fail.csv
"""

from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path

PHASE_TO_STATE = {
    "Idle": 0,
    "Intro": 1,
    "Track1": 2,
    "Play": 3,
    "Track3": 4,
    "Fade": 5,
    "RetryWait": 6,
    "Done": 0,
}


def load_rows(path: Path) -> list[dict]:
    if path.suffix.lower() == ".csv":
        with path.open(newline="", encoding="utf-8") as handle:
            return [
                {
                    "t": float(row["t_ms"]) / 1000.0,
                    "state": PHASE_TO_STATE.get(row["phase"], 0),
                    "sub": int(row["overlay_frame"]),
                    "count": int(row["countdown_ticks"]),
                    "gauge": int(row["gauge"]),
                    "score": int(row["score"]),
                    "src": "csv",
                }
                for row in csv.DictReader(handle)
            ]
    rows: list[dict] = []
    with path.open(encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if not line.startswith("{"):
                continue
            try:
                item = json.loads(line)
            except json.JSONDecodeError:
                continue
            if item.get("op") != "flow.trace":
                continue
            state = int(item.get("state", 0))
            if 1 <= state <= 7:
                rows.append(
                    {
                        "t": float(item.get("t", 0.0)),
                        "state": state,
                        "sub": int(item.get("sub", -1)),
                        "count": int(item.get("count", 0)),
                        "gauge": int(item.get("gauge", 0)),
                        "score": int(item.get("score", 0)),
                        "src": item.get("src", "hook"),
                    }
                )
    return rows


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("trace", type=Path)
    args = parser.parse_args()

    rows = load_rows(args.trace)
    if not rows:
        print("no flow rows")
        return 2

    seq: list[int] = []
    for row in rows:
        if not seq or seq[-1] != row["state"]:
            seq.append(row["state"])
    print(f"rows={len(rows)} sources={sorted({r['src'] for r in rows})}")
    print(f"state_sequence={seq}")

    for state in (1, 4, 5, 6):
        subset = [row for row in rows if row["state"] == state]
        if not subset:
            continue
        print(
            f"state {state}: t={subset[0]['t']:.3f}..{subset[-1]['t']:.3f} "
            f"count={subset[0]['count']}..{subset[-1]['count']}"
        )

    intro = [row for row in rows if row["state"] == 1]
    if intro:
        print("intro sub frames:")
        last = None
        for row in intro:
            if row["sub"] != last:
                print(f"  sub {row['sub']:2d} t={row['t']:.3f} tick={row['count']}")
                last = row["sub"]

    countdown = [row for row in rows if row["state"] == 6]
    if countdown:
        print("continue frames:")
        last = None
        for row in countdown:
            if row["sub"] != last:
                print(f"  frame {row['sub']:2d} t={row['t']:.3f} tick={row['count']}")
                last = row["sub"]
        if last == 11:
            print(f"  GAME OVER last t={countdown[-1]['t']:.3f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
