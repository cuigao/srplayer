#!/usr/bin/env python3
"""Verify upscaled/fullscreen presentation uses smooth bilinear scaling.

Old SDL backend kept nearest-neighbour texture sampling while
SDL_RenderSetLogicalSize stretched the 1280x720 scene to the desktop, so
1080p fullscreen (1.5x) showed chunky 1/2-pixel blocks. This regression:

  1. captures Reader frames at 1280x720 and at 1600x900 (--window-size) on
     SDL and OpenGL;
  2. requires the scaled trace to report `filter=linear` (and `nearest` at 1:1);
  3. requires SDL/OpenGL scaled output to agree within <=1 LSB;
  4. requires the scaled frame to be closer to a bilinear upscale than to a
     nearest-neighbour upscale of the 1280x720 reference;
  5. drives the real persisted `window_mode=false` fullscreen path through
     `--menu-auto-quit` and checks the trace output size/filter.

Skips successfully when SDL video is unavailable or the desktop is exactly
1280x720 (no magnification).
"""

from __future__ import annotations

import ctypes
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
DEMO = SONGS / "demo"
OUT = ROOT / "out" / "fullscreen_scale_verify"

VIDEO_ERRORS = (
    "SDL_Init failed", "SDL_CreateWindow failed",
    "SDL_CreateRenderer failed",
)


def run(args: list[str], env: dict[str, str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(PLAYER), *args], cwd=ROOT, env=env, capture_output=True,
        text=True, encoding="utf-8", errors="replace", timeout=60)


def video_unavailable(result: subprocess.CompletedProcess[str]) -> bool:
    text = result.stdout + "\n" + result.stderr
    return any(tag in text for tag in VIDEO_ERRORS)


def load_rgb(path: Path) -> np.ndarray:
    return np.asarray(Image.open(path).convert("RGB")).astype(float)


def screen_size() -> tuple[int, int] | None:
    try:
        user32 = ctypes.windll.user32
        user32.SetProcessDPIAware()
        return int(user32.GetSystemMetrics(0)), int(user32.GetSystemMetrics(1))
    except Exception:
        return None


def write_config(appdata: Path, windowed: bool) -> None:
    cfg_dir = appdata / "srplayer"
    cfg_dir.mkdir(parents=True, exist_ok=True)
    window_mode = "true" if windowed else "false"
    (cfg_dir / "config.json").write_text(
        '{"format":"sr-config/1","audio":{"music_volume":0.7,'
        '"sample_volume":1.0},"input":{"offset_ms":0,"difficulty":"hard"},'
        '"ui":{"pack":"default"},"option":{"bgm_volume":70,'
        '"voice_volume":100,"se_volume":100,"rear_volume":90,'
        '"main_volume":100,"key_volume":100,'
        f'"window_mode":{window_mode},'
        '"text_speed":65,"window_transparency":65,"auto_play_wait":1500,'
        '"effect_mode":"normal","show_place_name":false,"auto_adv":true,'
        '"auto_free":false,"word_mode":"normal","anime":true}}\n',
        encoding="utf-8")


def trace_lines(path: Path) -> list[str]:
    if not path.exists():
        return []
    return path.read_text(encoding="utf-8").splitlines()


