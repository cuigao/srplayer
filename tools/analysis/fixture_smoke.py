"""Dependency-free headless fixture smoke test.

Builds short deterministic fixtures from the bundled `data/songs/demo` chart
(no original hook logs required), runs `srplayer --fixture` and
`srreplay --frames`, and compares per-frame flow, judge.hit and final lines.
Covers Play with lane hits, FAIL/RetryWait/Fade, RETRY input and ABORT.
"""

from __future__ import annotations

import csv
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
READER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
REPLAY = ROOT / "build-cmake" / "Release" / "srreplay.exe"
SONG = ROOT / "data" / "songs" / "demo"
OUT = ROOT / "out" / "fixture_smoke"

KEY_TO_DIK = {
    "a": 0x1E, "s": 0x1F, "d": 0x20, "f": 0x21, "g": 0x22, "h": 0x23,
    "j": 0x24, "k": 0x25, "l": 0x26, ";": 0x27,
    "q": 0x10, "w": 0x11, "e": 0x12, "r": 0x13, "t": 0x14, "y": 0x15,
    "u": 0x16, "i": 0x17, "o": 0x18, "p": 0x19,
    "z": 0x2C, "x": 0x2D, "c": 0x2E, "v": 0x2F, "b": 0x30, "n": 0x31,
    "m": 0x32,
}


def write_fixture(name: str, frames, inputs):
    directory = OUT / name
    directory.mkdir(parents=True, exist_ok=True)
    with (directory / "frames.csv").open("w", encoding="utf-8") as out:
        out.write("index,audio,delta,state\n")
        for i, audio, delta, state in frames:
            out.write(f"{i},{audio},{delta},{state}\n")
    with (directory / "inputs.csv").open("w", encoding="utf-8") as out:
        out.write("index,dik,value\n")
        for i, dik, value in sorted(inputs):
            out.write(f"{i},{dik},{value}\n")
    return directory


