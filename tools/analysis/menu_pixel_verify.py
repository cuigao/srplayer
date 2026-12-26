#!/usr/bin/env python3
"""Pixel regression for the Title / Song Select / Option menu screens.

Compares `srplayer --menu-shot` renders (original UI pack, both SDL and
OpenGL backends) against the local retail-original captures saved under out/
(not committed):

    out/p1_title_neutral.png / p1_title_hover_option.png / p1_title_down_option.png
    out/p1_select_initial.png / p1_select_back_hover.png / p1_select_back_down.png
    out/config_orig2.png

Cursor regions (drawn by the retail captures, hidden in menu shots) are masked.
Title / Song Select captures must match within <=2 LSB; the Option screenshot
must match <=2 everywhere including the transparency swatch (CfgMesBox).

Skips successfully when the local original captures / pack are unavailable.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

from PIL import Image

from out_paths import out_path, set_archive_root
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
PLAYER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
ORIGINAL_UI = ROOT / "assets" / "ui" / "original"
OUT = ROOT / "out" / "menu_pixel_verify"
SONGS = ROOT / "data" / "songs"


def run_clone(name: str, args: list[str], env: dict[str, str]) -> Path:
    OUT.mkdir(parents=True, exist_ok=True)
    path = OUT / f"{name}.bmp"
    if path.exists():
        path.unlink()
    result = subprocess.run(
        [str(PLAYER), *args], cwd=ROOT, capture_output=True, text=True,
        encoding="utf-8", errors="replace", env=env, timeout=60)
    if result.returncode != 0 or not path.exists():
        raise RuntimeError(
            f"menu shot {name} failed rc={result.returncode}: "
            f"{result.stdout[-500:]} {result.stderr[-500:]}")
    return path


def compare(name: str, original: Path, clone: Path, cursor: tuple[int, int],
            max_lsb: int = 2, option: bool = False) -> bool:
    a = np.asarray(Image.open(original).convert("RGB")).astype(int)
    b = np.asarray(Image.open(clone).convert("RGB")).astype(int)
    if a.shape != b.shape:
        print(f"menu pixel {name}: shape {a.shape} vs {b.shape} -> FAIL")
        return False
    d = np.abs(a - b).max(axis=2)
    cx, cy = cursor
    d[cy - 2:cy + 34, cx - 2:cx + 34] = 0
    if option:
        # PrintWindow border + swatch blend rounding (D-2026-12-20-09).
        d[:, :2] = 0
        d[:, 1278:] = 0
        d[:15, :] = 0
        swatch = d[443:473, 362:501]
        outside = d.copy()
        outside[443:473, 362:501] = 0
        ok = (outside.max() <= max_lsb and swatch.max() <= max_lsb)
        print(f"menu pixel {name}: max={outside.max()} (outside swatch) "
              f"swatch_max={swatch.max()} -> {'OK' if ok else 'FAIL'}")
        return ok
    peak = int(d.max())
    ok = peak <= max_lsb
    print(f"menu pixel {name}: max={peak} tol={max_lsb} -> {'OK' if ok else 'FAIL'}")
    return ok


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", default="",
                        help="fallback snapshot root (default archive/out-archive, "
                             "or SR_OUT_ARCHIVE)")
    args = parser.parse_args()
    if args.archive:
        set_archive_root(args.archive)
    required = [
        ORIGINAL_UI / "ui.json",
        PLAYER,
        out_path("p1_title_neutral.png"),
        out_path("p1_title_hover_option.png"),
        out_path("p1_title_down_option.png"),
        out_path("p1_select_initial.png"),
        out_path("p1_select_back_hover.png"),
        out_path("p1_select_back_down.png"),
        out_path("config_orig2.png"),
        out_path("config_fresh_orig.png"),
    ]
    missing = [str(p) for p in required if not p.exists()]
    if missing:
        print("menu pixel verify: skipped (missing local assets: "
              + ", ".join(missing[:3]) + ")")
        return 0

    fresh_appdata = OUT / "appdata_fresh"
    saved_appdata = OUT / "appdata_saved"
    for directory in (fresh_appdata, saved_appdata):
        if directory.exists():
            import shutil
            shutil.rmtree(directory)
    (saved_appdata / "srplayer").mkdir(parents=True, exist_ok=True)
    # Saved-config reference (config_orig2.png) values from SR.ini.
    (saved_appdata / "srplayer" / "config.json").write_text(
        '{"format":"sr-config/1","audio":{"music_volume":0.7,"sample_volume":1.0},'
        '"input":{"offset_ms":0,"difficulty":"hard"},"ui":{"pack":"original"},'
        '"option":{"bgm_volume":70,"voice_volume":100,"se_volume":100,'
        '"rear_volume":90,"main_volume":100,"key_volume":100,"window_mode":true,'
        '"text_speed":34,"window_transparency":65,"auto_play_wait":1500,'
        '"effect_mode":"normal","show_place_name":false,"auto_adv":true,'
        '"auto_free":false,"word_mode":"high_quality","anime":true}}\n',
        encoding="utf-8")
    env_fresh = os.environ.copy()
    env_fresh["APPDATA"] = str(fresh_appdata)
    env_saved = os.environ.copy()
    env_saved["APPDATA"] = str(saved_appdata)
    common = ["--songs", str(SONGS), "--ui", str(ORIGINAL_UI)]

    specs = [
        ("title_neutral", out_path("p1_title_neutral.png"), (800, 650),
         ["--menu-shot", "title", str(OUT / "title_neutral.bmp"),
          "--menu-mouse", "800", "650"], False, env_fresh),
        ("title_hover", out_path("p1_title_hover_option.png"), (150, 470),
         ["--menu-shot", "title", str(OUT / "title_hover.bmp"),
          "--menu-mouse", "150", "470"], False, env_fresh),
        ("title_down", out_path("p1_title_down_option.png"), (150, 470),
         ["--menu-shot", "title", str(OUT / "title_down.bmp"),
          "--menu-mouse", "150", "470", "--menu-mouse-down"], False, env_fresh),
        ("select_initial", out_path("p1_select_initial.png"), (700, 500),
         ["--menu-shot", "select", str(OUT / "select_initial.bmp"),
          "--menu-song", "SR01", "--menu-mouse", "700", "500",
          ], False, env_fresh),
        ("select_hover", out_path("p1_select_back_hover.png"), (332, 611),
         ["--menu-shot", "select", str(OUT / "select_hover.bmp"),
          "--menu-song", "SR01", "--menu-mouse", "332", "611",
          "--menu-tick", "8"], False, env_fresh),
        ("select_down", out_path("p1_select_back_down.png"), (332, 611),
         ["--menu-shot", "select", str(OUT / "select_down.bmp"),
          "--menu-song", "SR01", "--menu-mouse", "332", "611",
          "--menu-tick", "8", "--menu-mouse-down",
          ], False, env_fresh),
        ("option_fresh", out_path("config_fresh_orig.png"), (150, 470),
         ["--menu-shot", "option", str(OUT / "option_fresh.bmp")], True, env_fresh),
        ("option_saved", out_path("config_orig2.png"), (700, 620),
         ["--menu-shot", "option", str(OUT / "option_saved.bmp")], True, env_saved),
    ]
    ok = True
    for name, original, cursor, args, option, env in specs:
        frames: dict[str, Path] = {}
        for backend in ("sdl", "gl"):
            tag = name if backend == "sdl" else f"{name}_{backend}"
            try:
                run_args = list(args)
                if backend != "sdl":
                    old_bmp = str(OUT / f"{name}.bmp")
                    new_bmp = str(OUT / f"{tag}.bmp")
                    run_args = [new_bmp if a == old_bmp else a for a in run_args]
                frames[backend] = run_clone(
                    tag, [*common, "--renderer", backend, *run_args], env)
            except Exception as exc:
                print(f"menu pixel {tag}: {exc} -> FAIL")
                ok = False
                continue
            if not compare(tag, original, frames[backend], cursor, option=option):
                ok = False
        if "sdl" in frames and "gl" in frames:
            a = np.asarray(Image.open(frames["sdl"]).convert("RGB")).astype(int)
            b = np.asarray(Image.open(frames["gl"]).convert("RGB")).astype(int)
            diff = np.abs(a - b).max(axis=2)
            if option:
                diff[443:473, 362:501] = 0
            peak = int(diff.max())
            cross_ok = peak <= 1
            print(f"menu pixel {name} sdl/gl: max={peak} -> "
                  f"{'OK' if cross_ok else 'FAIL'}")
            ok = ok and cross_ok
    print("menu pixel verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
