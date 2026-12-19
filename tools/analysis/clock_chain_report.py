#!/usr/bin/env python3
"""Clock-chain measurements for live hook logs and 30/60/144Hz fixtures.

Live mode:
  python tools/analysis/clock_chain_report.py live out/game-run/clock_pos1.log
  python tools/analysis/clock_chain_report.py live out/game-run/dinput_trace2.log

Reports:
  * DInput key-down timestamp -> judge.hit processing latency;
  * clock.sample `now` vs streamPos/2, 10ms quantum phase, `now-lo`, Present gaps;
  * flow.trace state-3 delta distribution.

Fixture mode:
  python tools/analysis/clock_chain_report.py fixture <fixture-dir> <hook-log>
      [--song data/songs/SR01]

Runs headless srreader with --judge-trace on the same fixture, reconstructs the
original scanner hi clock from each hit frame's fixture row audio (the hook's
logged `now` at 0x452000 is the stale previous 0x1B30 value, not the scanner
clock), and reports original/clone offset distributions plus any difference.
"""

from __future__ import annotations

import argparse
import collections
import csv
import json
import statistics
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
READER = ROOT / "build-cmake" / "Release" / "srreader.exe"
DEFAULT_SONG = ROOT / "data" / "songs" / "SR01"
TICK_RATE = 88200.0

DIK_LANE = {
    0x1E: 0, 0x1F: 1, 0x20: 2, 0x21: 3, 0x22: 8, 0x23: 9,
    0x24: 4, 0x25: 5, 0x26: 6, 0x27: 7,
    0x10: 10, 0x11: 11, 0x12: 12, 0x13: 13, 0x14: 18, 0x15: 19,
    0x16: 14, 0x17: 15, 0x18: 16, 0x19: 17,
    0x2C: 20, 0x2D: 21, 0x2E: 22, 0x2F: 23, 0x30: 28, 0x31: 29, 0x32: 24,
}
GRADE_NAME = {0: "Miss", 1: "Good", 2: "Great", 3: "Perfect"}


def load_jsonl(path: Path):
    rows = []
    with path.open(encoding="utf-8", errors="ignore") as handle:
        for line in handle:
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
    return ordered[min(len(ordered) - 1, int(round((p / 100.0) * (len(ordered) - 1))))]


def dist_text(values, scale=1.0):
    if not values:
        return "none"
    x = [v * scale for v in values]
    return (f"n={len(x)} min={min(x):.2f} p5={percentile(x, 5):.2f} "
            f"med={statistics.median(x):.2f} p95={percentile(x, 95):.2f} "
            f"max={max(x):.2f} mean={statistics.mean(x):.2f}")


