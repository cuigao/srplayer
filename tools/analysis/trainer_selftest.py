#!/usr/bin/env python3
"""Non-interactive trainer/FIXED60 self-check.

Runs headless fixture replays against the bundled demo song (no original game
assets or audio device required) and verifies:

  * A-B loop wraps, captures loop snapshots and resets judge state;
  * --max-loops exits after the requested number of wraps;
  * --fixed60 prints the expected startup line and does not change fixture
    judgement/time semantics;
  * 30/60/144 fixture rates x --audio-clock write|play x --fixed60 match;
  * invalid loop option combinations are rejected.

Optional --live also runs one short real-window --no-audio --fixed60 loop to
verify the live pacing path; it is opt-in because it needs a desktop session.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
READER = ROOT / "build-cmake" / "Release" / "srreader.exe"
DEMO = ROOT / "data" / "songs" / "demo"
DEFAULT_UI = ROOT / "assets" / "ui" / "default"
OUT = ROOT / "out" / "trainer_selftest"


def make_fixture() -> Path:
    directory = OUT / "fixture"
    directory.mkdir(parents=True, exist_ok=True)
    path = directory / "frames.csv"
    with path.open("w", encoding="utf-8", newline="") as out:
        out.write("index,audio,delta,state\n")
        ticks_per_frame = 88200 // 60
        for i in range(360):
            out.write(f"{i},{i * ticks_per_frame},1,3\n")
    return path


def run_reader(args: list[str], timeout: int = 60) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(READER), *args],
        cwd=ROOT,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )


def trainer_lines(stdout: str) -> list[str]:
    return [line.strip() for line in stdout.splitlines()
            if line.startswith("trainer.loop,") or line.startswith("trainer:")]


def fixture_args(fixture: Path, *, loop: bool, fixed60: bool,
                 audio_clock: str = "write", fps: int = 60,
                 max_loops: int = 2, auto_free: int = 1) -> list[str]:
    args = [
        "--song", str(DEMO),
        "--ui", str(DEFAULT_UI),
        "--language", "en",
        "--fixture", str(fixture),
        "--difficulty", "hard",
        "--input-offset-ms", "0",
        "--word", "off",
        "--fixture-fps", str(fps),
        "--auto-free", str(auto_free),
        "--audio-clock", audio_clock,
    ]
    if loop:
        args += ["--loop-a", "0.5", "--loop-b", "1.1", "--max-loops", str(max_loops)]
    if fixed60:
        args.append("--fixed60")
    return args


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--live", action="store_true",
                        help="also run the live no-audio fixed60 loop check")
    args = parser.parse_args()

    if not READER.exists():
        print(f"trainer selftest: missing {READER}", file=sys.stderr)
        return 1
    fixture = make_fixture()
    failures = 0

    def check(condition: bool, message: str) -> None:
        nonlocal failures
        if not condition:
            print(f"FAIL: {message}", file=sys.stderr)
            failures += 1

    # 1. Fixture A-B loop with FIXED60 + auto notes.
    result = run_reader(fixture_args(fixture, loop=True, fixed60=True))
    lines = trainer_lines(result.stdout)
    check(result.returncode == 0, "loop_fixed60 exits 0")
    check("fixed60: enabled (60Hz frame pacing)" in result.stdout,
          "fixed60 startup line")
    check(len([l for l in lines if l.startswith("trainer.loop,")]) == 2,
          "loop_fixed60 wraps twice")
    check(all(l.startswith("trainer.loop,") and l.endswith(",0,21")
              for l in lines if l.startswith("trainer.loop,")),
          "loop snapshot captured after auto note (gauge 21)")
    check(any(l.startswith("trainer: loops=2 ") and "last_gauge=21" in l and
              "stopped=1" in l for l in lines),
          "loop_fixed60 summary reports loops=2 gauge=21 stopped=1")

    # 2. Same fixture without FIXED60 and with audio-clock play.
    plain = run_reader(fixture_args(fixture, loop=True, fixed60=False))
    check(plain.returncode == 0, "loop_plain exits 0")
    check("fixed60: enabled" not in plain.stdout,
          "fixed60 startup line absent without --fixed60")
    check(trainer_lines(plain.stdout) == lines,
          "loop result unchanged without fixed60")
    play = run_reader(fixture_args(fixture, loop=True, fixed60=True,
                                   audio_clock="play"))
    check(play.returncode == 0 and trainer_lines(play.stdout) == lines,
          "--audio-clock play matches write in fixture replay")

    # 3. 30/60/144Hz x write/play x fixed60 matrix.
    matrix_results: dict[tuple[int, str, bool], list[str]] = {}
    for fps in (30, 60, 144):
        for clock in ("write", "play"):
            for fixed60 in (False, True):
                run = run_reader(fixture_args(fixture, loop=True, fixed60=fixed60,
                                              audio_clock=clock, fps=fps))
                key = (fps, clock, fixed60)
                if run.returncode != 0:
                    check(False, f"matrix {key} exit {run.returncode}")
                    continue
                if fixed60:
                    check("fixed60: enabled (60Hz frame pacing)" in run.stdout,
                          f"matrix {key} fixed60 line")
                else:
                    check("fixed60: enabled" not in run.stdout,
                          f"matrix {key} lacks false fixed60 line")
                matrix_results[key] = trainer_lines(run.stdout)
    baseline = matrix_results.get((60, "write", False))
    check(baseline is not None and baseline == lines,
          "matrix 60/write/plain equals loop baseline")
    for key, value in matrix_results.items():
        check(value == baseline, f"matrix {key} matches loop baseline")
    print(f"trainer matrix: {len(matrix_results)} combos "
          f"30/60/144 x write/play x fixed60 -> "
          f"{'OK' if len(matrix_results) == 12 and not failures else 'FAIL'}")

    # 4. Invalid loop options are rejected.
    missing_b = run_reader(["--song", str(DEMO), "--ui", str(DEFAULT_UI),
                            "--fixture", str(fixture), "--loop-a", "0.5"])
    check(missing_b.returncode != 0 and "--loop-a and --loop-b" in missing_b.stderr,
          "loop-a without loop-b rejected")
    bad_order = run_reader(["--song", str(DEMO), "--ui", str(DEFAULT_UI),
                            "--fixture", str(fixture), "--loop-a", "1.0",
                            "--loop-b", "0.5"])
    check(bad_order.returncode != 0 and "--loop-b must be greater" in bad_order.stderr,
          "loop-b <= loop-a rejected")
    missing_loop = run_reader(["--song", str(DEMO), "--ui", str(DEFAULT_UI),
                               "--fixture", str(fixture), "--max-loops", "2"])
    check(missing_loop.returncode != 0 and "--max-loops requires" in missing_loop.stderr,
          "max-loops without loop rejected")

    # 5. Optional live no-audio/fixed60 loop check (needs a desktop session).
    if args.live:
        live = run_reader([
            "--song", str(DEMO), "--ui", str(DEFAULT_UI), "--language", "en",
            "--no-audio", "--play", "--no-intro", "--word", "off", "--fixed60",
            "--loop-a", "0.2", "--loop-b", "0.4", "--max-loops", "1",
            "--difficulty", "hard", "--input-offset-ms", "0",
        ], timeout=30)
        live_lines = trainer_lines(live.stdout)
        check(live.returncode == 0, "live fixed60 loop exits 0")
        check("fixed60: enabled (60Hz frame pacing)" in live.stdout,
              "live fixed60 startup line")
        check(len([l for l in live_lines if l.startswith("trainer.loop,")]) == 1,
              "live fixed60 loop wraps once")
        check(any(l.startswith("trainer: loops=1 ") and "stopped=1" in l
                  for l in live_lines), "live fixed60 loop summary")
        print("trainer live: " + " | ".join(live_lines))

    if failures == 0:
        print("trainer_selftest: ok")
        return 0
    print(f"trainer_selftest: {failures} failure(s)", file=sys.stderr)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
