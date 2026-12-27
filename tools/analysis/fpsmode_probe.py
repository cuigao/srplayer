"""Probe original-judge timing under forced FPSMode 30/15 vs FULL.

Retail SR.exe has no normal FPSMode setting; the dev hook can force the
internal field `[form+0x9C]` through `SRHOOK_FPSMODE=30|15|full`.  This tool
builds matching-rate fixtures from the recorded SR01 trace, injects one key
press per chart note at a configured early/late offset (ms), runs the retail
game through `srhook_launcher`, and summarises the resulting judge grades and
measured `[lo, hi]` windows.

Usage:
  python tools/analysis/fpsmode_probe.py [--seconds 60]
      [--offsets -100,-60,-30,0,30,60,100] [--modes full,30,15]
      [--skip-run] [--archive DIR]

Outputs under out/fpsmode/:
  probe_<mode>/frames.csv, inputs.csv, schedule.csv
  probe_<mode>.log
  probe_results.csv
"""

from __future__ import annotations

import argparse
import csv
import json
import os
import statistics
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

from out_paths import out_path, set_archive_root

ROOT = Path(__file__).resolve().parents[2]
PY = sys.executable
CHART = ROOT / "data" / "songs" / "SR01" / "chart" / "hard.csv"
SOURCE_SONG = ROOT / "data" / "songs" / "SR01" / "source" / "song.txt"
OUT = ROOT / "out" / "fpsmode"
WORDS_PER_MS = 88.2

# DirectInput keyboard scan codes for the playable chart characters.
DIK = {
    "q": 0x10, "w": 0x11, "e": 0x12, "r": 0x13, "t": 0x14,
    "y": 0x15, "u": 0x16, "i": 0x17, "o": 0x18, "p": 0x19,
    "a": 0x1E, "s": 0x1F, "d": 0x20, "f": 0x21, "g": 0x22,
    "h": 0x23, "j": 0x24, "k": 0x25, "l": 0x26, ";": 0x27,
    "z": 0x2C, "x": 0x2D, "c": 0x2E, "v": 0x2F, "b": 0x30,
    "n": 0x31, "m": 0x32, ",": 0x33, ".": 0x34, "/": 0x35,
}

MODE_SPECS = {
    "full": ("60", None),
    "30": ("30", "30"),
    "15": ("15", "15"),
}


def load_chart() -> list[tuple[int, str, int]]:
    """Return (tick, key, retail noteIdx) for each playable chart row.

    `judge.hit.noteIdx` indexes the retail note array, which also contains
    the four lyric lines per lyric block; the internal index is therefore the
    0-based data-line index in the source `song.txt`, not the hard.csv row.
    """
    chart_rows = list(csv.DictReader(CHART.open("r", encoding="utf-8-sig", newline="")))
    source_notes = []
    data_index = 0
    with SOURCE_SONG.open("r", encoding="utf-8-sig") as handle:
        for raw in handle:
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split(",")
            tick = int(parts[0])
            sample = parts[2].strip() if len(parts) > 2 else ""
            key = parts[3].strip().lower() if len(parts) > 3 else ""
            internal = data_index
            data_index += 1
            if sample.startswith("@"):
                continue
            source_notes.append((tick, key, internal))
    if len(source_notes) != len(chart_rows):
        raise RuntimeError("chart/source song.txt note count mismatch")
    rows = []
    for chart_row, (tick, key, internal) in zip(chart_rows, source_notes):
        chart_tick = int(chart_row["tick"])
        chart_key = chart_row["key"].strip().lower()
        if chart_tick != tick or chart_key != key:
            raise RuntimeError("chart/source song.txt order mismatch")
        rows.append((tick, key, internal))
    return rows


