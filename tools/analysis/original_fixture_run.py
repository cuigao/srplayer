"""Run the retail game once with a fixture and capture its hook log.

This is the local desktop helper used for fixture validation: it focuses
SR.exe, clicks through Title -> Free Play -> PLAY, waits until the requested
fixture index has been consumed, then terminates the process.

Usage:
  python tools/analysis/original_fixture_run.py <fixture-dir> <log-path>
      [--fps N] [--wait-index N] [--settle S] [--max-wait S]
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wt
import os
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LAUNCHER = ROOT / "build-win32" / "Release" / "srhook_launcher.exe"
GAME = ROOT / "archive" / "Symphonic Rain" / "SR.exe"
GAMEDIR = ROOT / "archive" / "Symphonic Rain"

user32 = ctypes.windll.user32
VK_MENU = 0x12


class RECT(ctypes.Structure):
    _fields_ = [
        ("left", wt.LONG),
        ("top", wt.LONG),
        ("right", wt.LONG),
        ("bottom", wt.LONG),
    ]


def sr_pid() -> int:
    out = subprocess.check_output(
        ["tasklist", "/FI", "IMAGENAME eq SR.exe", "/FO", "CSV", "/NH"],
        text=True, errors="replace")
    for line in out.splitlines():
        parts = [p.strip('"') for p in line.split('","')]
        if parts and parts[0].lower() == "sr.exe":
            return int(parts[1])
    return 0


def find_window(pid: int) -> int:
    found = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(hwnd, _):
        wpid = wt.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(wpid))
        if wpid.value == pid and user32.IsWindowVisible(hwnd):
            r = RECT()
            user32.GetWindowRect(hwnd, ctypes.byref(r))
            if r.right - r.left > 400 and r.bottom - r.top > 300:
                found.append(hwnd)
        return True

    user32.EnumWindows(cb, 0)
    return found[0] if found else 0


def focus(hwnd: int) -> None:
    user32.keybd_event(VK_MENU, 0, 0, 0)
    time.sleep(0.12)
    user32.SetForegroundWindow(hwnd)
    user32.keybd_event(VK_MENU, 0, 2, 0)
    time.sleep(0.6)


def click_rel(hwnd: int, fx: float, fy: float) -> None:
    r = RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(r))
    x = int(r.left + (r.right - r.left) * fx)
    y = int(r.top + (r.bottom - r.top) * fy)
    user32.SetCursorPos(x, y)
    time.sleep(0.12)
    user32.mouse_event(0x0002, 0, 0, 0, 0)
    time.sleep(0.06)
    user32.mouse_event(0x0004, 0, 0, 0, 0)


def read_tail(path: Path, n: int = 128 * 1024) -> str:
    try:
        with open(path, "rb") as f:
            f.seek(0, os.SEEK_END)
            size = f.tell()
            f.seek(max(0, size - n))
            return f.read().decode("utf-8", "replace")
    except OSError:
        return ""


def wait_state3(log: Path, timeout: float) -> bool:
    deadline = time.time() + timeout
    while time.time() < deadline:
        tail = read_tail(log)
        if '"op":"flow.trace"' in tail and '"state":3,' in tail:
            return True
        time.sleep(0.25)
    return False


def navigate(log: Path) -> bool:
    for attempt in range(5):
        pid = sr_pid()
        hwnd = find_window(pid) if pid else 0
        if not hwnd:
            time.sleep(2.0)
            continue
        focus(hwnd)
        click_rel(hwnd, 0.5, 0.40)
        time.sleep(1.5)
        click_rel(hwnd, 0.177, 0.457)
        time.sleep(1.5)
        click_rel(hwnd, 0.5, 0.929)
        if wait_state3(log, 10):
            return True
        print(f"  nav attempt {attempt + 1} did not reach state 3")
    return False


def kill_game() -> None:
    subprocess.run(["taskkill", "/F", "/IM", "SR.exe"], capture_output=True)
    subprocess.run(["taskkill", "/F", "/IM", "srhook_launcher.exe"], capture_output=True)
    time.sleep(0.6)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("fixture", type=Path)
    parser.add_argument("log", type=Path)
    parser.add_argument("--fps", type=int, default=0)
    parser.add_argument("--auto-free", type=int, choices=(0, 1, 2), default=0)
    parser.add_argument("--render-trace", action="store_true")
    parser.add_argument("--no-present", action="store_true")
    parser.add_argument("--wait-index", type=int, default=-1)
    parser.add_argument("--wait-result", action="store_true")
    parser.add_argument("--settle", type=float, default=2.0)
    parser.add_argument("--max-wait", type=float, default=600.0)
    args = parser.parse_args()

    args.log.parent.mkdir(parents=True, exist_ok=True)
    args.log.unlink(missing_ok=True)
    # Wait for a previous SR.exe (e.g. sequential matrix runs) to finish
    # exiting before launching the next one.
    cleanup_deadline = time.time() + 5.0
    while sr_pid() != 0 and time.time() < cleanup_deadline:
        time.sleep(0.25)
    if sr_pid() != 0:
        kill_game()
    env = os.environ.copy()
    env.pop("SRHOOK_DINPUT_TRACE", None)
    env["SRHOOK_FIXTURE_FRAMES"] = str((args.fixture / "frames.csv").resolve())
    env["SRHOOK_FIXTURE_INPUTS"] = str((args.fixture / "inputs.csv").resolve())
    if args.fps > 0:
        env["SRHOOK_FIXTURE_FPS"] = str(args.fps)
    env["SRHOOK_AUTOFREE"] = str(args.auto_free)
    if args.render_trace:
        env["SRHOOK_FIXTURE_RENDER"] = "1"
    else:
        env.pop("SRHOOK_FIXTURE_RENDER", None)
    if args.no_present:
        env["SRHOOK_FIXTURE_NOPRESENT"] = "1"
    else:
        env.pop("SRHOOK_FIXTURE_NOPRESENT", None)
    env["SRHOOK_FLOW_WATCH"] = "1"
    env["SRHOOK_FLOW_DETOUR"] = "1"
    env["SRHOOK_JUDGE_WATCH"] = "1"
    env["SRHOOK_VERBOSE"] = "0"
    proc = subprocess.Popen(
        [str(LAUNCHER), "--seconds", str(int(args.max_wait + 60)),
         "--log", str(args.log), "--cwd", str(GAMEDIR), str(GAME)],
        env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        startup_deadline = time.time() + 60
        while time.time() < startup_deadline:
            if sr_pid() != 0:
                break
            time.sleep(0.5)
        window_deadline = time.time() + 90
        while time.time() < window_deadline:
            pid = sr_pid()
            if pid != 0 and find_window(pid) != 0:
                break
            time.sleep(0.5)
        time.sleep(1.0)
        if not navigate(args.log):
            print("original run failed to enter Play")
            return 1
        if args.wait_index >= 0 or args.wait_result:
            needle = f'"index":{args.wait_index}' if args.wait_index >= 0 else None
            deadline = time.time() + args.max_wait
            while time.time() < deadline:
                tail = read_tail(args.log, 512 * 1024)
                if args.wait_result and '"op":"flow.result"' in tail:
                    break
                if needle is not None and needle in tail:
                    break
                time.sleep(0.5)
            else:
                print("timed out waiting for fixture completion")
                return 1
        time.sleep(args.settle)
        print("captured", args.log, "size", args.log.stat().st_size)
        return 0
    finally:
        kill_game()
        try:
            proc.wait(timeout=5)
        except Exception:
            proc.kill()


if __name__ == "__main__":
    raise SystemExit(main())
