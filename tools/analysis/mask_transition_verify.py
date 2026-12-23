#!/usr/bin/env python3
"""Dynamic verification of the Free Play full-screen mask transitions.

Launches one continuous `srplayer` session (menu -> real Reader -> resumed
Song Select) for both SDL and OpenGL backends using the default project-owned
mask resources, a short no-audio Reader run and the `--app-trace` debug hook:

  * entry starts `fade_swirl` from black after entering Reader, advances in
    30Hz mask ticks and ends after 32 ticks;
  * exit starts `fade_windmill` from the captured final Reader closed-curtain
    frame before returning to Song Select, ticks and ends there;
  * the whole run keeps exactly one SDL window (same create/destroy handle)
    and both transitions do not depend on ImGui (`--no-imgui`).

Skips successfully when SDL video is unavailable.
"""

from __future__ import annotations

import ctypes
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PLAYER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
OUT = ROOT / "out" / "mask_transition_verify"
SONGS = ROOT / "data" / "songs"
UI = ROOT / "assets" / "ui" / "default"


def parse_trace(path: Path) -> list[str]:
    if not path.exists():
        return []
    return [line.strip() for line in
            path.read_text(encoding="utf-8", errors="replace").splitlines()
            if line.strip()]


def close_window(pid: int) -> None:
    if sys.platform != "win32":
        return
    try:
        user32 = ctypes.windll.user32
        callback_type = ctypes.WINFUNCTYPE(
            ctypes.c_bool, ctypes.c_void_p, ctypes.c_ssize_t)
        user32.EnumWindows.argtypes = [callback_type, ctypes.c_ssize_t]
        user32.GetWindowThreadProcessId.argtypes = [
            ctypes.c_void_p, ctypes.POINTER(ctypes.c_ulong)]
        user32.IsWindowVisible.argtypes = [ctypes.c_void_p]
        user32.PostMessageW.argtypes = [
            ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_ssize_t]

        def visit(hwnd: ctypes.c_void_p, _lparam: int) -> bool:
            owner = ctypes.c_ulong(0)
            user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
            if owner.value == pid and user32.IsWindowVisible(hwnd):
                user32.PostMessageW(hwnd, 0x0010, 0, 0)  # WM_CLOSE
            return True

        callback = callback_type(visit)
        user32.EnumWindows(callback, 0)
    except Exception:
        pass


def check_transition(lines: list[str], name: str, source: str) -> bool:
    start = f"mask.start {name} {source}"
    if start not in lines:
        print(f"mask transition {name}: missing '{start}' -> FAIL")
        return False
    if lines.count(start) != 1:
        print(f"mask transition {name}: start repeated -> FAIL")
        return False
    if f"mask.end {name}" not in lines:
        print(f"mask transition {name}: missing end -> FAIL")
        return False
    start_i = lines.index(start)
    end_i = lines.index(f"mask.end {name}")
    if end_i <= start_i:
        print(f"mask transition {name}: end before start -> FAIL")
        return False
    ticks: list[int] = []
    for line in lines[start_i + 1:end_i]:
        if line.startswith(f"mask.tick {name} "):
            try:
                ticks.append(int(line.rsplit(" ", 1)[1]))
            except ValueError:
                pass
    increasing = all(b > a for a, b in zip(ticks, ticks[1:]))
    good = (bool(ticks) and ticks[0] == 0 and ticks[-1] >= 28 and
            max(ticks) <= 31 and increasing)
    print(f"mask transition {name}: ticks={len(ticks)} first="
          f"{ticks[0] if ticks else '-'} last={ticks[-1] if ticks else '-'} "
          f"ordered={increasing} -> {'OK' if good else 'FAIL'}")
    return good


