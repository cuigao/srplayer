"""Validate the headless `srplayer --fixture` loop against recorded original logs.

The reader runs the genuine main loop (flow, judge, pending lanes, retry/abort
handling, render-state capture) but takes audio position, logic delta and DInput
events from a fixture instead of SDL/miniaudio. This script runs the reader on
the base/FAIL/CLEAR/RETRY/ABORT fixtures (including the appended Fade tail) and
the jitter-matrix variants and compares per-hit `index/lane/noteTime/grade`,
score, end state and result with the saved original hook logs.

Usage:
  python tools/analysis/fixture_reader_compare.py [case-or-variant ...]
"""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

from out_paths import out_path, set_archive_root

ROOT = Path(__file__).resolve().parents[2]
READER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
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
    ("base", "fixture_trace2", "flow_fixture2.log", [],
     {"phase": "Play"}),
    ("fps30", "fixture_fps30", "flow_fixture_fps30_present.log", [],
     {"phase": "Play", "score": 5022}),
    ("fps60", "fixture_fps60", "flow_fixture_fps60_present2.log", [],
     {"phase": "Play", "score": 3609}),
    ("fail", "fixture_fail", "flow_fixture_fail_stream.log", [],
     {"phase": "Done", "result": 1, "gauge": 0, "score": 0, "skip": 0}),
    ("clear", "fixture_clear", "flow_fixture_clear.log", ["--auto-free", "1"],
     {"phase": "Done", "result": 0, "gauge": 59, "score": 0, "skip": 0,
      "phase_source": "flow_clear1.log"}),
    ("retry", "fixture_retry4_enter", "flow_fixture_retry.log", [],
     {"phase": "Play", "gauge": 20, "score": 0, "skip": 0,
      "phase_source": "flow_retry4.log", "phase_limit": 11991 + 9}),
    ("abort", "fixture_abort", "flow_fixture_abort.log", [],
     {"phase": "Done", "result": 2, "gauge": 20, "score": 0, "skip": 1}),
]


def load_source_states(log_path: Path) -> dict[int, int]:
    traces = []
    with log_path.open("r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if not line.startswith("{"):
                continue
            try:
                item = json.loads(line)
            except json.JSONDecodeError:
                continue
            if item.get("op") == "flow.trace":
                traces.append(item)
    traces.sort(key=lambda o: o["frame"])
    segment = []
    started = False
    in_play = True
    for t in traces:
        state = t.get("state")
        if not started:
            if state == 3:
                started = True
                segment.append(t)
            continue
        if state == 3:
            if in_play:
                segment.append(t)
                continue
            break
        if state in (4, 6, 5):
            in_play = False
            segment.append(t)
            continue
        break
    return {i: int(t.get("state", 3)) for i, t in enumerate(segment)}


def parse_original(log_path: Path):
    frames_by_frame: dict[int, int] = {}
    hits_raw: list[tuple[int, int, int, int]] = []
    flow: list[dict] = []
    results: list[dict] = []
    states_by_index: dict[int, int] = {}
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
                frame = int(item.get("frame", -1))
                if frame in frames_by_frame and "state" in item:
                    states_by_index[frames_by_frame[frame]] = int(item["state"])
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
    result = int(results[-1]["result"]) if results else None
    return {
        "hits": hits,
        "max_idx": max_idx,
        "score": score,
        "last_flow": last_flow,
        "result": result,
        "states": states_by_index,
    }


def run_reader(fixture_dir: Path, extra_args: list[str]):
    out = subprocess.run(
        [
            str(READER),
            "--song", str(SONG),
            "--fixture", str(fixture_dir / "frames.csv"),
            "--fixture-inputs", str(fixture_dir / "inputs.csv"),
            # Captured retail traces were recorded with the saved Hard rank;
            # factory Normal now correctly derives Normal folding from hard.
            "--difficulty", "hard",
            *extra_args,
        ],
        capture_output=True,
        timeout=120,
    )
    text = out.stdout.decode("utf-8", "replace")
    if out.returncode != 0:
        raise RuntimeError(
            f"srplayer failed ({out.returncode}): "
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
                 extra_args: list[str], expected: dict) -> tuple[bool, str]:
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

    rows_by_index = {row["index"]: row for row in rows}
    state_total = 0
    state_mismatch = 0
    first_state_mismatch = None
    states = orig["states"]
    if "phase_source" in expected:
        state_path = out_path(Path("game-run") / expected["phase_source"])
        if state_path.exists():
            states = load_source_states(state_path)
    phase_limit = expected.get("phase_limit", 10**12)
    for idx, state in sorted(states.items()):
        if idx > max_idx or idx > phase_limit or idx not in rows_by_index:
            continue
        state_total += 1
        want = STATE_PHASE.get(state, "?")
        got = rows_by_index[idx]["phase"]
        if want != got:
            state_mismatch += 1
            if first_state_mismatch is None:
                first_state_mismatch = (idx, want, got)
    if state_mismatch:
        problems.append(
            f"phase frames mismatch={state_mismatch}/{state_total} "
            f"first={first_state_mismatch}")

    if final is None:
        problems.append("reader has no final row")
    for key, want in expected.items():
        if key in ("phase_source", "phase_limit"):
            continue
        if final is None or final.get(key) != want:
            problems.append(
                f"final.{key} want={want} got={None if final is None else final.get(key)}"
            )
    if "result" in expected and orig["result"] is not None and expected.get("result") != orig["result"]:
        problems.append(
            f"expected result={expected.get('result')} orig={orig['result']}"
        )

    ok = not problems
    detail = (
        f"orig_hits={len(orig_hits)} reader_hits={len(clone_hits)} "
        f"score={reader_score} phases={state_total-state_mismatch}/{state_total}"
        + (f" final={final['phase']}/{final['result']}/skip={final['skip']}"
           if final is not None else "")
    )
    if problems:
        detail += "  PROBLEMS: " + "; ".join(problems)
    return ok, detail


def main() -> int:
    raw_args = list(sys.argv[1:])
    if "--archive" in raw_args:
        idx = raw_args.index("--archive")
        if idx + 1 >= len(raw_args):
            raise SystemExit("--archive requires a directory")
        set_archive_root(raw_args[idx + 1])
        del raw_args[idx:idx + 2]
    selected = set(raw_args)
    cases = []
    for name, fixture_name, log_name, args, expected in BASE_CASES:
        if selected and name not in selected:
            continue
        cases.append((
            name,
            out_path(fixture_name),
            out_path(Path("game-run") / log_name),
            args,
            expected,
        ))
    jitter_root = out_path("fixture_jitter")
    if jitter_root.exists():
        for fixture_dir in sorted(jitter_root.glob("a*ms_i*f")):
            name = fixture_dir.name
            if selected and name not in selected:
                continue
            cases.append((
                name,
                fixture_dir,
                out_path(Path("game-run") / f"fixture_jitter_{name}.log"),
                [],
                {"phase": "Play"},
            ))

    if not cases:
        print("no matching fixture cases")
        return 2

    failures = 0
    for name, fixture_dir, log_path, args, expected in cases:
        if not (fixture_dir / "frames.csv").exists() or not log_path.exists():
            print(f"=== {name}: missing fixture or log")
            failures += 1
            continue
        ok, detail = compare_case(name, fixture_dir, log_path, args, expected)
        print(f"=== {name}: {'OK' if ok else 'FAIL'}  {detail}")
        if not ok:
            failures += 1
    print(f"cases={len(cases)} failures={failures}")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
