"""Verify a real 144 FPS fixture run with SRHOOK_FIXTURE_NOPRESENT=1.

Reads an original hook log captured with:
  original_fixture_run.py <fixture> <log> --fps 144 --no-present --wait-index N

computes the consumed fixture frame rate from fixture.frame/flow.trace tms,
then runs headless srplayer on the same fixture and compares hits and score up
to the last consumed fixture index.

Usage:
  python tools/analysis/fixture_144_check.py <fixture-dir> <hook-log>
"""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
READER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
SONG = ROOT / "data" / "songs" / "SR01"


def parse_log(log: Path):
    frames = {}
    frame_tms = {}
    hits_raw = []
    flow = []
    with log.open("r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if not line.startswith("{"):
                continue
            try:
                item = json.loads(line)
            except json.JSONDecodeError:
                continue
            op = item.get("op")
            if op == "fixture.frame":
                frames[int(item["frame"])] = int(item["index"])
            elif op == "judge.hit":
                hits_raw.append((int(item["frame"]), int(item["lane"]),
                                 int(item["noteTime"]), int(item["grade"])))
            elif op == "flow.trace":
                flow.append(item)
                if int(item.get("frame", -1)) in frames and "tms" in item:
                    frame_tms.setdefault(frames[int(item["frame"])], item["tms"])
    if not frames:
        raise RuntimeError("no fixture.frame records in log")
    max_idx = max(frames.values())
    hits = [(frames.get(frame), lane, note, grade)
            for frame, lane, note, grade in hits_raw if frame in frames]
    hits = [hit for hit in hits if hit[0] is not None and hit[0] <= max_idx]
    last_g = max(frames)
    score = 0
    for item in flow:
        if (item.get("state") == 3 and int(item.get("frame", -1)) <= last_g and
                "score" in item):
            score = int(item["score"])
    fps = None
    if 0 in frame_tms and max_idx in frame_tms and frame_tms[max_idx] > frame_tms[0]:
        fps = max_idx * 1000.0 / (frame_tms[max_idx] - frame_tms[0])
    return fps, max_idx, hits, score


def run_reader(fixture: Path):
    result = subprocess.run(
        [str(READER), "--song", str(SONG),
         "--fixture", str(fixture / "frames.csv"),
         "--fixture-inputs", str(fixture / "inputs.csv"),
         "--difficulty", "hard", "--input-offset-ms", "0"],
        capture_output=True, timeout=180)
    if result.returncode != 0:
        raise RuntimeError(
            "srplayer failed: " + result.stderr.decode("utf-8", "replace")[-1000:])
    hits = []
    scores = {}
    for line in result.stdout.decode("utf-8", "replace").splitlines():
        parts = line.split(",")
        if len(parts) == 5 and parts[0] == "hit":
            grade = {"Perfect": 3, "Great": 2, "Good": 1, "Miss": 0}.get(parts[4], -1)
            hits.append((int(parts[1]), int(parts[2]), int(parts[3]), grade))
        elif len(parts) == 9 and parts[0].isdigit():
            scores[int(parts[0])] = int(parts[5])
    return hits, scores


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    fixture = Path(sys.argv[1])
    log = Path(sys.argv[2])
    fps, max_idx, orig_hits, orig_score = parse_log(log)
    clone_hits, clone_scores = run_reader(fixture)
    clone_score = clone_scores.get(max_idx, 0)
    clone_window = [h for h in clone_hits if h[0] <= max_idx]
    mismatches = sum(1 for a, b in zip(orig_hits, clone_window) if a != b)
    mismatches += abs(len(orig_hits) - len(clone_window))
    score_match = orig_score == clone_score
    print(f"fps={fps:.2f}" if fps is not None else "fps=?", end=" ")
    print(f"max_idx={max_idx} orig_hits={len(orig_hits)} "
          f"clone_hits={len(clone_window)} orig_score={orig_score} "
          f"clone_score={clone_score} mismatch={mismatches} "
          f"score_match={int(score_match)}")
    return 0 if mismatches == 0 and score_match else 1


if __name__ == "__main__":
    raise SystemExit(main())
