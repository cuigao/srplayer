"""Exercise headless srplayer on FAIL/CLEAR/RETRY/ABORT fixture variants.

Jitter variants are generated with `make_fixture.py` from the recorded flow
logs; rate variants resample the whole flow segment (states 3/4/6/5) at
30/60/144 Hz. Every variant runs both `srplayer --fixture` and
`srreplay --frames` and compares per-frame flow, hit and final lines.

Usage:
  python tools/analysis/fixture_path_matrix.py [--path fail|clear|retry|abort]
      [--skip-rate] [--original]

`--original` also runs the retail game for each selected variant (using
`original_fixture_run.py`) and compares original hits/result/gauge/score/skip.
The ABORT path fixtures are short (approx 2 s), so its full variant matrix is
practical to run against the original.
"""

from __future__ import annotations

import argparse
import bisect
import json
import subprocess
import sys
from pathlib import Path

from out_paths import out_path, set_archive_root

ROOT = Path(__file__).resolve().parents[2]
PY = sys.executable
READER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
REPLAY = ROOT / "build-cmake" / "Release" / "srreplay.exe"
SONG = ROOT / "data" / "songs" / "SR01"
OUT = ROOT / "out" / "fixture_path_matrix"

PATHS = {
    "fail": {
        "source": "flow_retry2.log",
        "extra": [],
        "expect": {"phase": "Done", "result": 1, "skip": 0},
    },
    "clear": {
        "source": "flow_clear1.log",
        "extra": ["--auto-free", "1"],
        "expect": {"phase": "Done", "result": 0, "gauge": 59, "score": 0, "skip": 0},
    },
    "retry": {
        "source": "flow_retry4.log",
        "extra": [],
        "expect": {"phase": "Play", "gauge": 20, "score": 0},
    },
    "abort": {
        "source": "flow_abort5.log",
        "extra": [],
        "expect": {"phase": "Done", "result": 2, "gauge": 20, "score": 0, "skip": 1},
    },
}


def generate_jitter_fixture(source_log: Path, out_dir: Path, audio_shift: int,
                            retry_offset: int, abort_offset: int,
                            play_tail_frames: int = 0) -> None:
    subprocess.run(
        [PY, str(ROOT / "tools" / "analysis" / "make_fixture.py"),
         str(source_log), str(out_dir), str(audio_shift), "0",
         str(retry_offset), str(abort_offset), "8", str(play_tail_frames)],
        check=True, capture_output=True, text=True)


def generate_rate_fixture(source_log: Path, out_dir: Path, fps: int,
                          path: str) -> None:
    traces = []
    with source_log.open("r", encoding="utf-8", errors="replace") as handle:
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
    if not segment:
        raise RuntimeError(f"no flow segment in {source_log}")

    def tms_of(t):
        if "tms" in t:
            return float(t["tms"])
        return float(t.get("t", 0.0)) * 1000.0

    start_ms = tms_of(segment[0])
    end_ms = tms_of(segment[-1])
    times = [tms_of(t) for t in segment]
    frames = []
    prev_tick = 0
    count = max(1, int(round((end_ms - start_ms) * fps / 1000.0)) + 1)
    for i in range(count):
        t_ms = start_ms + i * 1000.0 / fps
        src_idx = bisect.bisect_right(times, t_ms) - 1
        src_idx = max(0, min(len(segment) - 1, src_idx))
        trace = segment[src_idx]
        state = int(trace.get("state", 3))
        audio = int(trace.get("now", 0)) if state == 3 else int(trace.get("audio", 0))
        if state == 3 and trace.get("now") is None and "t" in trace:
            audio = int(round((float(trace["t"]) - float(segment[0]["t"])) * 88200.0))
        tick = int((t_ms - start_ms) * 30.0 / 1000.0)
        delta = max(0, tick - prev_tick)
        prev_tick = tick
        frames.append([i, max(0, audio), delta, state])

    # Deterministic Fade tail so the result transition is inside the window.
    if frames and frames[-1][3] == 5:
        tail = 4 if path == "abort" else 12
        last_audio = frames[-1][1]
        start = len(frames)
        for k in range(tail):
            frames.append([start + k, last_audio, 1, 5])

    rows = []
    if path == "retry":
        state6 = next((i for i, f in enumerate(frames) if f[3] == 6), None)
        if state6 is not None:
            offset = int(round(10 * fps / 60.0))
            hold = max(1, int(round(3 * fps / 60.0)))
            rows.append((state6 + offset, 0x1C, 0x80))
            rows.append((state6 + offset + hold, 0x1C, 0x00))
    elif path == "abort":
        offset = 0
        hold = max(1, int(round(70 * fps / 60.0)))
        rows.append((offset, 0x01, 0x80))
        rows.append((offset + hold, 0x01, 0x00))
    rows.sort()

    out_dir.mkdir(parents=True, exist_ok=True)
    with (out_dir / "frames.csv").open("w", encoding="utf-8") as out:
        out.write("index,audio,delta,state\n")
        for i, audio, delta, state in frames:
            out.write(f"{i},{audio},{delta},{state}\n")
    with (out_dir / "inputs.csv").open("w", encoding="utf-8") as out:
        out.write("index,dik,value\n")
        for idx, dik, value in rows:
            out.write(f"{idx},{dik},{value}\n")


