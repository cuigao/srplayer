#!/usr/bin/env python3
"""Pixel consistency between the SDL and OpenGL Reader backends.

Renders the same default-UI demo frames with `--renderer sdl` and
`--renderer gl`, then requires max channel difference <= 1 (the documented
pixel tolerance). Covers the native lyric overlay path (`--word normal/hq/off`).

Skips successfully when SDL video is unavailable.
"""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
PLAYER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
DEFAULT_UI = ROOT / "assets" / "ui" / "default"
SONG = ROOT / "data" / "songs" / "demo"
OUT = ROOT / "out" / "reader_backend_verify"

CASES = [
    ("t0_5", ["--time", "0.5"]),
    ("t2", ["--time", "2"]),
    ("t4_5", ["--time", "4.5"]),
    ("t2_word_off", ["--time", "2", "--word", "off"]),
    ("t2_word_hq", ["--time", "2", "--word", "hq"]),
    ("t2_auto_free", ["--time", "2", "--auto-free", "1"]),
]


def render(backend: str, name: str, extra: list[str]) -> np.ndarray | None:
    appdata = OUT / "appdata"
    if appdata.exists():
        shutil.rmtree(appdata)
    appdata.mkdir(parents=True)
    bmp = OUT / f"{name}_{backend}.bmp"
    if bmp.exists():
        bmp.unlink()
    env = os.environ.copy()
    env["APPDATA"] = str(appdata)
    result = subprocess.run(
        [str(PLAYER), "--song", str(SONG), "--ui", str(DEFAULT_UI),
         "--renderer", backend, "--screenshot", str(bmp), *extra],
        cwd=ROOT, env=env, capture_output=True, text=True,
        encoding="utf-8", errors="replace", timeout=60)
    combined = result.stdout + "\n" + result.stderr
    if any(tag in combined for tag in (
            "SDL_Init failed", "SDL_CreateWindow failed",
            "SDL_CreateRenderer failed")):
        return None
    if result.returncode != 0 or not bmp.exists():
        raise RuntimeError(
            f"reader {backend} shot {name} failed rc={result.returncode}: "
            f"{combined[-500:]}")
    return np.asarray(Image.open(bmp).convert("RGB")).astype(int)


def main() -> int:
    if not PLAYER.exists() or not DEFAULT_UI.joinpath("ui.json").exists():
        print("reader backend verify: skipped (missing player/default UI)")
        return 0
    OUT.mkdir(parents=True, exist_ok=True)
    ok = True
    for name, extra in CASES:
        sdl = render("sdl", name, extra)
        if sdl is None:
            print("reader backend verify: skipped (no SDL video device)")
            return 0
        gl = render("gl", name, extra)
        if gl is None:
            print("reader backend verify: skipped (no SDL video device)")
            return 0
        if sdl.shape != gl.shape:
            print(f"reader backend {name}: shape {sdl.shape} vs {gl.shape} -> FAIL")
            ok = False
            continue
        diff = np.abs(sdl - gl).max(axis=2)
        peak = int(diff.max())
        gt1 = int((diff > 1).sum())
        good = peak <= 1 and gt1 == 0
        print(f"reader backend {name}: max={peak} gt1={gt1} -> "
              f"{'OK' if good else 'FAIL'}")
        ok = ok and good
    print("reader backend verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
