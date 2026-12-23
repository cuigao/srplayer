#!/usr/bin/env python3
"""Regression: real-audio demo song must advance past 8s to its full 12s end.

Runs the bundled `data/songs/demo` through the real audio clock (no fixture),
AutoFree + initial gauge 40 so the song completes with result 0. A duplicate
of the 8s audio / old retry-at-EOF loop would stick at 8.0s in Play forever.

Skips successfully when no audio device is available.
"""

from __future__ import annotations

import csv
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PLAYER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
SONG = ROOT / "data" / "songs" / "demo"
UI = ROOT / "assets" / "ui" / "default"
OUT = ROOT / "out" / "demo_audio_verify"


def main() -> int:
    if not PLAYER.exists():
        print("demo audio verify: skipped (missing srplayer)")
        return 0
    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)
    appdata = OUT / "appdata"
    appdata.mkdir()
    trace = OUT / "flow.csv"
    env = os.environ.copy()
    env["APPDATA"] = str(appdata)
    cmd = [
        str(PLAYER), "--song", str(SONG), "--ui", str(UI),
        "--language", "en", "--difficulty", "hard",
        "--auto-free", "1", "--gauge", "40",
        "--no-intro", "--play", "--quit-on-end", "--word", "off",
        "--no-imgui", "--flow-trace", str(trace),
    ]
    start = time.time()
    proc = subprocess.Popen(cmd, cwd=ROOT, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, encoding="utf-8", errors="replace")
    try:
        stdout, _ = proc.communicate(timeout=22.0)
        timed_out = False
    except subprocess.TimeoutExpired:
        proc.kill()
        stdout, _ = proc.communicate()
        timed_out = True
    elapsed = time.time() - start
    if "audio disabled:" in (stdout or ""):
        print("demo audio verify: skipped (no audio device)")
        return 0
    phases: list[str] = []
    last_time = 0.0
    if trace.exists():
        with trace.open(newline="", encoding="utf-8") as handle:
            for row in csv.DictReader(handle):
                phase = row.get("phase", "")
                if not phases or phases[-1] != phase:
                    phases.append(phase)
                try:
                    last_time = float(row.get("t_ms", "0")) / 1000.0
                except ValueError:
                    pass
    good = (
        not timed_out and proc.returncode == 0 and
        "flow: done, result 0" in (stdout or "") and
        "Play" in phases and "Track3" in phases and "Done" in phases and
        elapsed >= 10.0
    )
    print(f"demo audio verify: elapsed={elapsed:.2f}s rc={proc.returncode} "
          f"timeout={timed_out} phases={phases} -> {'OK' if good else 'FAIL'}")
    if not good:
        print((stdout or "")[-1200:])
    return 0 if good else 1


if __name__ == "__main__":
    raise SystemExit(main())
