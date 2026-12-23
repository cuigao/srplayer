#!/usr/bin/env python3
"""Dynamic verification of Free Play menu loading/fade transitions.

Drives the clone interactively through the deterministic menu hooks
(`--menu-mouse` + `--menu-click`) on SDL and OpenGL:

  * Title -> Free Play Song Select: 32-tick Now Loading crossfade, 4 black
    ticks, 32-tick Windmill reveal of Song Select;
  * Song Select EXIT -> Title: 16-tick crossfade, 3 black ticks, fast
    16-tick Windmill reveal of Title;
  * Song Select PLAY -> Reader: 32-tick crossfade, black loading hold,
    Reader Swirl from black, then Reader exit Windmill back to Song Select.

All three paths must stay in the single shared SDL window and work with
`--no-imgui`. Skips successfully when no SDL video device is available.
"""

from __future__ import annotations

import ctypes
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PLAYER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
OUT = ROOT / "out" / "menu_transition_verify"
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

        def visit(hwnd, _lparam) -> bool:
            owner = ctypes.c_ulong(0)
            user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
            if owner.value == pid and user32.IsWindowVisible(hwnd):
                user32.PostMessageW(hwnd, 0x0010, 0, 0)  # WM_CLOSE
            return True

        callback = callback_type(visit)
        user32.EnumWindows(callback, 0)
    except Exception:
        pass


def find_window(pid: int) -> int:
    if sys.platform != "win32":
        return 0
    try:
        user32 = ctypes.windll.user32
        callback_type = ctypes.WINFUNCTYPE(
            ctypes.c_bool, ctypes.c_void_p, ctypes.c_ssize_t)
        user32.EnumWindows.argtypes = [callback_type, ctypes.c_ssize_t]
        user32.GetWindowThreadProcessId.argtypes = [
            ctypes.c_void_p, ctypes.POINTER(ctypes.c_ulong)]
        user32.IsWindowVisible.argtypes = [ctypes.c_void_p]
        found: list[int] = []

        def visit(hwnd, _lparam) -> bool:
            owner = ctypes.c_ulong(0)
            user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
            if owner.value == pid and user32.IsWindowVisible(hwnd):
                found.append(int(hwnd))
            return True

        callback = callback_type(visit)
        user32.EnumWindows(callback, 0)
        return found[0] if found else 0
    except Exception:
        return 0


def post_left_button(hwnd: int, down: bool) -> None:
    user32 = ctypes.windll.user32
    user32.PostMessageW.argtypes = [
        ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_ssize_t]
    lparam = (329 << 16) | 226
    user32.PostMessageW(ctypes.c_void_p(hwnd), 0x0201 if down else 0x0202,
                        1 if down else 0, lparam)


def run_case(name: str, backend: str, args: list[str],
             trace: Path, ready, timeout: float) -> tuple[bool, list[str], str]:
    if trace.exists():
        trace.unlink()
    appdata = OUT / f"appdata_{name}_{backend}"
    if appdata.exists():
        shutil.rmtree(appdata)
    appdata.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env["APPDATA"] = str(appdata)
    cmd = [
        str(PLAYER), "--songs", str(SONGS), "--ui", str(UI),
        "--language", "en", "--renderer", backend, "--no-imgui",
        "--app-trace", str(trace), *args,
    ]
    proc = subprocess.Popen(cmd, cwd=ROOT, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, encoding="utf-8", errors="replace")
    deadline = time.time() + timeout
    lines: list[str] = []
    while time.time() < deadline:
        lines = parse_trace(trace)
        if ready(lines):
            break
        if proc.poll() is not None:
            break
        time.sleep(0.04)
    time.sleep(0.12)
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
        return None, lines, stdout or ""
    return True, lines, stdout or ""


def mask_ticks(lines: list[str], name: str) -> list[int]:
    result: list[int] = []
    for line in lines:
        prefix = f"mask.tick {name} "
        if line.startswith(prefix):
            try:
                result.append(int(line[len(prefix):]))
            except ValueError:
                pass
    return result


def check_ordered(lines: list[str], needles: list[str], detail: list[str]) -> bool:
    start = 0
    for needle in needles:
        try:
            idx = lines.index(needle, start)
        except ValueError:
            detail.append(f"missing/out-of-order: {needle}")
            return False
        start = idx + 1
    return True


def check_single_window(lines: list[str], backend: str, detail: list[str]) -> bool:
    creates = [l for l in lines if l.startswith("window.create ")]
    destroys = [l for l in lines if l.startswith("window.destroy ")]
    if len(creates) != 1 or f"backend={backend}" not in creates[0]:
        detail.append(f"window.create count/backend={len(creates)}")
        return False
    if sys.platform == "win32" and len(destroys) != 1:
        detail.append(f"window.destroy count={len(destroys)}")
        return False
    ch = creates[0].split("handle=")[-1]
    return all(d.split("handle=")[-1] == ch for d in destroys)