def main() -> int:
    if not PLAYER.exists() or not DEFAULT_UI.joinpath("ui.json").exists():
        print("fullscreen scale verify: skipped (missing player/default UI)")
        return 0
    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)
    appdata = OUT / "appdata"
    appdata.mkdir()
    env = os.environ.copy()
    env["APPDATA"] = str(appdata)
    ok = True

    scaled: dict[str, np.ndarray] = {}
    reference: dict[str, np.ndarray] = {}
    for backend in ("sdl", "gl"):
        for label, size_args in (("1280", []), ("1600", ["--window-size", "1600x900"])):
            bmp = OUT / f"reader_{backend}_{label}.bmp"
            trace = OUT / f"reader_{backend}_{label}.trace"
            result = run([
                "--song", str(DEMO), "--ui", str(DEFAULT_UI),
                "--language", "zh", "--renderer", backend, "--no-imgui",
                "--time", "2", "--word", "hq", "--screenshot", str(bmp),
                "--app-trace", str(trace), *size_args,
            ], env)
            if video_unavailable(result):
                print("fullscreen scale verify: skipped (no SDL video device)")
                return 0
            lines = trace_lines(trace)
            if label == "1280":
                expected_size = (1280, 720)
                expected_scale = "window.scale output=1280x720 filter=nearest"
            else:
                expected_size = (1600, 900)
                expected_scale = "window.scale output=1600x900 filter=linear"
            good = (
                result.returncode == 0 and bmp.exists() and
                Image.open(bmp).size == expected_size and
                any(line.startswith(expected_scale) for line in lines)
            )
            print(f"fullscreen {backend} {label}: rc={result.returncode} "
                  f"size={Image.open(bmp).size if bmp.exists() else None} "
                  f"trace={expected_scale} -> {'OK' if good else 'FAIL'}")
            if not good:
                print((result.stdout + result.stderr)[-800:])
                ok = False
                continue
            pixels = load_rgb(bmp)
            if label == "1280":
                reference[backend] = pixels
            else:
                scaled[backend] = pixels

    if "sdl" in scaled and "gl" in scaled:
        diff = np.abs(scaled["sdl"] - scaled["gl"]).max(axis=2)
        peak = float(diff.max())
        gt1 = int((diff > 1).sum())
        good = peak <= 1 and gt1 == 0
        print(f"fullscreen scaled sdl/gl parity: max={peak:g} gt1={gt1} -> "
              f"{'OK' if good else 'FAIL'}")
        ok = ok and good
    else:
        ok = False

    # Optional GL post-scale filters. Each must apply its own shader, emit the
    # selection trace, and differ from the default direct-bilinear frame.
    gl_default = scaled.get("gl")
    for name in ("sharp", "fsr1", "bicubic"):
        bmp = OUT / f"reader_gl_{name}.bmp"
        trace = OUT / f"reader_gl_{name}.trace"
        result = run([
            "--song", str(DEMO), "--ui", str(DEFAULT_UI),
            "--language", "zh", "--renderer", "gl", "--no-imgui",
            "--time", "2", "--word", "hq", "--screenshot", str(bmp),
            "--app-trace", str(trace), "--window-size", "1600x900",
            "--scale-filter", name,
        ], env)
        lines = trace_lines(trace)
        good = (
            result.returncode == 0 and bmp.exists() and
            Image.open(bmp).size == (1600, 900) and
            any(line.startswith(f"window.scale.filter {name}") for line in lines)
        )
        delta_text = "n/a"
        if good and gl_default is not None:
            arr = load_rgb(bmp)
            delta = float(np.abs(arr - gl_default).mean())
            delta_text = f"{delta:.3f}"
            good = delta > 0.05
        elif good:
            good = False
        print(f"fullscreen gl filter {name}: rc={result.returncode} "
              f"size={Image.open(bmp).size if bmp.exists() else None} "
              f"diff_from_default={delta_text} -> {'OK' if good else 'FAIL'}")
        if not good:
            print((result.stdout + result.stderr)[-600:])
        ok = ok and good

    if "sdl" in scaled and "sdl" in reference:
        src = Image.fromarray(reference["sdl"].astype(np.uint8), "RGB")
        scaled_arr = scaled["sdl"]
        metrics: dict[str, tuple[float, int]] = {}
        for name, filt in (("bilinear", Image.BILINEAR), ("nearest", Image.NEAREST)):
            ref = np.asarray(src.resize((1600, 900), filt)).astype(float)
            delta = np.abs(scaled_arr - ref).max(axis=2)
            metrics[name] = (float(delta.mean()), int((delta > 8).sum()))
        bil_mean, bil_gt8 = metrics["bilinear"]
        near_mean, near_gt8 = metrics["nearest"]
        good = (
            bil_mean <= near_mean * 0.75 and
            bil_gt8 <= max(int(near_gt8 * 0.75), 1)
        )
        print(f"fullscreen upscale filter check: "
              f"bilinear mean={bil_mean:.3f} gt8={bil_gt8} vs "
              f"nearest mean={near_mean:.3f} gt8={near_gt8} -> "
              f"{'OK' if good else 'FAIL'}")
        ok = ok and good
    else:
        ok = False

    size = screen_size()
    if size is not None:
        width, height = size
        if width == 1280 and height == 720:
            print("fullscreen desktop check: skipped (desktop is 1280x720)")
        else:
            write_config(appdata, windowed=False)
            trace = OUT / "desktop_fullscreen.trace"
            result = run([
                "--songs", str(SONGS), "--ui", str(DEFAULT_UI),
                "--language", "zh", "--no-imgui", "--menu-auto-quit",
                "--app-trace", str(trace),
            ], env)
            if video_unavailable(result):
                print("fullscreen desktop check: skipped (no SDL video device)")
                return 0 if ok else 1
            lines = trace_lines(trace)
            expected = f"window.scale output={width}x{height} filter=linear"
            good = (
                result.returncode == 0 and
                any(line.startswith("window.mode fullscreen") for line in lines) and
                any(line.startswith(expected) for line in lines)
            )
            print(f"fullscreen desktop toggle: rc={result.returncode} "
                  f"expected='{expected}' -> {'OK' if good else 'FAIL'}")
            if not good:
                print("\n".join(lines[-12:]))
            ok = ok and good
    else:
        print("fullscreen desktop check: skipped (no Windows desktop metrics)")

    print("fullscreen scale verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
