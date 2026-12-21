#!/usr/bin/env python3
"""Verify the game runs without ImGui and ImGui stays optional.

Checks:
  * `--no-imgui` menu shots/interactions (SDL + GL) have no `imgui.init` trace,
    keep single-window behavior and still support single-click/EXIT->Title;
  * Reader screenshots with `--no-imgui` (SDL/GL) render and match <=1 LSB;
  * CLI training controls (`--play`, `--loop-a/b`, `--max-loops`, `--no-audio`)
    complete an interactive training loop with no ImGui;
  * the same interactive loop WITHOUT `--no-imgui` still initializes ImGui.

Skips when SDL video is unavailable.
"""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

from PIL import Image
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
PLAYER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
OUT = ROOT / "out" / "no_imgui_verify"
SONGS = ROOT / "data" / "songs"
DEFAULT_UI = ROOT / "assets" / "ui" / "default"
ORIGINAL_UI = ROOT / "assets" / "ui" / "original"
DEMO = SONGS / "demo"


def run(args: list[str], env: dict[str, str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(PLAYER), *args], cwd=ROOT, env=env, capture_output=True,
        text=True, encoding="utf-8", errors="replace", timeout=90)


def video_unavailable(result: subprocess.CompletedProcess[str]) -> bool:
    text = result.stdout + "\n" + result.stderr
    return any(tag in text for tag in (
        "SDL_Init failed", "SDL_CreateWindow failed",
        "SDL_CreateRenderer failed"))


def report(name: str, good: bool, detail: str = "") -> bool:
    print(f"no-imgui {name}: {detail + ' -> ' if detail else ''}"
          f"{'OK' if good else 'FAIL'}")
    return good