def select_notes(chart: list[tuple[int, str, int]],
                 offsets_ms: list[int], max_tick: int) -> list[tuple[int, str, int, int]]:
    """Pick notes away from same-key neighbours so probes cannot cross-hit."""
    by_key: dict[str, list[int]] = defaultdict(list)
    for tick, key, _ in chart:
        by_key[key].append(tick)
    guard = max(120.0, 2.0 * max(abs(o) for o in offsets_ms) + 80.0) * WORDS_PER_MS
    selected = []
    for tick, key, internal in chart:
        if tick > max_tick:
            continue
        times = by_key[key]
        pos = times.index(tick)
        prev_tick = times[pos - 1] if pos > 0 else -10**12
        next_tick = times[pos + 1] if pos + 1 < len(times) else 10**12
        if tick - prev_tick <= guard or next_tick - tick <= guard:
            continue
        selected.append((tick, key, internal, 0))
    # Spread offsets cyclically over the song so each bucket samples the song.
    result = []
    for i, (tick, key, internal, _) in enumerate(selected):
        result.append((tick, key, internal, offsets_ms[i % len(offsets_ms)]))
    return result


def build_fixture(mode: str, seconds: float, notes, base_log: Path) -> Path:
    fps, _ = MODE_SPECS[mode]
    fixture = OUT / f"probe_{mode}"
    subprocess.run(
        [PY, str(ROOT / "tools" / "analysis" / "make_fixture_fps.py"),
         str(base_log), str(fixture), fps, str(seconds), "0", "0"],
        check=True)
    with (fixture / "frames.csv").open("r", encoding="utf-8", newline="") as handle:
        rows = list(csv.DictReader(handle))
    eligible = [r for r in rows if int(r["delta"]) > 0]
    by_index = {int(r["index"]): r for r in rows}

    events: list[tuple[int, int, int, int]] = []  # (index, seq, dik, value)
    schedule = []
    seq = 0
    for note_tick, key, note_index, offset_ms in notes:
        dik = DIK.get(key)
        if dik is None:
            continue
        target = note_tick + int(round(offset_ms * WORDS_PER_MS))
        down = next((int(r["index"]) for r in eligible
                     if int(r["audio"]) >= target), None)
        if down is None:
            continue
        release = next((int(r["index"]) for r in eligible
                        if int(r["index"]) > down), down + 1)
        events.append((down, seq, dik, 0x80))
        seq += 1
        events.append((release, seq, dik, 0x00))
        seq += 1
        schedule.append({
            "note_index": note_index,
            "tick": note_tick,
            "key": key,
            "dik": dik,
            "offset_ms": offset_ms,
            "target": target,
            "down_index": down,
            "down_audio": int(by_index[down]["audio"]),
            "release_index": release,
        })
    events.sort(key=lambda item: (item[0], item[1]))
    with (fixture / "inputs.csv").open("w", encoding="utf-8", newline="") as handle:
        handle.write("index,dik,value\n")
        for index, _seq, dik, value in events:
            handle.write(f"{index},{dik},{value}\n")
    with (fixture / "schedule.csv").open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(schedule[0].keys()))
        writer.writeheader()
        writer.writerows(schedule)
    return fixture


def run_mode(mode: str, fixture: Path) -> Path:
    log = OUT / f"probe_{mode}.log"
    frames = list(csv.DictReader((fixture / "frames.csv").open(
        "r", encoding="utf-8", newline="")))
    max_index = int(frames[-1]["index"])
    env = os.environ.copy()
    env.pop("SRHOOK_FPSMODE", None)
    forced = MODE_SPECS[mode][1]
    if forced is not None:
        env["SRHOOK_FPSMODE"] = forced
    subprocess.run(
        [PY, str(ROOT / "tools" / "analysis" / "original_fixture_run.py"),
         str(fixture), str(log),
         "--fps", "60",
         "--wait-index", str(max_index),
         "--max-wait", "180",
         "--settle", "1"],
        check=True, env=env)
    return log


def parse_log(log: Path):
    frames = {}
    hits = {}
    patches = []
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
                frames[item["frame"]] = item
            elif op == "judge.hit":
                hits.setdefault(item["noteIdx"], []).append(item)
            elif op in ("fpsmode.force", "fpsmode.patch", "fpsmode.hold"):
                patches.append(item)
    return frames, hits, patches


