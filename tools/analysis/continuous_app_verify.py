#!/usr/bin/env python3
"""Continuous single-window application regression (SDL and OpenGL backends).

Uses the `--app-trace` debug hook to prove that an interactive `srplayer`
session creates exactly one SDL window for menu -> reader -> menu:

  * fixture reader lifecycle (menu window persists while headless reader runs);
  * render lifecycle (menu -> real Reader screenshot frame -> resumed menu
    screenshot) with SDL/GL screenshots matching within <=1 LSB;
  * one-shot headless `--play --reader-arg --fixture` still creates no window;
  * single-click menu activation, cursor hiding/restoration and Song Select
    EXIT returning to Title (instead of quitting).

Skips successfully when SDL video is unavailable.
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
OUT = ROOT / "out" / "continuous_app_verify"
FIXTURE = OUT / "fixture" / "frames.csv"
SONGS = ROOT / "data" / "songs"
UI = ROOT / "assets" / "ui" / "default"


def make_fixture() -> None:
    FIXTURE.parent.mkdir(parents=True, exist_ok=True)
    with FIXTURE.open("w", encoding="utf-8", newline="") as out:
        out.write("index,audio,delta,state\n")
        ticks_per_frame = 88200 // 60
        for i in range(120):
            out.write(f"{i},{i * ticks_per_frame},1,3\n")


def run(args: list[str], env: dict[str, str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(PLAYER), *args], cwd=ROOT, env=env, capture_output=True,
        text=True, encoding="utf-8", errors="replace", timeout=60)


def video_unavailable(result: subprocess.CompletedProcess[str]) -> bool:
    text = result.stdout + "\n" + result.stderr
    return any(tag in text for tag in (
        "SDL_Init failed", "SDL_CreateWindow failed", "SDL_CreateRenderer failed"))


def parse_trace(path: Path) -> list[str]:
    if not path.exists():
        return []
    return [line.strip() for line in path.read_text(encoding="utf-8").splitlines()
            if line.strip()]


def check_single_window(trace: list[str], backend: str) -> bool:
    creates = [line for line in trace if line.startswith("window.create ")]
    destroys = [line for line in trace if line.startswith("window.destroy ")]
    if len(creates) != 1 or len(destroys) != 1:
        return False
    if f"backend={backend}" not in creates[0]:
        return False
    create_handle = creates[0].split("handle=")[-1]
    destroy_handle = destroys[0].split("handle=")[-1]
    return create_handle == destroy_handle


def main() -> int:
    if not PLAYER.exists():
        print("continuous app verify: skipped (missing srplayer)")
        return 0
    OUT.mkdir(parents=True, exist_ok=True)
    make_fixture()
    base_env = os.environ.copy()
    appdata = OUT / "appdata"
    appdata.mkdir(parents=True, exist_ok=True)
    (appdata / "srplayer").mkdir(parents=True, exist_ok=True)
    (appdata / "srplayer" / "config.json").unlink(missing_ok=True)
    base_env["APPDATA"] = str(appdata)
    ok = True

    def report(name: str, good: bool, detail: str = "") -> None:
        nonlocal ok
        print(f"continuous app {name}: {detail + ' -> ' if detail else ''}"
              f"{'OK' if good else 'FAIL'}")
        ok = ok and good

    common_headless = [
        "--reader-arg", "--fixture", "--reader-arg", str(FIXTURE),
        "--reader-arg", "--word", "--reader-arg", "off",
        "--reader-arg", "--auto-free", "--reader-arg", "1",
        "--reader-arg", "--loop-a", "--reader-arg", "0.5",
        "--reader-arg", "--loop-b", "--reader-arg", "1.1",
        "--reader-arg", "--max-loops", "--reader-arg", "1",
    ]

    # One-shot headless play must not create a window.
    trace_headless = OUT / "trace_headless.txt"
    if trace_headless.exists():
        trace_headless.unlink()
    result = run([
        "--play", "DEMO", "--songs", str(SONGS), "--ui", str(UI),
        "--language", "en", "--app-trace", str(trace_headless),
        *common_headless,
    ], base_env)
    headless_trace = parse_trace(trace_headless)
    report("headless_no_window",
           result.returncode == 0 and not any(
               line.startswith("window.create ") for line in headless_trace),
           f"rc={result.returncode} trace_lines={len(headless_trace)}")

    render_pixels: dict[str, dict[str, np.ndarray]] = {"reader": {}, "resume": {}}
    for backend in ("sdl", "gl"):
        # 1. Menu -> headless fixture reader -> resumed menu: one window.
        trace_fixture = OUT / f"trace_fixture_{backend}.txt"
        if trace_fixture.exists():
            trace_fixture.unlink()
        result = run([
            "--select", "--start-song", "DEMO", "--songs", str(SONGS),
            "--ui", str(UI), "--language", "en", "--renderer", backend,
            "--auto-launch", "--menu-auto-quit",
            "--app-trace", str(trace_fixture), *common_headless,
        ], base_env)
        if video_unavailable(result):
            print("continuous app verify: skipped (no SDL video device)")
            return 0
        fixture_trace = parse_trace(trace_fixture)
        scenes = [line for line in fixture_trace if line.startswith("scene.enter ")]
        fixture_ok = (
            result.returncode == 0 and
            check_single_window(fixture_trace, backend) and
            scenes == ["scene.enter menu", "scene.enter reader", "scene.enter menu"] and
            "renderer: headless fixture" in result.stdout and
            "menu: resumed song=DEMO difficulty=normal status=trainer exited: 0"
            in result.stdout)
        report(f"fixture_lifecycle[{backend}]", fixture_ok,
               f"rc={result.returncode} windows={sum(1 for l in fixture_trace if l.startswith('window.create '))}")

        # 2. Menu -> rendered Reader frame -> resumed menu screenshot.
        trace_render = OUT / f"trace_render_{backend}.txt"
        if trace_render.exists():
            trace_render.unlink()
        reader_bmp = OUT / f"reader_{backend}.bmp"
        resume_bmp = OUT / f"resume_{backend}.bmp"
        for path in (reader_bmp, resume_bmp):
            if path.exists():
                path.unlink()
        result = run([
            "--select", "--start-song", "DEMO", "--songs", str(SONGS),
            "--ui", str(UI), "--language", "en", "--renderer", backend,
            "--auto-launch", "--menu-shot", "select", str(resume_bmp),
            "--app-trace", str(trace_render),
            "--reader-arg", "--screenshot", "--reader-arg", str(reader_bmp),
            "--reader-arg", "--time", "--reader-arg", "2",
            "--reader-arg", "--word", "--reader-arg", "off",
            "--reader-arg", "--no-audio",
        ], base_env)
        if video_unavailable(result):
            print("continuous app verify: skipped (no SDL video device)")
            return 0
        render_trace = parse_trace(trace_render)
        scenes = [line for line in render_trace if line.startswith("scene.enter ")]
        screenshots_ok = False
        if reader_bmp.exists() and resume_bmp.exists():
            reader_img = Image.open(reader_bmp)
            resume_img = Image.open(resume_bmp)
            screenshots_ok = (reader_img.size == (1280, 720) and
                              resume_img.size == (1280, 720))
            if screenshots_ok:
                render_pixels["reader"][backend] = np.asarray(
                    reader_img.convert("RGB")).astype(int)
                render_pixels["resume"][backend] = np.asarray(
                    resume_img.convert("RGB")).astype(int)
        cursor_zero = render_trace.index("cursor.visible=0")
        cursor_one = render_trace.index("cursor.visible=1")
        cursor_restored = len(render_trace) - 1 - render_trace[::-1].index("cursor.visible=0")
        reader_scene_idx = render_trace.index("scene.enter reader")
        menu_scene_idx = len(render_trace) - 1 - render_trace[::-1].index("scene.enter menu")
        cursor_ok = cursor_zero < cursor_one < reader_scene_idx < menu_scene_idx < cursor_restored
        render_ok = (
            result.returncode == 0 and
            check_single_window(render_trace, backend) and
            scenes == ["scene.enter menu", "scene.enter reader", "scene.enter menu"] and
            screenshots_ok and cursor_ok)
        report(f"render_lifecycle[{backend}]", render_ok,
               f"rc={result.returncode} screenshots={screenshots_ok} cursor={cursor_ok}")

        # 3. Single-click menu activation, cursor hidden, EXIT -> Title.
        click_cases = [
            ("title_free", "title", ("200", "310"), ["--menu-mouse", "200", "310"],
             ["title", "select"]),
            ("title_option", "title", ("200", "460"), ["--menu-mouse", "200", "460"],
             ["title", "option"]),
            ("select_exit", "select", ("1070", "690"),
             ["--menu-song", "DEMO", "--menu-mouse", "1070", "690"],
             ["select", "title"]),
        ]
        click_ok = True
        click_details: list[str] = []
        for name, screen, _mouse, extra, wanted_modes in click_cases:
            click_bmp = OUT / f"click_{backend}_{name}.bmp"
            click_trace = OUT / f"trace_click_{backend}_{name}.txt"
            for path in (click_bmp, click_trace):
                if path.exists():
                    path.unlink()
            result = run([
                "--songs", str(SONGS), "--ui", str(UI), "--language", "en",
                "--renderer", backend, "--menu-shot", screen, str(click_bmp),
                "--menu-click", "--app-trace", str(click_trace), *extra,
            ], base_env)
            lines = parse_trace(click_trace)
            modes = [line.split(" ", 1)[1] for line in lines if line.startswith("menu.mode ")]
            cursor_hidden = "cursor.visible=0" in lines
            case_ok = (result.returncode == 0 and click_bmp.exists() and
                       modes == wanted_modes and cursor_hidden and
                       check_single_window(lines, backend))
            click_ok = click_ok and case_ok
            click_details.append(f"{name}={'OK' if case_ok else 'FAIL'}")
        report(f"single_click_and_exit[{backend}]", click_ok,
               ", ".join(click_details))

    for kind in ("reader", "resume"):
        if set(render_pixels[kind]) == {"sdl", "gl"}:
            diff = np.abs(render_pixels[kind]["sdl"] -
                          render_pixels[kind]["gl"]).max(axis=2)
            peak = int(diff.max())
            report(f"{kind}_sdl_gl", peak <= 1, f"max={peak}")

    print("continuous app verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