def verify_title_to_select(backend: str) -> bool:
    name = f"title_to_select_{backend}"
    trace = OUT / f"{name}.trace"
    ok, lines, stdout = run_case(
        "title_to_select", backend,
        ["--menu-mouse", "226", "329", "--menu-click"], trace,
        lambda ls: "loading.end title_to_select" in ls, 10.0)
    if ok is None:
        print("menu transition verify: skipped (no SDL video device)")
        return True
    detail: list[str] = []
    if not check_single_window(lines, backend, detail):
        ok = False
    if not check_ordered(lines, [
        "loading.start title_to_select fade=32 black=4 reveal=32",
        "loading.phase title_to_select black",
        "mask.start fade_windmill black",
        "loading.phase title_to_select reveal",
        "mask.end fade_windmill",
        "loading.end title_to_select",
    ], detail):
        ok = False
    ticks = mask_ticks(lines, "fade_windmill")
    tick_ok = (len(ticks) >= 24 and ticks[0] <= 1 and ticks[-1] >= 29 and
               all(b >= a for a, b in zip(ticks, ticks[1:])) and max(ticks) <= 31)
    if not tick_ok:
        detail.append(f"mask ticks {ticks[:4]}..{ticks[-3:]}")
    load_ticks = [int(l.split()[-1]) for l in lines
                  if l.startswith("loading.tick title_to_select ")]
    if not load_ticks or max(load_ticks) < 32:
        detail.append(f"loading ticks max={max(load_ticks) if load_ticks else '-'}")
    if "menu.mode select" not in lines:
        detail.append("menu.mode select missing")
    if "launch:" in (stdout or ""):
        detail.append("unexpected Reader launch")
    good = ok and tick_ok and not detail
    print(f"menu transition title_to_select[{backend}]: "
          f"{'OK' if good else 'FAIL'}" + (f" ({'; '.join(detail)})" if detail else ""))
    return good


def verify_title_press_hold(backend: str) -> bool:
    """Real SDL mouse events: down holds green (no action), release acts."""
    if sys.platform != "win32":
        print(f"menu transition title_press_hold[{backend}]: skipped (non-Win32)")
        return True
    trace = OUT / f"title_press_hold_{backend}.trace"
    if trace.exists():
        trace.unlink()
    appdata = OUT / f"appdata_title_press_hold_{backend}"
    if appdata.exists():
        shutil.rmtree(appdata)
    appdata.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env["APPDATA"] = str(appdata)
    cmd = [
        str(PLAYER), "--songs", str(SONGS), "--ui", str(UI),
        "--language", "en", "--renderer", backend, "--no-imgui",
        "--menu-mouse", "226", "329", "--app-trace", str(trace),
    ]
    proc = subprocess.Popen(cmd, cwd=ROOT, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, encoding="utf-8", errors="replace")
    detail: list[str] = []
    ok = True
    try:
        deadline = time.time() + 6.0
        hwnd = 0
        while time.time() < deadline:
            lines = parse_trace(trace)
            if "menu.mode title" in lines:
                hwnd = find_window(proc.pid)
                if hwnd:
                    break
            if proc.poll() is not None:
                break
            time.sleep(0.03)
        if not hwnd:
            detail.append("window/menu not ready")
            ok = False
        else:
            time.sleep(0.15)
            post_left_button(hwnd, True)
            time.sleep(0.40)
            held_lines = parse_trace(trace)
            if any(l.startswith("loading.start") for l in held_lines):
                detail.append("action fired while mouse held (must show green until release)")
                ok = False
            post_left_button(hwnd, False)
            deadline = time.time() + 6.0
            while time.time() < deadline:
                lines = parse_trace(trace)
                if "loading.end title_to_select" in lines:
                    break
                if proc.poll() is not None:
                    break
                time.sleep(0.04)
            lines = parse_trace(trace)
            if not ("loading.start title_to_select fade=32 black=4 reveal=32" in lines and
                    "loading.end title_to_select" in lines):
                detail.append("release did not start/complete Title->Select transition")
                ok = False
    finally:
        close_window(proc.pid)
        try:
            stdout, _ = proc.communicate(timeout=3.0)
        except subprocess.TimeoutExpired:
            proc.terminate()
            try:
                stdout, _ = proc.communicate(timeout=2.0)
            except subprocess.TimeoutExpired:
                proc.kill()
                stdout, _ = proc.communicate()
    lines = parse_trace(trace)
    if not check_single_window(lines, backend, detail):
        ok = False
    if stdout and any(tag in stdout for tag in (
            "SDL_Init failed", "SDL_CreateWindow failed",
            "SDL_CreateRenderer failed")):
        print("menu transition verify: skipped (no SDL video device)")
        return True
    good = ok and not detail
    print(f"menu transition title_press_hold[{backend}]: "
          f"{'OK' if good else 'FAIL'}" + (f" ({'; '.join(detail)})" if detail else ""))
    return good