def fixture_lines(exe: Path, fixture: Path, extra: list[str], reader: bool):
    if reader:
        cmd = [str(exe), "--song", str(SONG),
               "--fixture", str(fixture / "frames.csv"),
               "--fixture-inputs", str(fixture / "inputs.csv"),
               "--difficulty", "hard", "--input-offset-ms", "0", *extra]
    else:
        cmd = [str(exe), "--song", str(SONG),
               "--frames", str(fixture / "frames.csv"),
               "--fixture-inputs", str(fixture / "inputs.csv"),
               "--difficulty", "hard", *extra]
    result = subprocess.run(cmd, capture_output=True, timeout=120)
    if result.returncode != 0:
        raise RuntimeError(
            f"{exe.name} failed: {result.stderr.decode('utf-8', 'replace')[-1000:]}")
    lines = []
    for line in result.stdout.decode("utf-8", "replace").splitlines():
        parts = line.split(",")
        if parts and parts[0] in ("hit", "final"):
            lines.append(line)
        elif len(parts) == 9 and parts[0].isdigit():
            lines.append(line)
    return lines


STATE_PHASE = {
    0: "Done", 1: "Intro", 2: "Track1", 3: "Play", 4: "Track3",
    5: "Fade", 6: "RetryWait", 7: "Done", -1: "Idle",
}


def parse_original_log(log: Path):
    frames = {}
    hits = []
    results = []
    flows = []
    phases = {}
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
                hits.append((frames.get(int(item["frame"])), int(item["lane"]),
                             int(item["noteTime"]), int(item["grade"])))
            elif op == "flow.trace":
                flows.append(item)
                frame = int(item.get("frame", -1))
                if frame in frames and "state" in item:
                    phases[frames[frame]] = STATE_PHASE.get(int(item["state"]), "?")
            elif op == "flow.result":
                results.append(item)
    max_idx = max(frames.values()) if frames else 0
    orig_hits = [h for h in hits if h[0] is not None and h[0] <= max_idx]
    last_flow = None
    last_frame = max(frames) if frames else None
    for item in flows:
        if last_frame is not None and int(item.get("frame", -1)) <= last_frame:
            last_flow = item
    result = int(results[-1]["result"]) if results else None
    return orig_hits, result, last_flow, max_idx, phases


def run_original(path: str, fixture: Path, log: Path) -> bool:
    cmd = [
        PY, str(ROOT / "tools" / "analysis" / "original_fixture_run.py"),
        str(fixture), str(log),
        "--auto-free", "1" if path == "clear" else "0",
        "--settle", "1",
    ]
    last = 0
    with (fixture / "frames.csv").open(encoding="utf-8") as handle:
        for line in handle:
            if line and line[0].isdigit():
                last = int(line.split(",", 1)[0])
    if path == "clear":
        # result 0 is the initial value and emits no flow.result; the retail
        # fixture frames stop at the last recorded state-5 row (8 appended
        # tail frames are not consumed by the original).
        cmd += ["--wait-index", str(max(0, last - 8))]
    elif path in ("fail", "abort"):
        cmd.append("--wait-result")
    else:
        cmd += ["--wait-index", str(last)]
    result = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
    if result.returncode != 0:
        print("  original run failed:", result.stdout.strip(),
              result.stderr.strip()[-300:])
        return False
    return True


