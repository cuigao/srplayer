"""Exercise headless srreader on FAIL/CLEAR/RETRY/ABORT fixture variants.

Jitter variants are generated with `make_fixture.py` from the recorded flow
logs; rate variants resample the whole flow segment (states 3/4/6/5) at
30/60/144 Hz. Every variant runs both `srreader --fixture` and
`srreplay --frames` and compares per-frame flow, hit and final lines.
"""

from __future__ import annotations

import argparse
import bisect
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PY = sys.executable
READER = ROOT / "build-cmake" / "Release" / "srreader.exe"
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
                            retry_offset: int, abort_offset: int) -> None:
    subprocess.run(
        [PY, str(ROOT / "tools" / "analysis" / "make_fixture.py"),
         str(source_log), str(out_dir), str(audio_shift), "0",
         str(retry_offset), str(abort_offset)],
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
    args = parser.parse_args()
    selected = args.path or sorted(PATHS)
    OUT.mkdir(parents=True, exist_ok=True)
    results = []
    failures = 0
    for path in selected:
        cfg = PATHS[path]
        source = ROOT / "out" / "game-run" / cfg["source"]
        variants = []
        default_retry = 10 if path == "retry" else -1
        default_abort = 0 if path == "abort" else -1
        for audio_shift in (-40, -20, 0, 20, 40):
            variants.append((f"a{audio_shift:+d}", audio_shift,
                             default_retry, default_abort))
        if path == "retry":
            for retry_offset in (2, 4, 10, 16):
                variants.append((f"retry{retry_offset}", 0, retry_offset, -1))
        if path == "abort":
            for abort_offset in (4, 8):
                variants.append((f"abort{abort_offset}", 0, -1, abort_offset))
        if not args.skip_rate:
            for fps in (30, 60, 144):
                variants.append((f"fps{fps}", None, None, None))

        for name, audio_shift, retry_offset, abort_offset in variants:
            fixture = OUT / f"{path}_{name}"
            if audio_shift is None:
                generate_rate_fixture(source, fixture, int(name[3:]), path)
            else:
                generate_jitter_fixture(source, fixture, audio_shift,
                                        retry_offset, abort_offset)
            reader_lines = fixture_lines(READER, fixture, cfg["extra"], True)
            replay_lines = fixture_lines(REPLAY, fixture, cfg["extra"], False)
            same = reader_lines == replay_lines
            final = parse_final(reader_lines)
            mismatch_fields = [
                key for key, want in cfg["expect"].items()
                if final.get(key) != want
            ]
            ok = same and not mismatch_fields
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
            print(f"=== {path}/{name}: {status} {detail}")
            results.append((path, name, len(reader_lines), final.get("phase", ""),
                            final.get("result", -1), final.get("gauge", -1),
                            final.get("score", -1), final.get("skip", -1),
                            int(same), status))

    with (OUT / "results.csv").open("w", encoding="utf-8") as out:
        out.write("path,variant,reader_lines,final_phase,result,gauge,score,skip,"
                  "reader_replay_same,status\n")
        for row in results:
            out.write(",".join(str(v) for v in row) + "\n")
    print(f"wrote {OUT / 'results.csv'} cases={len(results)} failures={failures}")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