def live(paths):
    for path in paths:
        rows = load_jsonl(path)
        hits = [r for r in rows if r.get("op") == "judge.hit"]
        downs = [r for r in rows if r.get("op") == "dinput.event" and
                 (int(r.get("value", 0)) & 0x80)]
        by_lane = collections.defaultdict(list)
        for event in downs:
            lane = DIK_LANE.get(int(event.get("ofs", -1)))
            if lane is not None:
                by_lane[lane].append(event)
        latencies = []
        unmatched = 0
        for hit in hits:
            lane = int(hit.get("lane", -1))
            candidates = [e for e in by_lane.get(lane, [])
                          if int(e.get("stamp", 0)) <= int(hit.get("tms", 0)) + 1]
            if not candidates:
                # Hook logs lane before difficulty collapse? DIK map is exact
                # for Hard traces used here; try nearest stamp <= tms.
                candidates = [e for e in downs
                              if int(e.get("stamp", 0)) <= int(hit.get("tms", 0)) + 1]
            event = max(candidates, key=lambda e: int(e.get("stamp", 0))) if candidates else None
            if event is None:
                unmatched += 1
                continue
            delta = int(hit["tms"]) - int(event["stamp"])
            if 0 <= delta <= 100:
                latencies.append(delta)
            else:
                unmatched += 1

        print(f"== {path} ==")
        print(f"ops: judge.hit={len(hits)} dinput.down={len(downs)} "
              f"flow.trace={sum(1 for r in rows if r.get('op') == 'flow.trace')} "
              f"clock.sample={sum(1 for r in rows if r.get('op') == 'clock.sample')}")
        print("input: keydown timestamp -> judge.hit latency_ms "
              f"{dist_text(latencies)} histogram="
              f"{dict(sorted(collections.Counter(latencies).items()))}"
              f" unmatched={unmatched}")

        samples = [r for r in rows if r.get("op") == "clock.sample" and
                   int(r.get("streamPos", -1)) >= 0]
        if samples:
            diff = collections.Counter(
                int(r["now"]) - int(r["streamPos"]) // 2 for r in samples)
            phase = collections.Counter(int(r["now"]) % 882 for r in samples)
            widths = collections.Counter(int(r["now"]) - int(r["lo"]) for r in samples)
            gaps = [int(b["tms"]) - int(a["tms"])
                    for a, b in zip(samples, samples[1:])
                    if int(b["tms"]) >= int(a["tms"])]
            print(f"clock.sample: n={len(samples)} "
                  f"now-streamPos/2={diff.most_common(6)} "
                  f"now%882={phase.most_common(4)} "
                  f"now-lo={widths.most_common(6)}")
            print("present gap_ms " + dist_text(gaps))
        else:
            print("clock.sample: none active")

        flows = [r for r in rows if r.get("op") == "flow.trace"]
        state3 = [int(r.get("delta", 0)) for r in flows if int(r.get("state", -1)) == 3]
        if state3:
            print("flow state3 delta="
                  f"{dict(sorted(collections.Counter(state3).items()))}")
        print()


def fixture(args):
    fixture_dir = Path(args.fixture)
    log_path = Path(args.log)
    song = Path(args.song)
    rows = load_jsonl(log_path)
    frame_to_index = {}
    raw_hits = []
    for row in rows:
        if row.get("op") == "fixture.frame":
            frame_to_index[int(row["frame"])] = int(row["index"])
        elif row.get("op") == "judge.hit":
            raw_hits.append(row)
    if not frame_to_index:
        print("fixture: no fixture.frame records", file=sys.stderr)
        return 1
    max_index = max(frame_to_index.values())
    with (fixture_dir / "frames.csv").open(newline="", encoding="utf-8") as handle:
        frame_rows = list(csv.DictReader(handle))
    audio = [int(r["audio"]) for r in frame_rows]

    original = []
    for hit in raw_hits:
        index = frame_to_index.get(int(hit["frame"]))
        if index is None or index >= len(audio):
            continue
        original.append((index, int(hit["lane"]), int(hit["noteTime"]),
                         int(hit["grade"]), int(hit["noteTime"]) - audio[index]))
    original = [h for h in original if h[0] <= max_index]

    out_dir = ROOT / "out" / "clock_report"
    out_dir.mkdir(parents=True, exist_ok=True)
    trace_path = out_dir / (fixture_dir.name + ".judge.csv")
    cmd = [
        str(READER), "--song", str(song),
        "--fixture", str(fixture_dir / "frames.csv"),
        "--fixture-inputs", str(fixture_dir / "inputs.csv"),
        "--difficulty", "hard", "--input-offset-ms", "0",
        "--judge-trace", str(trace_path),
    ]
    result = subprocess.run(cmd, capture_output=True, timeout=180)
    if result.returncode != 0:
        print("srreader failed: " + result.stderr.decode("utf-8", "replace")[-800:],
              file=sys.stderr)
        return 1
    clone_rows = []
    with trace_path.open(newline="", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            if row.get("auto") == "1":
                continue
            clone_rows.append(row)
    by_note_lane = collections.defaultdict(list)
    for row in clone_rows:
        by_note_lane[(int(row["note_tick"]), int(row["lane"]))].append(row)

    offset_diffs = []
    unmatched = 0
    grade_mismatch = 0
    used = 0
    for _, lane, note, grade, offset in original:
        want = GRADE_NAME.get(grade, "?")
        candidates = by_note_lane.get((note, lane), [])
        pick = next((r for r in candidates if r["grade"] == want), None)
        if pick is None:
            # Empty-key Miss rows in the clone trace are key hits with
            # note_tick=0; they are not candidates for a real note.
            unmatched += 1
            continue
        used += 1
        if pick["grade"] != want:
            grade_mismatch += 1
        diff = int(pick["offset_words"]) - offset
        if diff:
            offset_diffs.append(diff)

    offsets = [h[4] for h in original]
    grades = collections.Counter(GRADE_NAME.get(h[3], "?") for h in original)
    print(f"== fixture {fixture_dir.name} (max_index={max_index}) ==")
    print(f"original key hits={len(original)} clone matched={used} "
          f"unmatched={unmatched} grade_mismatch={grade_mismatch} "
          f"offset_diffs={len(offset_diffs)}"
          + (f" values={collections.Counter(offset_diffs).most_common(6)}"
             if offset_diffs else ""))
    print("grades=" + str(dict(sorted(grades.items()))))
    print(f"offset note-now (ms) original: {dist_text(offsets, 1000.0 / TICK_RATE)}")
    if offsets:
        print(f"offset range (ms): min={min(offsets) * 1000.0 / TICK_RATE:.2f} "
              f"max={max(offsets) * 1000.0 / TICK_RATE:.2f}")
    ok = not offset_diffs and unmatched == 0 and grade_mismatch == 0
    return 0 if ok else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="mode", required=True)
    live_parser = sub.add_parser("live")
    live_parser.add_argument("logs", nargs="+", type=Path)
    fixture_parser = sub.add_parser("fixture")
    fixture_parser.add_argument("fixture", type=Path)
    fixture_parser.add_argument("log", type=Path)
    fixture_parser.add_argument("--song", type=Path, default=DEFAULT_SONG)
    args = parser.parse_args()
    if args.mode == "live":
        live(args.logs)
        return 0
    return fixture(args)


if __name__ == "__main__":
    raise SystemExit(main())
