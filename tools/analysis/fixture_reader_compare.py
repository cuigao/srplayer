"""Validate the headless `srreader --fixture` loop against recorded original logs.

The reader runs the genuine main loop (flow, judge, pending lanes, retry/abort
handling, render-state capture) but takes audio position, logic delta and DInput
events from a fixture instead of SDL/miniaudio. This script runs the reader on
the base/FAIL/CLEAR/RETRY/ABORT fixtures and the 13 jitter-matrix variants and
compares per-hit `index/lane/noteTime/grade`, score and fixture end state with
the saved original hook logs.

Usage:
  python tools/analysis/fixture_reader_compare.py [case-or-variant ...]
"""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
READER = ROOT / "build-cmake" / "Release" / "srreader.exe"
SONG = ROOT / "data" / "songs" / "SR01"

STATE_PHASE = {
    0: "Done",
    1: "Intro",
    2: "Track1",
    3: "Play",
    4: "Track3",
    5: "Fade",
    6: "RetryWait",
    7: "Done",
    -1: "Idle",
}

GRADE_NAME = {0: "Miss", 1: "Good", 2: "Great", 3: "Perfect"}

BASE_CASES = [
    ("base", "fixture_trace2", "flow_fixture2.log", []),
    ("fps30", "fixture_fps30", "flow_fixture_fps30_present.log", []),
    ("fps60", "fixture_fps60", "flow_fixture_fps60_present2.log", []),
    ("fail", "fixture_fail", "flow_fixture_fail.log", []),
    ("clear", "fixture_clear", "flow_fixture_clear.log", ["--auto-free", "1"]),
    ("retry", "fixture_retry4_enter", "flow_fixture_retry.log", []),
    ("abort", "fixture_abort", "flow_fixture_abort.log", []),
]