def demo_notes(limit: int = 4):
    notes = []
    with (ROOT / "data" / "songs" / "demo" / "chart" / "hard.csv").open(
            newline="", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            key = (row.get("key") or "").strip().lower()
            if key in KEY_TO_DIK:
                notes.append((int(row["tick"]), KEY_TO_DIK[key]))
            if len(notes) >= limit:
                break
    return notes


def make_play_fail():
    notes = demo_notes(4)
    frames = []
    inputs = []
    ticks_per_frame = 88200 // 60
    for i in range(360):
        frames.append((i, i * ticks_per_frame, 1 if i % 2 == 0 else 0, 3))
    for tick, dik in notes:
        frame = tick // ticks_per_frame
        inputs.append((frame, dik, 0x80))
        inputs.append((frame + 1, dik, 0))
    index = len(frames)
    frames.append((index, 360 * ticks_per_frame, 1, 4))
    index += 1
    for _ in range(425):
        frames.append((index, 360 * ticks_per_frame, 1, 6))
        index += 1
    for _ in range(30):
        frames.append((index, 360 * ticks_per_frame, 1, 5))
        index += 1
    return write_fixture("play_fail", frames, inputs)


def make_retry():
    frames = []
    ticks_per_frame = 88200 // 60
    for i in range(60):
        frames.append((i, i * ticks_per_frame, 1, 3))
    index = len(frames)
    frames.append((index, 60 * ticks_per_frame, 1, 4))
    index += 1
    state6_start = index
    for _ in range(30):
        frames.append((index, 60 * ticks_per_frame, 1, 6))
        index += 1
    inputs = [
        (state6_start + 2, 0x1C, 0x80),
        (state6_start + 5, 0x1C, 0),
    ]
    return write_fixture("retry", frames, inputs)


def make_abort():
    frames = []
    for i in range(100):
        frames.append((i, i * 1470, 1, 3))
    for i in range(100, 130):
        frames.append((i, 100 * 1470, 1, 5))
    inputs = [(0, 0x01, 0x80), (70, 0x01, 0)]
    return write_fixture("abort", frames, inputs)


def load_draw_categories(path: Path):
    categories: dict[int, set[str]] = {}
    if not path.exists():
        return categories
    with path.open(newline="", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            frame = int(row["frame"])
            texture = row["texture"].replace("\\", "/").lower()
            name = texture.rsplit("/", 1)[-1]
            if row["op"] == "fill":
                cat = "fill"
            elif "curtain" in name:
                cat = "curtain"
            elif "/bg/" in texture:
                cat = "background"
            elif name == "sheet.png":
                cat = "sheet"
            elif name == "score_frame.png":
                cat = "score_frame"
            elif name == "score_digits.png":
                cat = "score_digits"
            elif name == "gauge_big.png":
                cat = "gauge_big"
            elif name == "gauge_small.png":
                cat = "gauge_small"
            elif name == "note.png":
                cat = "note"
            elif name == "alphabet.png":
                cat = "alphabet"
            elif name == "clef.png":
                cat = "clef"
            elif name == "hit_lamp.png":
                cat = "hit_lamp"
            elif name.startswith("frame_"):
                cat = "frame"
            elif name.startswith("caption_"):
                cat = "caption"
            elif name.startswith("continue_"):
                cat = "overlay"
            else:
                cat = "other"
            categories.setdefault(frame, set()).add(cat)
    return categories


def copy_with_extra_inputs(source: Path, name: str, extra_rows):
    target = OUT / name
    target.mkdir(parents=True, exist_ok=True)
    (target / "frames.csv").write_bytes((source / "frames.csv").read_bytes())
    rows = []
    with (source / "inputs.csv").open(newline="", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            rows.append((int(row["index"]), int(row["dik"]), int(row["value"])))
    rows.extend(extra_rows)
    rows.sort()
    with (target / "inputs.csv").open("w", encoding="utf-8") as out:
        out.write("index,dik,value\n")
        for idx, dik, value in rows:
            out.write(f"{idx},{dik},{value}\n")
    return target


def make_multi_input():
    source = make_play_fail()
    # Add a second simultaneous key-down at the same fixture index (S=0x1F).
    return copy_with_extra_inputs(
        source, "multi_input", [(60, 0x1F, 0x80), (61, 0x1F, 0)])


def make_same_lane_dup_input():
    source = make_play_fail()
    # Same physical lane key-down twice in the same input scan as the first
    # note (A=0x1E at frame 60): the scan must consume the lane only once, so
    # the copy stays identical to the base play_fail result.
    return copy_with_extra_inputs(
        source, "same_lane_dup", [(60, 0x1E, 0x80), (60, 0x1E, 0x80)])


def make_multi_lane_dup_input():
    source = make_play_fail()
    # Two empty key-downs on the same lane (S=0x1F) at frame 60 alongside the
    # A hit: only the first S is an empty-key Miss (other lane), the second S
    # is ignored in the same scan; result matches the single-S multi case.
    return copy_with_extra_inputs(
        source, "multi_lane_dup",
        [(60, 0x1F, 0x80), (60, 0x1F, 0x80), (61, 0x1F, 0)])


def run_fixture(exe: Path, directory: Path, reader: bool, tag: str,
                extra: list[str]):
    draw_path = directory / f"draw_{tag}.csv"
    if reader:
        cmd = [
            str(exe), "--song", str(SONG),
            "--fixture", str(directory / "frames.csv"),
            "--fixture-inputs", str(directory / "inputs.csv"),
            "--difficulty", "hard", "--input-offset-ms", "0",
            "--draw-trace", str(draw_path),
            *extra,
        ]
    else:
        cmd = [
            str(exe), "--song", str(SONG),
            "--frames", str(directory / "frames.csv"),
            "--fixture-inputs", str(directory / "inputs.csv"),
            "--difficulty", "hard",
            *extra,
        ]
    result = subprocess.run(cmd, capture_output=True, timeout=60)
    if result.returncode != 0:
        raise RuntimeError(
            f"{exe.name} failed: {result.stderr.decode('utf-8', 'replace')[-1000:]}")
    lines = []
    hits = 0
    final = {}
    for line in result.stdout.decode("utf-8", "replace").splitlines():
        parts = line.split(",")
        if len(parts) == 5 and parts[0] == "hit":
            lines.append(line)
            hits += 1
        elif len(parts) == 9 and parts[0].isdigit():
            lines.append(line)
        elif parts and parts[0] == "final":
            lines.append(line)
            if len(parts) == 7:
                final = {
                    "phase": parts[1],
                    "result": int(parts[3]),
                    "gauge": int(parts[4]),
                    "score": int(parts[5]),
                    "skip": int(parts[6]),
                }
    draws = load_draw_categories(draw_path) if reader else {}
    return lines, hits, final, draws


def main() -> int:
    play_fail = make_play_fail()
    base_draws = {"note", "sheet", "score_frame", "score_digits", "clef", "frame"}
    cases = [
        ("play_fail", play_fail,
         {"phase": "Done", "result": 1, "gauge": 23, "score": 260, "skip": 0}, 4,
         base_draws | {"overlay"}, [], False),
        ("play_fail_normal", play_fail,
         {"phase": "Done", "result": 1, "gauge": 23, "score": 260, "skip": 0}, 4,
         base_draws, ["--difficulty", "normal"], False),
        ("play_fail_easy", play_fail,
         {"phase": "Done", "result": 1, "gauge": 23, "score": 90, "skip": 0}, 2,
         base_draws, ["--difficulty", "easy"], False),
        ("play_fail_auto1", play_fail,
         {"phase": "Done", "result": 1, "gauge": 25, "score": 0, "skip": 0}, 0,
         base_draws | {"caption", "overlay"}, ["--auto-free", "1"], False),
        ("play_fail_auto2", play_fail,
         {"phase": "Done", "result": 2, "gauge": 20, "score": 0, "skip": 1}, 0,
         base_draws, ["--auto-free", "2"], False),
        ("play_fail_multi", make_multi_input(),
         {"phase": "Done", "result": 1, "gauge": 22, "score": 200, "skip": 0}, 5,
         base_draws | {"overlay"}, [], False),
        ("play_fail_same_lane_dup", make_same_lane_dup_input(),
         {"phase": "Done", "result": 1, "gauge": 23, "score": 260, "skip": 0}, 4,
         base_draws | {"overlay"}, [], False),
        ("play_fail_multi_lane_dup", make_multi_lane_dup_input(),
         {"phase": "Done", "result": 1, "gauge": 22, "score": 200, "skip": 0}, 5,
         base_draws | {"overlay"}, [], False),
        ("play_fail_precise", play_fail,
         {"phase": "Done", "result": 1, "gauge": 23, "score": 260, "skip": 0}, 4,
         base_draws, ["--timing", "precise", "--clock", "precise"], True),
        ("retry", make_retry(),
         {"phase": "Play", "gauge": 20, "score": 0}, 0,
         base_draws | {"overlay"}, [], False),
        ("abort", make_abort(),
         {"phase": "Done", "result": 2, "gauge": 20, "score": 0, "skip": 1}, 0,
         {"sheet", "score_frame", "score_digits", "clef", "frame",
          "curtain"}, [], False),
    ]
    failures = 0
    for name, directory, expected, min_hits, required_draws, extra, reader_only in cases:
        reader_lines, hits, final, draws = run_fixture(
            READER, directory, True, name, extra)
        problems = []
        if reader_only:
            reader_lines2, hits2, final2, draws2 = run_fixture(
                READER, directory, True, f"{name}_b", extra)
            if reader_lines != reader_lines2 or hits != hits2 or final != final2:
                problems.append("reader output is not deterministic")
            if (directory / "draw_play_fail_precise.csv").read_bytes() != (
                    directory / "draw_play_fail_precise_b.csv").read_bytes():
                problems.append("precise draw trace is not deterministic")
            replay_hits, replay_final = hits, final
        else:
            replay_lines, replay_hits, replay_final, _ = run_fixture(
                REPLAY, directory, False, name, extra)
            if reader_lines != replay_lines:
                problems.append("reader/replay output differs")
            if hits != replay_hits or final != replay_final:
                problems.append("reader/replay summary differs")
        if hits < min_hits:
            problems.append(f"expected >= {min_hits} hits, got {hits}")
        for key, want in expected.items():
            if final.get(key) != want:
                problems.append(f"{key} want {want} got {final.get(key)}")
        frame_count = max(draws) + 1 if draws else 0
        missing_common = [
            cat for cat in ("sheet", "score_frame", "score_digits", "clef")
            if not all(cat in draws.get(i, set()) for i in range(frame_count))
        ]
        if missing_common:
            problems.append(f"missing per-frame draw categories {missing_common}")
        seen = set().union(*draws.values()) if draws else set()
        missing_seen = sorted(required_draws - seen)
        if missing_seen:
            problems.append(f"missing draw categories {missing_seen}")
        if name in ("abort", "play_fail_auto2") and "overlay" in seen:
            problems.append("abort should not draw continue overlay")
        ok = not problems
        if not ok:
            failures += 1
        print(f"=== {name}: {'OK' if ok else 'FAIL'} "
              f"lines={len(reader_lines)} hits={hits} final={final} "
              f"draw_frames={frame_count} draw_cats={len(seen)}"
              + (f" problems={problems}" if problems else ""))
    print(f"fixture smoke: cases={len(cases)} failures={failures}")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