def parse_final(lines):
    final = next((line for line in reversed(lines) if line.startswith("final,")), "")
    parts = final.split(",")
    if len(parts) != 7:
        return {}
    return {
        "phase": parts[1],
        "overlay": int(parts[2]),
        "result": int(parts[3]),
        "gauge": int(parts[4]),
        "score": int(parts[5]),
        "skip": int(parts[6]),
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--path", choices=sorted(PATHS), action="append")
    parser.add_argument("--skip-rate", action="store_true")
    parser.add_argument("--original", action="store_true")
    parser.add_argument("--short-play", type=int, default=0)
    parser.add_argument("--variant")
    parser.add_argument("--archive", default="",
                        help="fallback snapshot root (default archive/out-archive, "
                             "or SR_OUT_ARCHIVE)")
    args = parser.parse_args()
    if args.archive:
        set_archive_root(args.archive)
    selected = args.path or sorted(PATHS)
    OUT.mkdir(parents=True, exist_ok=True)
    results = []
    failures = 0
    for path in selected:
        cfg = PATHS[path]
        source = out_path(Path("game-run") / cfg["source"])
        variants = []
        default_retry = 10 if path == "retry" else -1
        default_abort = 0 if path == "abort" else -1
        for audio_ms in (-40, -20, 0, 20, 40):
            variants.append((f"a{audio_ms:+d}ms", int(round(audio_ms * 88.2)),
                             default_retry, default_abort))
        if path == "retry":
            for retry_offset in (2, 4, 10, 16):
                variants.append((f"retry{retry_offset}", 0, retry_offset, -1))
            variants.append(("combo_a+20ms_r4", int(round(20 * 88.2)), 4, -1))
        if path == "abort":
            for abort_offset in (4, 8):
                variants.append((f"abort{abort_offset}", 0, -1, abort_offset))
            variants.append(("combo_a+20ms_o4", int(round(20 * 88.2)), -1, 4))
        if not args.skip_rate:
            for fps in (30, 60, 144):
                variants.append((f"fps{fps}", None, None, None))

        for name, audio_shift, retry_offset, abort_offset in variants:
            if args.variant and args.variant != name:
                continue
            suffix = f"_short{args.short_play}" if args.short_play else ""
            fixture = OUT / f"{path}_{name}{suffix}"
            if audio_shift is None:
                generate_rate_fixture(source, fixture, int(name[3:]), path)
            else:
                generate_jitter_fixture(source, fixture, audio_shift,
                                        retry_offset, abort_offset,
                                        args.short_play)
            reader_lines = fixture_lines(READER, fixture, cfg["extra"], True)
            replay_lines = fixture_lines(REPLAY, fixture, cfg["extra"], False)
            same = reader_lines == replay_lines
            final = parse_final(reader_lines)
            mismatch_fields = [
                key for key, want in cfg["expect"].items()
                if final.get(key) != want
            ]
            original_note = ""
            original_ok = True
            if args.original:
                log = ROOT / "out" / "game-run" / f"path_matrix_{path}_{name}{suffix}.log"
                if run_original(path, fixture, log):
                    (orig_hits, orig_result, last_flow, max_idx,
                     orig_phases) = parse_original_log(log)
                    reader_hits = []
                    reader_rows = {}
                    reader_phases = {}
                    for line in reader_lines:
                        parts = line.split(",")
                        if len(parts) == 5 and parts[0] == "hit":
                            grade = {"Perfect": 3, "Great": 2, "Good": 1, "Miss": 0}.get(parts[4], -1)
                            reader_hits.append((int(parts[1]), int(parts[2]),
                                                int(parts[3]), grade))
                        elif len(parts) == 9 and parts[0].isdigit():
                            reader_rows[int(parts[0])] = parts[1]
                    reader_window = [h for h in reader_hits if h[0] <= max_idx]
                    if orig_hits != reader_window:
                        original_ok = False
                    phase_mismatch = 0
                    phase_total = 0
                    for idx, want in orig_phases.items():
                        if idx in reader_rows:
                            phase_total += 1
                            if reader_rows[idx] != want:
                                phase_mismatch += 1
                    if phase_mismatch:
                        original_ok = False
                    if orig_result is not None and orig_result != final.get("result"):
                        original_ok = False
                    if last_flow is not None:
                        if int(last_flow.get("skip", 0)) != final.get("skip"):
                            original_ok = False
                        if int(last_flow.get("gauge", 0)) != final.get("gauge"):
                            original_ok = False
                        if int(last_flow.get("score", 0)) != final.get("score"):
                            original_ok = False
                    original_note = (
                        f" orig_hits={len(orig_hits)} orig_result={orig_result} "
                        f"orig_phases={phase_total-phase_mismatch}/{phase_total}")
                else:
                    original_ok = False
                    original_note = " orig_run_failed"
            ok = same and not mismatch_fields and original_ok
            if not ok:
                failures += 1
            status = "ok" if ok else "FAIL"
            detail = (
                f"lines={len(reader_lines)} "
                f"final={final.get('phase')}/{final.get('result')}/"
                f"skip={final.get('skip')}/g={final.get('gauge')}/s={final.get('score')}"
            )
            if not same:
                detail += f" reader-replay-diff"
            if mismatch_fields:
                detail += f" bad_fields={mismatch_fields}"
            detail += original_note
            print(f"=== {path}/{name}: {status} {detail}")
            results.append((path, name, len(reader_lines), final.get("phase", ""),
                            final.get("result", -1), final.get("gauge", -1),
                            final.get("score", -1), final.get("skip", -1),
                            int(same), int(original_ok), status))

    with (OUT / "results.csv").open("w", encoding="utf-8") as out:
        out.write("path,variant,reader_lines,final_phase,result,gauge,score,skip,"
                  "reader_replay_same,original_same,status\n")
        for row in results:
            out.write(",".join(str(v) for v in row) + "\n")
    print(f"wrote {OUT / 'results.csv'} cases={len(results)} failures={failures}")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
