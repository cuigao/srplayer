#!/usr/bin/env python3
"""Deterministic pixel baseline for the project-default menu UI pack.

Renders Title / Song Select / Option with `assets/ui/default` (no retail
assets required) for both the SDL and OpenGL backends, runs each shot twice in
fresh APPDATA directories, checks that BMP bytes are identical, compares
SHA-256 against the committed `tools/analysis/default_menu_baseline.json`, and
verifies SDL vs GL pixels match within <=1 LSB.

Usage:
  python tools/analysis/default_menu_verify.py
  python tools/analysis/default_menu_verify.py --update-baseline
"""

from __future__ import annotations

import argparse
import hashlib
import json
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
SONGS = ROOT / "data" / "songs"
OUT = ROOT / "out" / "default_menu_verify"
BASELINE = Path(__file__).resolve().parent / "default_menu_baseline.json"

# name -> extra args appended after --songs/--ui.
CASES = [
    ("title_neutral", ["--menu-shot", "title", "{bmp}", "--menu-mouse", "800", "650"]),
    ("title_hover_option", ["--menu-shot", "title", "{bmp}", "--menu-mouse", "150", "470"]),
    ("title_down_option", ["--menu-shot", "title", "{bmp}", "--menu-mouse", "150", "470",
                           "--menu-mouse-down"]),
    ("select_initial", ["--menu-shot", "select", "{bmp}", "--menu-song", "DEMO",
                        "--menu-mouse", "700", "500"]),
    ("option_fresh", ["--menu-shot", "option", "{bmp}", "--menu-mouse", "150", "470"]),
]


def render(backend: str, name: str, run: int, args: list[str]) -> bytes | None:
    appdata = OUT / "appdata" / f"{backend}_{name}_{run}"
    if appdata.exists():
        shutil.rmtree(appdata)
    appdata.mkdir(parents=True)
    bmp = OUT / f"{backend}_{name}_{run}.bmp"
    if bmp.exists():
        bmp.unlink()
    env = os.environ.copy()
    env["APPDATA"] = str(appdata)
    resolved = [a.format(bmp=str(bmp)) for a in args]
    result = subprocess.run(
        [str(PLAYER), "--songs", str(SONGS), "--ui", str(DEFAULT_UI),
         "--renderer", backend, *resolved],
        cwd=ROOT, env=env, capture_output=True, text=True,
        encoding="utf-8", errors="replace", timeout=60)
    combined = result.stdout + "\n" + result.stderr
    if any(tag in combined for tag in (
            "SDL_Init failed", "SDL_CreateWindow failed",
            "SDL_CreateRenderer failed")):
        return None
    if result.returncode != 0 or not bmp.exists():
        raise RuntimeError(
            f"default menu shot {name} failed rc={result.returncode}: "
            f"{combined[-500:]}")
    data = bmp.read_bytes()
    if data[:2] != b"BM" or len(data) <= 100000:
        raise RuntimeError(f"default menu shot {name}: invalid BMP")
    return data


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--update-baseline", action="store_true")
    args = parser.parse_args()

    required = [PLAYER, DEFAULT_UI / "ui.json"]
    missing = [str(p) for p in required if not p.exists()]
    if missing:
        print("default menu verify: skipped (missing " + ", ".join(missing[:2]) + ")")
        return 0

    baseline: dict[str, dict[str, str]] = {}
    if BASELINE.exists() and not args.update_baseline:
        loaded = json.loads(BASELINE.read_text(encoding="utf-8")).get("cases", {})
        if loaded and all(isinstance(v, dict) for v in loaded.values()):
            baseline = loaded

    ok = True
    updated: dict[str, dict[str, str]] = {}
    for name, case_args in CASES:
        pixels: dict[str, np.ndarray] = {}
        updated[name] = {}
        for backend in ("sdl", "gl"):
            first = render(backend, name, 0, case_args)
            if first is None:
                print("default menu verify: skipped (no SDL video device)")
                return 0
            second = render(backend, name, 1, case_args)
            digest = hashlib.sha256(first).hexdigest()
            deterministic = second is not None and first == second
            expected = baseline.get(name, {}).get(backend)
            match = expected is None or expected == digest
            status = "OK" if deterministic and match else "FAIL"
            if deterministic and match:
                print(f"default menu {name}[{backend}]: sha256={digest[:16]} A/B=0 "
                      f"baseline={'new' if expected is None else 'match'} -> OK")
            else:
                print(f"default menu {name}[{backend}]: deterministic={deterministic} "
                      f"sha256={digest[:16]} expected={str(expected)[:16]} -> FAIL")
                ok = False
            updated[name][backend] = digest
            bmp = OUT / f"{backend}_{name}_0.bmp"
            pixels[backend] = np.asarray(Image.open(bmp).convert("RGB")).astype(int)
        diff = np.abs(pixels["sdl"] - pixels["gl"]).max(axis=2)
        peak = int(diff.max())
        cross_ok = peak <= 1
        print(f"default menu {name} sdl/gl: max={peak} -> "
              f"{'OK' if cross_ok else 'FAIL'}")
        ok = ok and cross_ok

    if args.update_baseline or not BASELINE.exists():
        BASELINE.write_text(
            json.dumps({
                "notes": "SHA-256 of default UI menu BMP captures; "
                         "generated by tools/analysis/default_menu_verify.py --update-baseline.",
                "cases": updated,
            }, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        print("wrote baseline:", BASELINE.relative_to(ROOT))
    print("default menu verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