def main() -> int:
    if not PLAYER.exists():
        print("no-imgui verify: skipped (missing srplayer)")
        return 0
    OUT.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    appdata = OUT / "appdata"
    appdata.mkdir(parents=True, exist_ok=True)
    env["APPDATA"] = str(appdata)
    ok = True

    # 1. Menu shots/interactions with --no-imgui, both backends.
    menu_cases = [
        ("title_neutral", ["--menu-shot", "title", "{bmp}", "--menu-mouse", "800", "650"],
         False),
        ("select_initial", ["--menu-shot", "select", "{bmp}", "--menu-song", "DEMO",
                            "--menu-mouse", "700", "500"], False),
        ("option_fresh", ["--menu-shot", "option", "{bmp}", "--menu-mouse", "150", "470"],
         False),
        ("click_free", ["--menu-shot", "title", "{bmp}", "--menu-mouse", "200", "310",
                        "--menu-click"], True),
        ("select_exit", ["--menu-shot", "select", "{bmp}", "--menu-song", "DEMO",
                         "--menu-mouse", "1070", "690", "--menu-click"], True),
    ]
    for backend in ("sdl", "gl"):
        for name, case_args, clicking in menu_cases:
            bmp = OUT / f"{backend}_{name}.bmp"
            trace = OUT / f"{backend}_{name}.trace"
            for path in (bmp, trace):
                if path.exists():
                    path.unlink()
            resolved = [a.format(bmp=str(bmp)) for a in case_args]
            result = run(["--songs", str(SONGS), "--ui", str(DEFAULT_UI),
                          "--language", "en", "--renderer", backend, "--no-imgui",
                          "--app-trace", str(trace), *resolved], env)
            if video_unavailable(result):
                print("no-imgui verify: skipped (no SDL video device)")
                return 0
            lines = trace.read_text(encoding="utf-8").splitlines() if trace.exists() else []
            modes = [line.split(" ", 1)[1] for line in lines
                     if line.startswith("menu.mode ")]
            expected_modes = (["title", "select"] if name == "click_free" else
                              ["select", "title"] if name == "select_exit" else None)
            good = (
                result.returncode == 0 and bmp.exists() and
                Image.open(bmp).size == (1280, 720) and
                "imgui.init" not in "\n".join(lines) and
                sum(1 for l in lines if l.startswith("window.create ")) == 1 and
                sum(1 for l in lines if l.startswith("window.destroy ")) == 1 and
                (expected_modes is None or modes == expected_modes))
            ok = report(f"menu_{name}[{backend}]", good,
                        f"rc={result.returncode} modes={modes}") and ok

    # 1b. Cross-platform stb_truetype fallback path (also compiled on Windows
    #     for non-Windows parity); force it through SR_TEXT_RENDERER=stb.
    stb_bmp = OUT / "select_stb.bmp"
    if stb_bmp.exists():
        stb_bmp.unlink()
    stb_env = env.copy()
    stb_env["SR_TEXT_RENDERER"] = "stb"
    result = run([
        "--songs", str(SONGS), "--ui", str(DEFAULT_UI), "--language", "en",
        "--renderer", "sdl", "--no-imgui", "--menu-song", "DEMO",
        "--menu-mouse", "700", "500", "--menu-shot", "select", str(stb_bmp),
    ], stb_env)
    stb_ok = False
    if result.returncode == 0 and stb_bmp.exists():
        pixels = np.asarray(Image.open(stb_bmp).convert("RGB")).astype(int)
        # Text inside the otherwise flat placeholder song card must have
        # dark glyph pixels (proves the stb rasterizer produced coverage).
        inner = pixels[150:250, 500:780]
        dark = int(((inner[:, :, 0] < 150) & (inner[:, :, 1] < 150)).sum())
        stb_ok = dark > 50
    ok = report("text_stb_fallback", stb_ok, f"rc={result.returncode}") and ok

    # 2. Reader screenshots with --no-imgui, SDL/GL parity.
    shots: dict[str, np.ndarray] = {}
    for backend in ("sdl", "gl"):
        bmp = OUT / f"reader_{backend}.bmp"
        trace = OUT / f"reader_{backend}.trace"
        for path in (bmp, trace):
            if path.exists():
                path.unlink()
        result = run([
            "--song", str(DEMO), "--ui", str(DEFAULT_UI), "--renderer", backend,
            "--no-imgui", "--no-audio", "--time", "2", "--word", "normal",
            "--screenshot", str(bmp), "--app-trace", str(trace),
        ], env)
        if video_unavailable(result):
            print("no-imgui verify: skipped (no SDL video device)")
            return 0
        lines = trace.read_text(encoding="utf-8").splitlines() if trace.exists() else []
        good = (result.returncode == 0 and bmp.exists() and
                Image.open(bmp).size == (1280, 720) and
                "imgui.init" not in "\n".join(lines))
        ok = report(f"reader_screenshot[{backend}]", good,
                    f"rc={result.returncode} imgui.init={'imgui.init' in lines}") and ok
        if bmp.exists():
            shots[backend] = np.asarray(Image.open(bmp).convert("RGB")).astype(int)
    if set(shots) == {"sdl", "gl"}:
        diff = np.abs(shots["sdl"] - shots["gl"]).max(axis=2)
        peak = int(diff.max())
        ok = report("reader_screenshot_sdl_gl", peak <= 1, f"max={peak}") and ok

    # 3. Interactive training loop via CLI args, without and with ImGui.
    for backend in ("sdl", "gl"):
        for no_imgui in (True, False):
            tag = f"loop_{backend}_{'noimgui' if no_imgui else 'imgui'}"
            trace = OUT / f"{tag}.trace"
            if trace.exists():
                trace.unlink()
            args = [
                "--song", str(DEMO), "--ui", str(DEFAULT_UI),
                "--renderer", backend, "--no-audio", "--play",
                "--loop-a", "0", "--loop-b", "0.1", "--max-loops", "1",
                "--time", "0", "--app-trace", str(trace),
            ]
            if no_imgui:
                args.append("--no-imgui")
            result = run(args, env)
            if video_unavailable(result):
                print("no-imgui verify: skipped (no SDL video device)")
                return 0
            lines = trace.read_text(encoding="utf-8").splitlines() if trace.exists() else []
            has_imgui = any(line.startswith("imgui.init ") for line in lines)
            good = (
                result.returncode == 0 and
                "trainer.loop,1,0,0.1" in result.stdout and
                "trainer: loops=1" in result.stdout and
                has_imgui == (not no_imgui))
            ok = report(tag, good,
                        f"rc={result.returncode} imgui.init={has_imgui}") and ok

    # 4. Continuous app fixture lifecycle with --no-imgui.
    fixture = ROOT / "out" / "trainer_selftest" / "fixture" / "frames.csv"
    if fixture.exists():
        for backend in ("sdl", "gl"):
            trace = OUT / f"continuous_{backend}.trace"
            if trace.exists():
                trace.unlink()
            result = run([
                "--select", "--start-song", "DEMO", "--songs", str(SONGS),
                "--ui", str(DEFAULT_UI), "--language", "en",
                "--renderer", backend, "--no-imgui", "--auto-launch",
                "--menu-auto-quit", "--app-trace", str(trace),
                "--reader-arg", "--fixture", "--reader-arg", str(fixture),
                "--reader-arg", "--loop-a", "--reader-arg", "0",
                "--reader-arg", "--loop-b", "--reader-arg", "0.1",
                "--reader-arg", "--max-loops", "--reader-arg", "1",
            ], env)
            lines = trace.read_text(encoding="utf-8").splitlines() if trace.exists() else []
            scenes = [l for l in lines if l.startswith("scene.enter ")]
            good = (
                result.returncode == 0 and
                "imgui.init" not in "\n".join(lines) and
                scenes == ["scene.enter menu", "scene.enter reader", "scene.enter menu"] and
                sum(1 for l in lines if l.startswith("window.create ")) == 1 and
                sum(1 for l in lines if l.startswith("window.destroy ")) == 1)
            ok = report(f"continuous_fixture[{backend}]", good,
                        f"rc={result.returncode} scenes={len(scenes)}") and ok

    print("no-imgui verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