def parse_original(log_path: Path):
    frames_by_frame: dict[int, int] = {}
    hits_raw: list[tuple[int, int, int, int]] = []
    flow: list[dict] = []
    results: list[dict] = []
    with log_path.open("r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if not line.startswith("{"):
                continue
            try:
                item = json.loads(line)
            except json.JSONDecodeError:
                continue
            op = item.get("op")
            if op == "fixture.frame":
                frames_by_frame[int(item["frame"])] = int(item["index"])
            elif op == "judge.hit":
                hits_raw.append((
                    int(item["frame"]),
                    int(item["lane"]),
                    int(item["noteTime"]),
                    int(item["grade"]),
                ))
            elif op == "flow.trace":
                flow.append(item)
            elif op == "flow.result":
                results.append(item)
    hits = []
    for frame, lane, note, grade in hits_raw:
        idx = frames_by_frame.get(frame)
        if idx is not None:
            hits.append((idx, lane, note, grade))
    max_idx = max(frames_by_frame.values()) if frames_by_frame else 0
    last_g = max(frames_by_frame) if frames_by_frame else None
    score = 0
    last_flow = None
    for item in flow:
        if last_g is not None and int(item.get("frame", -1)) <= last_g:
            last_flow = item
            if int(item.get("state", 0)) == 3 and "score" in item:
                score = int(item["score"])
    # A fixture can stop just before the result transition; the original log
    # then contains a few extra frames after the fixture was exhausted. Only
    # compare the result when it happened inside the fixture window.
    result = None
    if results:
        last_result = results[-1]
        result_frame = int(last_result.get("frame", -1))
        if last_g is not None and result_frame <= last_g:
            result = int(last_result["result"])
    return {
        "hits": hits,
        "max_idx": max_idx,
        "score": score,
        "last_flow": last_flow,
        "result": result,
    }


def run_reader(fixture_dir: Path, extra_args: list[str]):
    out = subprocess.run(
        [
            str(READER),
            "--song", str(SONG),
            "--fixture", str(fixture_dir / "frames.csv"),
            "--fixture-inputs", str(fixture_dir / "inputs.csv"),
            *extra_args,
        ],
        capture_output=True,
        timeout=120,
    )
    text = out.stdout.decode("utf-8", "replace")
    if out.returncode != 0:
        raise RuntimeError(
            f"srreader failed ({out.returncode}): "
            f"{out.stderr.decode('utf-8', 'replace')[-2000:]}"
        )
    rows = []
    hits = []
    final = None
    summary = None
    for line in text.splitlines():
        parts = line.split(",")
        if len(parts) == 9 and parts[0].isdigit():
            rows.append({
                "index": int(parts[0]),
                "phase": parts[1],
                "overlay": int(parts[2]),
                "result": int(parts[3]),
                "gauge": int(parts[4]),
                "score": int(parts[5]),
                "now": int(parts[6]),
                "delta": int(parts[7]),
                "skip": int(parts[8]),
            })
        elif len(parts) == 5 and parts[0] == "hit":
            hits.append((
                int(parts[1]),
                int(parts[2]),
                int(parts[3]),
                {"Perfect": 3, "Great": 2, "Good": 1, "Miss": 0}.get(parts[4], -1),
            ))
        elif parts and parts[0] == "final":
            final = {
                "phase": parts[1],
                "overlay": int(parts[2]),
                "result": int(parts[3]),
                "gauge": int(parts[4]),
                "score": int(parts[5]),
                "skip": int(parts[6]),
            }
        elif parts and parts[0] == "summary":
            summary = line
    return rows, hits, final, summary


def compare_case(name: str, fixture_dir: Path, log_path: Path,
                 extra_args: list[str]) -> tuple[bool, str]:
    orig = parse_original(log_path)
    rows, hits, final, summary = run_reader(fixture_dir, extra_args)
    max_idx = orig["max_idx"]
    orig_hits = [h for h in orig["hits"] if h[0] <= max_idx]
    clone_hits = [h for h in hits if h[0] <= max_idx]
    mismatch = sum(1 for a, b in zip(orig_hits, clone_hits) if a != b)
    mismatch += abs(len(orig_hits) - len(clone_hits))
    row_at = next((r for r in reversed(rows) if r["index"] <= max_idx), None)

    problems = []
    if mismatch:
        problems.append(f"hits mismatch={mismatch}")

    reader_score = row_at["score"] if row_at is not None else -1
    if reader_score != orig["score"]:
        problems.append(f"score orig={orig['score']} reader={reader_score}")

    expected_phase = None
    expected_skip = None
    if orig["last_flow"] is not None:
        lf = orig["last_flow"]
        expected_phase = STATE_PHASE.get(int(lf.get("state", 0)), "?")
        expected_skip = int(lf.get("skip", 0))
    reader_phase = row_at["phase"] if row_at is not None else "?"
    reader_skip = row_at["skip"] if row_at is not None else -1
    if expected_phase is not None and reader_phase != expected_phase:
        problems.append(f"phase orig={expected_phase} reader={reader_phase}")
    if expected_skip is not None and reader_skip != expected_skip:
        problems.append(f"skip orig={expected_skip} reader={reader_skip}")

    if orig["result"] is not None:
        if final is None:
            problems.append("reader has no final row")
        elif final["result"] != orig["result"]:
            problems.append(
                f"result orig={orig['result']} reader={final['result']}"
            )

    ok = not problems
    detail = (
        f"orig_hits={len(orig_hits)} reader_hits={len(clone_hits)} "
        f"score={reader_score} phase={reader_phase}"
        + (f" result={final['result']}" if final is not None else "")
    )
    if problems:
        detail += "  PROBLEMS: " + "; ".join(problems)
    return ok, detail


def main() -> int:
    selected = set(sys.argv[1:])
    cases = []
    for name, fixture_name, log_name, args in BASE_CASES:
        if selected and name not in selected:
            continue
        cases.append((
            name,
            ROOT / "out" / fixture_name,
            ROOT / "out" / "game-run" / log_name,
            args,
        ))
    jitter_root = ROOT / "out" / "fixture_jitter"
    if jitter_root.exists():
        for fixture_dir in sorted(jitter_root.glob("a*ms_i*f")):
            name = fixture_dir.name
            if selected and name not in selected:
                continue
            cases.append((
                name,
                fixture_dir,
                ROOT / "out" / "game-run" / f"fixture_jitter_{name}.log",
                [],
            ))

    if not cases:
        print("no matching fixture cases")
        return 2

    failures = 0
    for name, fixture_dir, log_path, args in cases:
        if not (fixture_dir / "frames.csv").exists() or not log_path.exists():
            print(f"=== {name}: missing fixture or log")
            failures += 1
            continue
        ok, detail = compare_case(name, fixture_dir, log_path, args)
        print(f"=== {name}: {'OK' if ok else 'FAIL'}  {detail}")
        if not ok:
            failures += 1
    print(f"cases={len(cases)} failures={failures}")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
