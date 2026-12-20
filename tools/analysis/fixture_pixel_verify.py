"""Pixel-level regression for the headless software reader.

Two layers of checks:

1. Offline default-UI baseline (always runs, no retail assets required):
   builds a small deterministic demo fixture, renders it twice through
   `srplayer --pixel-dump` (A/B), asserts byte-identical BGRA frames, and
   checks SHA-256 digests against `tools/analysis/pixel_baseline.json`.
   Lyric text is disabled (`--word off`) because WordP is a Windows GDI
   layer; lyric pixel evidence is covered by the optional retail captures.

2. Optional retail-original captures (`--original`, or `--original-case NAME`):
   runs the clone on the local fixtures used for the saved framebuffer dumps
   under `out/game-run/fb_pixel_*` and compares RGB channels through
   `pixel_compare.py`. Outside x=1279 every frame must be <=1 LSB; the
   sheet.png alpha=254 right column is allowed <=2 LSB because of the retail
   dirty-rect history (`--tolerance 1 --allow-column 1279`). `clear/fail` do
   not need the column exception. Cases are independent and run in parallel
   (`--jobs N`, default 4). `--pixel-tolerance` is fixed at 1 LSB.

Local outputs and diff panels stay under out/pixel_verify/ (gitignored).
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
READER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
PY = sys.executable
OUT = ROOT / "out" / "pixel_verify"
BASELINE = ROOT / "tools" / "analysis" / "pixel_baseline.json"
DEFAULT_UI = ROOT / "assets" / "ui" / "default"
ORIGINAL_UI = ROOT / "assets" / "ui" / "original"
DEMO_SONG = ROOT / "data" / "songs" / "demo"
SR01 = ROOT / "data" / "songs" / "SR01"
TRACE_FIXTURE = ROOT / "out" / "fixture_trace2"
MATRIX = ROOT / "out" / "fixture_path_matrix"

KEY_TO_DIK = {
    "a": 0x1E, "s": 0x1F, "d": 0x20, "f": 0x21, "g": 0x22, "h": 0x23,
    "j": 0x24, "k": 0x25, "l": 0x26, ";": 0x27,
}

OFFLINE_INDICES = [0, 1, 2, 55, 58, 59, 60, 61, 62, 63, 64, 70,
                   110, 120, 150, 180, 240, 300, 360, 369]

ORIGINAL_CASES = {
    "hit": {
        "fixture": TRACE_FIXTURE,
        "log": ROOT / "out" / "game-run" / "flow_pixel_hit.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_hit",
        "extra": [],
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "trans": {
        "fixture": TRACE_FIXTURE,
        "log": ROOT / "out" / "game-run" / "flow_pixel_trans.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_trans",
        "extra": [],
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "trans12_full2": {
        "fixture": MATRIX / "retry_a+0ms",
        "log": ROOT / "out" / "game-run" / "flow_pixel_trans12_full2.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_trans12_full2",
        "extra": [],
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "trans4": {
        "fixture": MATRIX / "retry_a+0ms",
        "log": ROOT / "out" / "game-run" / "flow_pixel_trans4.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_trans4",
        "extra": [],
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "lyrics": {
        "fixture": TRACE_FIXTURE,
        "log": ROOT / "out" / "game-run" / "flow_pixel_lyrics.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_lyrics",
        "extra": [],
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "lyricend": {
        "fixture": TRACE_FIXTURE,
        "log": ROOT / "out" / "game-run" / "flow_pixel_lyricend.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_lyricend",
        "extra": [],
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "clear": {
        "fixture": MATRIX / "clear_a+0ms_short60",
        "log": ROOT / "out" / "game-run" / "flow_pixel_clear.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_clear",
        "extra": ["--auto-free", "1"],
        "tolerance": 1,
    },
    "capdemo": {
        "fixture": TRACE_FIXTURE,
        "log": ROOT / "out" / "game-run" / "flow_pixel_capdemo3.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_capdemo3",
        "extra": ["--auto-free", "2"],
        "tolerance": 1,
    },
    "fail": {
        "fixture": MATRIX / "fail_a+0ms_short60",
        "log": ROOT / "out" / "game-run" / "flow_pixel_fail.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_fail",
        "extra": [],
        "tolerance": 1,
    },
    "fail_overlay": {
        "fixture": MATRIX / "fail_a+0ms_short60",
        "log": ROOT / "out" / "game-run" / "flow_pixel_fail_overlay.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_fail_overlay",
        "extra": [],
        "tolerance": 1,
    },
    "retry": {
        "fixture": MATRIX / "retry_a+0ms_short60",
        "log": ROOT / "out" / "game-run" / "flow_pixel_retry.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_retry",
        "extra": [],
        "tolerance": 1,
    },
    "abort": {
        "fixture": MATRIX / "abort_a+0ms_short60",
        "log": ROOT / "out" / "game-run" / "flow_pixel_abort.log",
        "dir": ROOT / "out" / "game-run" / "fb_pixel_abort",
        "extra": [],
        "tolerance": 1,
    },
    "sr09_bganim": {
        "song": "SR09",
        "fixture": TRACE_FIXTURE,
        "log": ROOT / "out" / "game-run" / "flow_probe_sr09g3dense.log",
        "dir": ROOT / "out" / "game-run" / "fb_probe_sr09g3dense",
        "extra": [],
        "word": "normal",
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "sr09_cycle": {
        "song": "SR09",
        "fixture": ROOT / "out" / "fixture_trace2_nokey",
        "log": ROOT / "out" / "game-run" / "flow_probe_sr09_cycle.log",
        "dir": ROOT / "out" / "game-run" / "fb_probe_sr09_cycle",
        "extra": [],
        "word": "normal",
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "sr03_echar": {
        "song": "SR03",
        "fixture": ROOT / "out" / "fixture_trace2_nokey",
        "log": ROOT / "out" / "game-run" / "flow_probe_sr03_echar.log",
        "dir": ROOT / "out" / "game-run" / "fb_probe_sr03_echar",
        "extra": [],
        "word": "normal",
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "sr03_lyric_empty": {
        "song": "SR03",
        "fixture": ROOT / "out" / "fixture_trace2_nokey",
        "log": ROOT / "out" / "game-run" / "flow_probe_sr03_lyric_empty.log",
        "dir": ROOT / "out" / "game-run" / "fb_probe_sr03_lyric_empty",
        "extra": [],
        "word": "normal",
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "sr03_lyric_empty_hq": {
        "song": "SR03",
        "fixture": ROOT / "out" / "fixture_trace2_nokey",
        "log": ROOT / "out" / "game-run" / "flow_probe_sr03_lyric_empty_hq.log",
        "dir": ROOT / "out" / "game-run" / "fb_probe_sr03_lyric_empty_hq",
        "extra": [],
        "word": "hq",
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "sr09_empty_press": {
        "song": "SR09",
        "fixture": TRACE_FIXTURE,
        "log": ROOT / "out" / "game-run" / "flow_probe_sr09g1.log",
        "dir": ROOT / "out" / "game-run" / "fb_probe_sr09g1",
        "extra": [],
        "word": "normal",
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "sr09_bganim_early": {
        "song": "SR09",
        "fixture": ROOT / "out" / "fixture_trace2_nokey",
        "log": ROOT / "out" / "game-run" / "flow_probe_sr09g1nokey.log",
        "dir": ROOT / "out" / "game-run" / "fb_probe_sr09g1nokey",
        "extra": [],
        "word": "normal",
        "tolerance": 1,
        "allow_columns": [1279],
    },
    "sr09_bganim_end": {
        "song": "SR09",
        "fixture": TRACE_FIXTURE,
        "log": ROOT / "out" / "game-run" / "flow_probe_sr09end.log",
        "dir": ROOT / "out" / "game-run" / "fb_probe_sr09end",
        "extra": [],
        "word": "normal",
        "tolerance": 1,
        "allow_columns": [1279],
    },
}


def run(cmd: list[str], log_path: Path | None = None) -> bool:
    result = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True,
                            errors="replace")
    if log_path is not None:
        log_path.parent.mkdir(parents=True, exist_ok=True)
        log_path.write_text(
            "".join(["$ " + " ".join(cmd) + "\n",
                     result.stdout, result.stderr]), encoding="utf-8")
    if result.returncode != 0:
        print(f"command failed ({result.returncode}): {' '.join(cmd)}",
              file=sys.stderr)
        tail = (result.stdout + result.stderr).strip().splitlines()[-8:]
        for line in tail:
            print("  " + line, file=sys.stderr)
    return result.returncode == 0


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def make_demo_fixture(name: str, auto_free: bool) -> Path:
    directory = OUT / "fixtures" / name
    directory.mkdir(parents=True, exist_ok=True)
    ticks_per_frame = 88200 // 60
    total = 370
    with (directory / "frames.csv").open("w", newline="", encoding="utf-8") as out:
        out.write("index,audio,delta,state\n")
        for i in range(total):
            # One logic delta every frame keeps the lamp/gauge/clef updates
            # and auto-note ordering fully deterministic with fixture frames.
            out.write(f"{i},{i * ticks_per_frame},1,3\n")
    inputs = []
    if not auto_free:
        with (DEMO_SONG / "chart" / "hard.csv").open(newline="", encoding="utf-8") as handle:
            for row in csv.DictReader(handle):
                key = (row.get("key") or "").strip().lower()
                if key not in KEY_TO_DIK:
                    continue
                tick = int(row["tick"])
                frame = tick // ticks_per_frame
                if frame < total - 2:
                    inputs.append((frame, KEY_TO_DIK[key], 0x80))
                    inputs.append((frame + 1, KEY_TO_DIK[key], 0))
    with (directory / "inputs.csv").open("w", newline="", encoding="utf-8") as out:
        out.write("index,dik,value\n")
        for index, dik, value in sorted(inputs):
            out.write(f"{index},{dik},{value}\n")
    return directory


def render_default(case_name: str, fixture: Path, auto_free: bool, tag: str) -> Path:
    dump = OUT / "offline" / case_name / tag
    if dump.exists():
        import shutil
        shutil.rmtree(dump)
    cmd = [
        str(READER), "--song", str(DEMO_SONG), "--ui", str(DEFAULT_UI),
        "--language", "en", "--fixture", str(fixture / "frames.csv"),
        "--fixture-inputs", str(fixture / "inputs.csv"),
        "--difficulty", "hard", "--input-offset-ms", "0", "--word", "off",
        "--pixel-dump", str(dump),
        "--pixel-indices", ",".join(str(i) for i in OFFLINE_INDICES),
    ]
    if auto_free:
        cmd += ["--auto-free", "1"]
    if not run(cmd, OUT / "logs" / f"offline_{case_name}_{tag}.log"):
        raise RuntimeError(f"render failed: {case_name}/{tag}")
    return dump


def run_offline(update_baseline: bool) -> bool:
    cases = [
        ("play", False),
        ("auto", True),
    ]
    baseline_frames: dict[str, dict[str, str]] = {}
    if BASELINE.exists() and not update_baseline:
        try:
            baseline_frames = json.loads(BASELINE.read_text(encoding="utf-8")).get(
                "cases", {})
        except Exception as exc:
            print(f"cannot parse baseline: {exc}", file=sys.stderr)
            return False
    ok = True
    generated: dict[str, dict[str, str]] = {}
    for case_name, auto_free in cases:
        fixture = make_demo_fixture(case_name, auto_free)
        try:
            a = render_default(case_name, fixture, auto_free, "A")
            b = render_default(case_name, fixture, auto_free, "B")
        except Exception as exc:
            print(f"offline pixel {case_name}: {exc}", file=sys.stderr)
            return False
        digests: dict[str, str] = {}
        case_ok = True
        for index in OFFLINE_INDICES:
            filename = f"fb_{index:06d}.raw"
            path_a = a / filename
            path_b = b / filename
            if not path_a.exists() or not path_b.exists():
                print(f"offline pixel {case_name}: missing {filename}",
                      file=sys.stderr)
                case_ok = False
                continue
            bytes_a = path_a.read_bytes()
            bytes_b = path_b.read_bytes()
            if bytes_a != bytes_b:
                print(f"offline pixel {case_name}: A/B differ at {filename}",
                      file=sys.stderr)
                case_ok = False
                continue
            digests[str(index)] = sha256_file(path_a)
        generated[case_name] = digests
        expected = baseline_frames.get(case_name)
        if update_baseline:
            continue
        if expected is None:
            print(f"offline pixel {case_name}: missing baseline entry",
                  file=sys.stderr)
            case_ok = False
        else:
            for index in OFFLINE_INDICES:
                key = str(index)
                if expected.get(key) != digests.get(key):
                    print(
                        f"offline pixel {case_name}: baseline mismatch fixture_{index} "
                        f"expected={expected.get(key)} got={digests.get(key)}",
                        file=sys.stderr)
                    case_ok = False
        print(f"offline pixel {case_name}: frames={len(digests)} "
              f"A/B=0 -> {'OK' if case_ok else 'FAIL'}")
        ok = ok and case_ok
    if update_baseline:
        BASELINE.write_text(
            json.dumps({
                "format": "sr-pixel-baseline/1",
                "width": 1280,
                "height": 720,
                "notes": "SHA-256 of exported BGRA frames from default UI/demo; "
                         "lyrics disabled (--word off).",
                "cases": generated,
            }, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        print(f"wrote baseline: {BASELINE}")
    return ok


def indices_from_log(log_path: Path) -> list[int]:
    indices: set[int] = set()
    pattern = re.compile(r'"op":"fb_dump".*?"fixture":(-?\d+)')
    with log_path.open("r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if '"op":"fb_dump"' in line and "fb.config" not in line:
                match = pattern.search(line)
                if match:
                    value = int(match.group(1))
                    if value >= 0:
                        indices.add(value)
    return sorted(indices)


def run_original_case(name: str):
    """Run one retail-original pixel comparison (thread-safe, no shared paths)."""
    case = ORIGINAL_CASES[name]
    fixture = case["fixture"]
    log_path = case["log"]
    original_dir = case["dir"]
    missing = [
        str(p) for p in (fixture / "frames.csv", log_path, original_dir)
        if not p.exists()
    ]
    if missing:
        return (name, False, 0, "missing inputs", [
            f"original pixel {name}: missing {', '.join(missing)}",
        ])
    indices = indices_from_log(log_path)
    if not indices:
        return (name, False, 0, "no fb_dump fixtures", [
            f"original pixel {name}: no fb_dump fixtures in {log_path}",
        ])
    dump = OUT / "original" / name / "clone"
    if dump.exists():
        import shutil
        shutil.rmtree(dump)
    cmd = [
        str(READER),
        "--song", str(ROOT / "data" / "songs" / case.get("song", "SR01")),
        "--ui", str(ORIGINAL_UI),
        "--language", "cn",
        "--word", case.get("word", "hq"),
        "--fixture", str(fixture / "frames.csv"),
        "--difficulty", "hard", "--input-offset-ms", "0",
    ]
    inputs = fixture / "inputs.csv"
    if inputs.exists():
        cmd += ["--fixture-inputs", str(inputs)]
    cmd += list(case["extra"])
    cmd += ["--pixel-dump", str(dump),
            "--pixel-indices", ",".join(str(i) for i in indices)]
    if not run(cmd, OUT / "logs" / f"original_{name}_clone.log"):
        return (name, False, len(indices), "clone render failed", [
            f"original pixel {name}: clone render failed",
        ])
    compare = [
        PY, str(ROOT / "tools" / "analysis" / "pixel_compare.py"),
        "--original-dir", str(original_dir),
        "--original-log", str(log_path),
        "--clone-dir", str(dump),
        "--out-dir", str(OUT / "original" / name / "diff"),
        "--json", str(OUT / "original" / name / "report.json"),
        "--tolerance", str(case["tolerance"]),
    ]
    for column in case.get("allow_columns", []):
        compare += ["--allow-column", str(column),
                    "--allow-column-tolerance", "2"]
    result = subprocess.run(compare, cwd=ROOT, capture_output=True, text=True,
                            errors="replace")
    log = OUT / "logs" / f"original_{name}_compare.log"
    log.write_text(result.stdout + result.stderr, encoding="utf-8")
    last = [line for line in (result.stdout + result.stderr).splitlines()
            if line.strip()]
    tail = last[-1] if last else "(no output)"
    passed = result.returncode == 0
    errors = [] if passed else [
        f"original pixel {name}: FAIL",
        *("  " + line for line in last[-10:]),
    ]
    return (name, passed, len(indices), tail, errors)


def run_original(case_names: list[str], jobs: int = 1) -> bool:
    # Each case has its own fixture/log/dump/diff/report paths, so clone
    # rendering and pixel comparison can run concurrently across cases.
    workers = max(1, min(jobs, len(case_names)))
    if workers == 1:
        results = [run_original_case(name) for name in case_names]
    else:
        from concurrent.futures import ThreadPoolExecutor
        with ThreadPoolExecutor(max_workers=workers) as pool:
            results = list(pool.map(run_original_case, case_names))
    ok = True
    for name, passed, frame_count, tail, errors in results:
        case = ORIGINAL_CASES[name]
        allow = case.get("allow_columns", [])
        tolerance_text = f"tolerance={case['tolerance']}"
        if allow:
            tolerance_text += f" col{','.join(str(c) for c in allow)}<=2"
        print(f"original pixel {name}: frames={frame_count} "
              f"{tolerance_text} {tail} -> "
              f"{'OK' if passed else 'FAIL'}")
        if not passed:
            for line in errors:
                print(line, file=sys.stderr)
            ok = False
    return ok


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original", action="store_true",
                        help="also run local retail-original capture comparisons")
    parser.add_argument("--original-case", action="append",
                        choices=sorted(ORIGINAL_CASES),
                        help="run only the selected retail capture case (repeatable)")
    parser.add_argument("--update-baseline", action="store_true",
                        help="rewrite tools/analysis/pixel_baseline.json")
    parser.add_argument("--jobs", type=int, default=4,
                        help="parallel workers for --original cases (default 4)")
    args = parser.parse_args()
    ok = run_offline(args.update_baseline)
    if args.update_baseline:
        return 0 if ok else 1
    if args.original or args.original_case:
        cases = args.original_case or sorted(ORIGINAL_CASES)
        ok = run_original(cases, args.jobs) and ok
    print("pixel verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