def run_backend(backend: str) -> bool:
    appdata = OUT / f"appdata_{backend}"
    if appdata.exists():
        shutil.rmtree(appdata)
    appdata.mkdir(parents=True, exist_ok=True)
    trace = OUT / f"trace_{backend}.txt"
    trace.unlink(missing_ok=True)
    env = os.environ.copy()
    env["APPDATA"] = str(appdata)
    cmd = [
        str(PLAYER),
        "--songs", str(SONGS), "--ui", str(UI),
        "--language", "en", "--renderer", backend, "--no-imgui",
        "--start-song", "DEMO", "--auto-launch",
        "--app-trace", str(trace),
        "--reader-arg", "--auto-free", "--reader-arg", "1",
        "--reader-arg", "--gauge", "--reader-arg", "40",
        "--reader-arg", "--intro", "--reader-arg", "0",
        "--reader-arg", "--time", "--reader-arg", "10.3",
        "--reader-arg", "--no-audio",
        "--reader-arg", "--word", "--reader-arg", "off",
    ]
    proc = subprocess.Popen(cmd, cwd=ROOT, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, encoding="utf-8", errors="replace")
    deadline = time.time() + 14.0
    lines: list[str] = []
    while time.time() < deadline:
        lines = parse_trace(trace)
        if "mask.end fade_windmill" in lines:
            break
        if proc.poll() is not None:
            break
        time.sleep(0.05)
    if "mask.end fade_windmill" in lines:
        # Give the resumed menu one more frame, then close it normally so the
        # shared window's create/destroy pair is recorded in the trace.
        time.sleep(0.15)
        close_window(proc.pid)
    try:
        stdout, _ = proc.communicate(timeout=4.0)
    except subprocess.TimeoutExpired:
        proc.terminate()
        try:
            stdout, _ = proc.communicate(timeout=2.0)
        except subprocess.TimeoutExpired:
            proc.kill()
            stdout, _ = proc.communicate()
    lines = parse_trace(trace)

    if any(tag in (stdout or "") for tag in (
            "SDL_Init failed", "SDL_CreateWindow failed",
            "SDL_CreateRenderer failed")):
        print("mask transition verify: skipped (no SDL video device)")
        return True

    creates = [l for l in lines if l.startswith("window.create ")]
    destroys = [l for l in lines if l.startswith("window.destroy ")]
    create_handle = creates[0].split("handle=")[-1] if len(creates) == 1 else ""
    destroy_ok = (
        len(destroys) == 1 if sys.platform == "win32" else len(destroys) <= 1)
    single_window = (
        len(creates) == 1 and
        f"backend={backend}" in creates[0] and destroy_ok and
        all(l.split("handle=")[-1] == create_handle for l in destroys))
    scenes = [l for l in lines if l.startswith("scene.enter ")]
    scenes_ok = scenes == [
        "scene.enter menu", "scene.enter reader", "scene.enter menu"]
    flow_ok = (
        "flow: state Fade" in (stdout or "") and
        "flow: done, result 0" in (stdout or "") and
        "menu: resumed song=DEMO" in (stdout or ""))
    swirl_ok = check_transition(lines, "fade_swirl", "black")
    wind_ok = check_transition(lines, "fade_windmill", "frame")
    try:
        swirl_i = lines.index("mask.end fade_swirl")
        wind_i = lines.index("mask.start fade_windmill frame")
        order_ok = swirl_i < wind_i
    except ValueError:
        order_ok = False
    menu_resume = [i for i, l in enumerate(lines)
                   if l == "scene.enter menu"][-1:] or [-1]
    wind_start = (lines.index("mask.start fade_windmill frame")
                  if "mask.start fade_windmill frame" in lines else -1)
    wind_menu_ok = 0 <= wind_start < menu_resume[0]
    good = (single_window and scenes_ok and flow_ok and swirl_ok and
            wind_ok and order_ok and wind_menu_ok)
    print(f"mask transition [{backend}]: single_window={single_window} "
          f"scenes={scenes_ok} flow={flow_ok} order={order_ok} "
          f"windmill_before_menu={wind_menu_ok} -> {'OK' if good else 'FAIL'}")
    if not good:
        print("trace:")
        for line in lines:
            print(" ", line)
        print("stdout tail:")
        for line in (stdout or "").splitlines()[-12:]:
            print(" ", line)
    return good


def main() -> int:
    if not PLAYER.exists():
        print("mask transition verify: skipped (missing srplayer)")
        return 0
    OUT.mkdir(parents=True, exist_ok=True)
    ok = True
    for backend in ("sdl", "gl"):
        if not run_backend(backend):
            ok = False
    print("mask transition verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