def verify_select_to_title(backend: str) -> bool:
    name = f"select_to_title_{backend}"
    trace = OUT / f"{name}.trace"
    ok, lines, _stdout = run_case(
        "select_to_title", backend,
        ["--select", "--start-song", "DEMO",
         "--menu-mouse", "1118", "693", "--menu-click"], trace,
        lambda ls: "loading.end select_to_title" in ls, 8.0)
    if ok is None:
        print("menu transition verify: skipped (no SDL video device)")
        return True
    detail: list[str] = []
    if not check_single_window(lines, backend, detail):
        ok = False
    if not check_ordered(lines, [
        "loading.start select_to_title fade=16 black=3 reveal=16",
        "loading.phase select_to_title black",
        "mask.start fade_windmill black",
        "loading.phase select_to_title reveal",
        "mask.end fade_windmill",
        "loading.end select_to_title",
    ], detail):
        ok = False
    ticks = mask_ticks(lines, "fade_windmill")
    tick_ok = (len(ticks) >= 12 and ticks[0] <= 1 and ticks[-1] >= 28 and
               all(b >= a for a, b in zip(ticks, ticks[1:])) and max(ticks) <= 31)
    if not tick_ok:
        detail.append(f"mask ticks {ticks[:4]}..{ticks[-3:]}")
    load_ticks = [int(l.split()[-1]) for l in lines
                  if l.startswith("loading.tick select_to_title ")]
    if not load_ticks or max(load_ticks) < 16:
        detail.append(f"loading ticks max={max(load_ticks) if load_ticks else '-'}")
    if "menu.mode title" not in lines:
        detail.append("menu.mode title missing")
    good = ok and tick_ok and not detail
    print(f"menu transition select_to_title[{backend}]: "
          f"{'OK' if good else 'FAIL'}" + (f" ({'; '.join(detail)})" if detail else ""))
    return good


def verify_select_to_reader(backend: str) -> bool:
    name = f"select_to_reader_{backend}"
    trace = OUT / f"{name}.trace"
    reader_args: list[str] = []
    for arg in ["--auto-free", "1", "--gauge", "40", "--intro", "0",
                "--time", "10.3", "--no-audio", "--word", "off"]:
        reader_args.extend(["--reader-arg", arg])
    def ready(ls: list[str]) -> bool:
        return ("loading.end select_to_reader" in ls and
                "mask.end fade_swirl" in ls and
                sum(1 for l in ls if l.startswith("mask.start fade_windmill frame")) == 1 and
                sum(1 for l in ls if l == "mask.end fade_windmill") >= 1 and
                sum(1 for l in ls if l == "scene.enter menu") >= 2)
    ok, lines, stdout = run_case(
        "select_to_reader", backend,
        ["--select", "--start-song", "DEMO",
         "--menu-mouse", "640", "672", "--menu-click", *reader_args], trace,
        ready, 16.0)
    if ok is None:
        print("menu transition verify: skipped (no SDL video device)")
        return True
    detail: list[str] = []
    if not check_single_window(lines, backend, detail):
        ok = False
    menu_indices = [i for i, l in enumerate(lines) if l == "scene.enter menu"]
    if len(menu_indices) < 2:
        detail.append(f"menu scene entries={len(menu_indices)}")
        ok = False
    else:
        # Split the trace into menu -> reader -> resumed menu segments so the
        # two Windmill transitions (menu launch, Reader return) are distinct.
        reader_start = next((i for i, l in enumerate(lines)
                             if l == "scene.enter reader"), -1)
        if reader_start < 0 or reader_start >= menu_indices[-1]:
            detail.append("reader scene ordering")
            ok = False
        else:
            first = lines[:reader_start]
            second = lines[reader_start:menu_indices[-1]]
            third = lines[menu_indices[-1]:]
            if not check_ordered(first, [
                "loading.start select_to_reader fade=32 black=19 reveal=32",
                "loading.phase select_to_reader black",
                "loading.phase select_to_reader launch",
                "loading.end select_to_reader",
            ], detail):
                ok = False
            if not check_ordered(second, [
                "mask.start fade_swirl black",
                "mask.end fade_swirl",
                "mask.start fade_windmill frame",
            ], detail):
                ok = False
            if "mask.end fade_windmill" not in third:
                detail.append("Reader exit Windmill end missing")
                ok = False
    if "flow: done, result 0" not in (stdout or ""):
        detail.append("Reader flow did not complete with result 0")
        ok = False
    if "menu: resumed song=DEMO" not in (stdout or ""):
        detail.append("menu did not resume DEMO")
        ok = False
    good = ok and not detail
    print(f"menu transition select_to_reader[{backend}]: "
          f"{'OK' if good else 'FAIL'}" + (f" ({'; '.join(detail)})" if detail else ""))
    return good


def main() -> int:
    if not PLAYER.exists():
        print("menu transition verify: skipped (missing srplayer)")
        return 0
    OUT.mkdir(parents=True, exist_ok=True)
    ok = True
    for backend in ("sdl", "gl"):
        ok = verify_title_to_select(backend) and ok
        ok = verify_title_press_hold(backend) and ok
        ok = verify_select_to_title(backend) and ok
        ok = verify_select_to_reader(backend) and ok
    print("menu transition verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