def analyse(mode: str, fixture: Path, log: Path):
    frames, hits, patches = parse_log(log)
    schedule = list(csv.DictReader((fixture / "schedule.csv").open(
        "r", encoding="utf-8", newline="")))
    rows = []
    for entry in schedule:
        note_index = int(entry["note_index"])
        note_tick = int(entry["tick"])
        offset_ms = int(entry["offset_ms"])
        hit_list = hits.get(note_index, [])
        hit = hit_list[0] if hit_list else None
        grade = int(hit["grade"]) if hit else 0
        window_ms = None
        actual_ms = None
        if hit is not None:
            frame = frames.get(hit["frame"])
            hi = int(frame["audio"]) if frame is not None else int(hit["now"])
            window_ms = (hi - int(hit["nowLo"])) / WORDS_PER_MS
            actual_ms = (hi - note_tick) / WORDS_PER_MS
        else:
            actual_ms = (int(entry["down_audio"]) - note_tick) / WORDS_PER_MS
        rows.append({
            "mode": mode,
            "note_index": note_index,
            "tick": note_tick,
            "key": entry["key"],
            "offset_ms": offset_ms,
            "grade": grade,
            "window_ms": round(window_ms, 1) if window_ms is not None else "",
            "actual_ms": round(actual_ms, 1),
            "frame": hit["frame"] if hit else "",
        })
    return rows, patches


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--seconds", type=float, default=60.0)
    parser.add_argument("--offsets", default="-100,-60,-30,0,30,60,100")
    parser.add_argument("--modes", default="full,30,15")
    parser.add_argument("--skip-run", action="store_true")
    parser.add_argument("--archive", default="")
    args = parser.parse_args()
    if args.archive:
        set_archive_root(args.archive)
    offsets = [int(v) for v in args.offsets.split(",") if v.strip()]
    modes = [m.strip() for m in args.modes.split(",") if m.strip()]
    OUT.mkdir(parents=True, exist_ok=True)
    base_log = out_path("game-run/dinput_trace2.log")
    chart = load_chart()
    # Keep audio margin after the last probed note for late offsets / release.
    max_tick = int(args.seconds * 88200) - int(0.25 * 88200)
    notes = select_notes(chart, offsets, max_tick)
    print(f"base_log={base_log} notes={len(notes)} offsets={offsets}")

    all_rows = []
    for mode in modes:
        fixture = build_fixture(mode, args.seconds, notes, base_log)
        log = OUT / f"probe_{mode}.log"
        if not args.skip_run:
            print(f"=== running mode {mode} ...")
            run_mode(mode, fixture)
        if not log.is_file():
            print(f"missing log {log}")
            continue
        rows, patches = analyse(mode, fixture, log)
        all_rows.extend(rows)
        print(f"=== mode {mode} patches={patches[:1]}")
        grouped = defaultdict(list)
        for row in rows:
            grouped[row["offset_ms"]].append(row)
        for offset in offsets:
            group = grouped.get(offset, [])
            if not group:
                continue
            grades = Counter(r["grade"] for r in group)
            windows = [r["window_ms"] for r in group if r["window_ms"] != ""]
            actual = [r["actual_ms"] for r in group]
            print(f"  offset {offset:+4d}ms n={len(group):2d} "
                  f"P={grades[3]:2d} G={grades[2]:2d} gd={grades[1]:2d} M={grades[0]:2d} "
                  f"win_med={statistics.median(windows) if windows else '-':>4} "
                  f"actual_med={statistics.median(actual):+6.1f}ms")

    results = OUT / "probe_results.csv"
    if all_rows:
        with results.open("w", encoding="utf-8", newline="") as handle:
            writer = csv.DictWriter(handle, fieldnames=list(all_rows[0].keys()))
            writer.writeheader()
            writer.writerows(all_rows)
        print("wrote", results)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
