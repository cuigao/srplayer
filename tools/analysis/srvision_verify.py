#!/usr/bin/env python3
"""Collect and compare srvision_player closed-loop runs (test-only helper).

`srv` is the C++ visual player in tools/vision. This script launches the
original game (windowed 1:1) or the clone, navigates the original to Free Play,
runs srvision_player against the game's client area, and stores JSONL/CSV
traces under one run directory. `compare` turns run directories into a compact
report and optional baseline JSON.

It deliberately has no PyTorch import: all inference happens in the C++
srvision_player process. Model weights, LibTorch and interception.dll are
external paths supplied by arguments/environment.

Examples:
  python tools/analysis/srvision_verify.py collect-clone --run out/srv/clone_sr03_01 --song SR03 --duration 170
  python tools/analysis/srvision_verify.py collect-original --run out/srv/orig_sr03_01 --song SR03 --duration 200
  python tools/analysis/srvision_verify.py compare --run out/srv/orig_sr03_01 --run out/srv/clone_sr03_01
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import os
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CLONE = ROOT / "build-cmake" / "Release" / "srplayer.exe"
WIN32_LAUNCHER = ROOT / "build-win32" / "Release" / "srhook_launcher.exe"
GAME = ROOT / "archive" / "Symphonic Rain" / "SR.exe"
GAME_DIR = ROOT / "archive" / "Symphonic Rain"
DEFAULT_UI = ROOT / "assets" / "ui" / "original"
MODEL_CANDIDATES = [
    Path(os.environ.get("SR_SRPLAYNET_MODEL", "")) if os.environ.get("SR_SRPLAYNET_MODEL") else None,
    ROOT / "local" / "models" / "srplaynet" / "exported.pt",
]
LIBTORCH_CANDIDATES = [
    Path(os.environ.get("SR_LIBTORCH_DIR", "")) if os.environ.get("SR_LIBTORCH_DIR") else None,
    ROOT / "local" / "libtorch",
]
INTERCEPTION_CANDIDATES = [
    Path(os.environ.get("INTERCEPTION_DLL", "")) if os.environ.get("INTERCEPTION_DLL") else None,
    ROOT / "local" / "vision-deps" / "interception.dll",
]
PLAYER_CANDIDATES = [
    Path(os.environ.get("SRVISION_PLAYER", "")) if os.environ.get("SRVISION_PLAYER") else None,
    ROOT / "build-vision" / "srvision_player.exe",
    ROOT / "build-vision" / "Release" / "srvision_player.exe",
]

GRADE_NAME = {0: "Miss", 1: "Good", 2: "Great", 3: "Perfect"}
WORDS_PER_MS = 88.2


# --------------------------------------------------------------------------
# Win32 helpers
# --------------------------------------------------------------------------
def _load_user32():
    if os.name != "nt":
        return None
    import ctypes
    return ctypes.windll.user32


user32 = _load_user32()

if user32 is not None:
    import ctypes
    import ctypes.wintypes as wt

    class RECT(ctypes.Structure):
        _fields_ = [("left", wt.LONG), ("top", wt.LONG), ("right", wt.LONG), ("bottom", wt.LONG)]

    class POINT(ctypes.Structure):
        _fields_ = [("x", wt.LONG), ("y", wt.LONG)]

    WNDENUMPROC = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    user32.GetWindowThreadProcessId.argtypes = [wt.HWND, ctypes.POINTER(wt.DWORD)]
    user32.GetClientRect.argtypes = [wt.HWND, ctypes.POINTER(RECT)]
    user32.GetWindowRect.argtypes = [wt.HWND, ctypes.POINTER(RECT)]
    user32.ClientToScreen.argtypes = [wt.HWND, ctypes.POINTER(POINT)]
    user32.GetForegroundWindow.restype = wt.HWND
    user32.IsWindow.argtypes = [wt.HWND]
    user32.IsWindow.restype = wt.BOOL
    user32.IsWindowVisible.argtypes = [wt.HWND]
    user32.IsWindowVisible.restype = wt.BOOL
    user32.GetWindowTextLengthW.argtypes = [wt.HWND]
    user32.GetWindowTextW.argtypes = [wt.HWND, wt.LPWSTR, ctypes.c_int]
    user32.SetWindowPos.argtypes = [wt.HWND, wt.HWND, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_uint]
    user32.ShowWindow.argtypes = [wt.HWND, ctypes.c_int]
    user32.SetForegroundWindow.argtypes = [wt.HWND]
    user32.BringWindowToTop.argtypes = [wt.HWND]
    user32.SetCursorPos.argtypes = [ctypes.c_int, ctypes.c_int]
    user32.GetCursorPos.argtypes = [ctypes.POINTER(POINT)]


def _client_on_desktop(hwnd):
    rect = RECT()
    if not user32.GetClientRect(hwnd, ctypes.byref(rect)):
        return None
    origin = POINT(0, 0)
    if not user32.ClientToScreen(hwnd, ctypes.byref(origin)):
        return None
    return {
        "x": int(origin.x),
        "y": int(origin.y),
        "w": int(rect.right - rect.left),
        "h": int(rect.bottom - rect.top),
    }


def enum_windows():
    if user32 is None:
        return []
    found = []

    @WNDENUMPROC
    def callback(hwnd, _lparam):
        if not user32.IsWindowVisible(hwnd):
            return True
        length = user32.GetWindowTextLengthW(hwnd)
        title = ""
        if length > 0:
            buf = ctypes.create_unicode_buffer(length + 1)
            user32.GetWindowTextW(hwnd, buf, length + 1)
            title = buf.value
        pid = wt.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        wr = RECT()
        user32.GetWindowRect(hwnd, ctypes.byref(wr))
        client = _client_on_desktop(hwnd)
        if client is not None:
            found.append({
                "hwnd": int(hwnd),
                "pid": int(pid.value),
                "title": title,
                "window_rect": [int(wr.left), int(wr.top), int(wr.right - wr.left), int(wr.bottom - wr.top)],
                "client": client,
            })
        return True

    user32.EnumWindows(callback, 0)
    return found


def find_window(pid, title_contains=None):
    candidates = []
    for item in enum_windows():
        if pid is not None and item["pid"] != int(pid):
            continue
        if title_contains and title_contains.lower() not in item["title"].lower():
            continue
        if item["client"]["w"] <= 0 or item["client"]["h"] <= 0:
            continue
        candidates.append(item)
    candidates.sort(key=lambda i: i["client"]["w"] * i["client"]["h"], reverse=True)
    return candidates[0] if candidates else None


def wait_window(pid, title_contains=None, timeout=30.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        item = find_window(pid, title_contains)
        if item is not None:
            return item
        time.sleep(0.1)
    return None


def focus_window(hwnd):
    if user32 is None or not hwnd:
        return
    user32.ShowWindow(hwnd, 9)  # SW_RESTORE
    HWND_TOPMOST = -1
    SWP_NOMOVE = 0x0002
    SWP_NOSIZE = 0x0001
    SWP_SHOWWINDOW = 0x0040
    user32.SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW)
    user32.keybd_event(0x12, 0, 0, 0)  # Alt tap makes SetForegroundWindow reliable
    time.sleep(0.15)
    user32.SetForegroundWindow(hwnd)
    user32.BringWindowToTop(hwnd)
    time.sleep(0.10)
    user32.keybd_event(0x12, 0, 2, 0)
    # Some hosts leave the foreground thread attached to an IME input context
    # that turns injected letter keys into VK_PROCESSKEY/composition events;
    # refresh the window's input language with an explicit en-US request so
    # synthetic keyboard events reach SDL/WM_KEYDOWN again.
    try:
        user32.LoadKeyboardLayoutW.restype = ctypes.c_void_p
        user32.LoadKeyboardLayoutW.argtypes = [ctypes.c_wchar_p, ctypes.c_uint]
        hkl = user32.LoadKeyboardLayoutW("00000409", 0x00000001)
        if hkl:
            user32.PostMessageW.argtypes = [wt.HWND, ctypes.c_uint, wt.WPARAM, wt.LPARAM]
            user32.PostMessageW.restype = wt.BOOL
            user32.PostMessageW(hwnd, 0x0050, 0, ctypes.c_ssize_t(hkl))
            time.sleep(0.08)
    except Exception:
        pass
    time.sleep(0.35)


def clear_topmost(hwnd):
    if user32 is None or not hwnd:
        return
    user32.SetWindowPos(hwnd, -2, 0, 0, 0, 0, 0x0002 | 0x0001)  # HWND_NOTOPMOST


def click_client(hwnd, cx, cy, settle=0.25):
    if user32 is None or not hwnd:
        return
    client = _client_on_desktop(hwnd)
    if client is None:
        return
    saved = POINT()
    user32.GetCursorPos(ctypes.byref(saved))
    user32.SetCursorPos(client["x"] + int(cx), client["y"] + int(cy))
    time.sleep(0.20)
    user32.mouse_event(0x0002, 0, 0, 0, 0)
    time.sleep(0.18)
    user32.mouse_event(0x0004, 0, 0, 0, 0)
    time.sleep(settle)
    user32.SetCursorPos(saved.x, saved.y)


def click_rel(hwnd, fx, fy, settle=0.2):
    if user32 is None or not hwnd:
        return
    saved = POINT()
    user32.GetCursorPos(ctypes.byref(saved))
    wr = RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(wr))
    x = int(wr.left + (wr.right - wr.left) * fx)
    y = int(wr.top + (wr.bottom - wr.top) * fy)
    user32.SetCursorPos(x, y)
    time.sleep(0.25)
    user32.mouse_event(0x0002, 0, 0, 0, 0)  # left down
    time.sleep(0.25)
    user32.mouse_event(0x0004, 0, 0, 0, 0)  # left up
    time.sleep(settle)
    user32.SetCursorPos(saved.x, saved.y)


# --------------------------------------------------------------------------
# Process helpers
# --------------------------------------------------------------------------
_COLLECT_MUTEX = None


def acquire_collect_lock():
    """Prevent two closed-loop runs from fighting over GPU/focus/input."""
    global _COLLECT_MUTEX
    if os.name != "nt":
        return
    import ctypes
    kernel32 = ctypes.windll.kernel32
    kernel32.CreateMutexW.restype = ctypes.c_void_p
    kernel32.CreateMutexW.argtypes = [ctypes.c_void_p, ctypes.c_bool, ctypes.c_wchar_p]
    handle = kernel32.CreateMutexW(None, False, "Local\\srvision_verify_collect")
    if not handle:
        raise SystemExit("cannot create srvision collect mutex")
    ctypes.windll.kernel32.GetLastError.restype = ctypes.c_uint
    if kernel32.GetLastError() == 183:  # ERROR_ALREADY_EXISTS
        raise SystemExit("another srvision_verify collect run is active; wait for it to finish")
    _COLLECT_MUTEX = handle


def _resolve_first(candidates, what, explicit=None):
    if explicit:
        p = Path(explicit)
        if p.exists():
            return p.resolve()
        raise SystemExit(f"{what} not found: {p}")
    for candidate in candidates:
        if candidate is not None and candidate.exists():
            return candidate.resolve()
    raise SystemExit(f"{what} not found; pass an explicit path or set the documented environment variable")


def pids_for_image(image_name):
    try:
        out = subprocess.check_output(
            ["tasklist", "/FI", f"IMAGENAME eq {image_name}", "/FO", "CSV", "/NH"],
            text=True, errors="replace")
    except Exception:
        return []
    result = []
    for line in out.splitlines():
        parts = [p.strip('"') for p in line.split('","')]
        if parts and parts[0].lower() == image_name.lower():
            try:
                result.append(int(parts[1]))
            except (ValueError, IndexError):
                pass
    return result


def kill_pid_tree(pid):
    subprocess.run(["taskkill", "/F", "/PID", str(pid), "/T"], capture_output=True)
    time.sleep(0.2)


def set_high_priority(pid):
    """Raise the target game process priority for both targets (fair test env)."""
    if os.name != "nt":
        return False
    import ctypes
    kernel32 = ctypes.windll.kernel32
    PROCESS_SET_INFORMATION = 0x0200
    HIGH_PRIORITY_CLASS = 0x00000080
    kernel32.OpenProcess.restype = ctypes.c_void_p
    kernel32.OpenProcess.argtypes = [ctypes.c_uint, ctypes.c_bool, ctypes.c_uint]
    kernel32.SetPriorityClass.restype = ctypes.c_bool
    kernel32.SetPriorityClass.argtypes = [ctypes.c_void_p, ctypes.c_uint]
    kernel32.CloseHandle.restype = ctypes.c_bool
    kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
    handle = kernel32.OpenProcess(PROCESS_SET_INFORMATION, False, int(pid))
    if not handle:
        return False
    try:
        return bool(kernel32.SetPriorityClass(handle, HIGH_PRIORITY_CLASS))
    finally:
        kernel32.CloseHandle(handle)


def pid_alive(pid):
    return bool(pids_for_image("SR.exe") and pid in pids_for_image("SR.exe"))


def player_env(libtorch_dir):
    env = os.environ.copy()
    parts = [str(libtorch_dir / "lib"), str(libtorch_dir / "bin")]
    env["PATH"] = ";".join(parts + [env.get("PATH", "")])
    return env


def common_player_args(args, model, profile, log_path, duration):
    cmd = [
        str(args.player), "--model", str(model), "--profile", str(profile),
        "--device", args.device, "--log", str(log_path),
        "--max-seconds", str(duration),
    ]
    if args.dry_run:
        cmd.append("--dry-run")
    else:
        cmd += ["--interception-dll", str(args.interception_dll), "--input-device", str(args.input_device)]
    if args.no_score:
        cmd.append("--no-score")
    if args.client_roi:
        cmd += ["--client-roi", args.client_roi]
    if args.warmup is not None:
        cmd += ["--warmup", str(args.warmup)]
    return cmd


def start_player(args, run_dir, pid, duration):
    cmd = common_player_args(args, args.model, args.profile, run_dir / "vision.jsonl", duration)
    cmd += ["--pid", str(pid)]
    out = open(run_dir / "player_stdout.txt", "wb")
    err = open(run_dir / "player_stderr.txt", "wb")
    proc = subprocess.Popen(cmd, cwd=ROOT, env=player_env(args.libtorch_dir), stdout=out, stderr=err)
    return proc, cmd, out, err


def prepare_common_args(args, need_interception=True):
    args.player = _resolve_first(PLAYER_CANDIDATES, "srvision_player.exe", args.player)
    args.model = _resolve_first(MODEL_CANDIDATES, "srplaynet model (exported.pt)", args.model)
    args.libtorch_dir = _resolve_first(LIBTORCH_CANDIDATES, "LibTorch directory", args.libtorch_dir)
    if not args.profile:
        args.profile = ROOT / "tools" / "vision" / "profiles" / "legacy.json"
    args.profile = Path(args.profile).resolve()
    if not args.profile.exists():
        raise SystemExit(f"profile not found: {args.profile}")
    if not args.dry_run and need_interception:
        args.interception_dll = _resolve_first(INTERCEPTION_CANDIDATES, "interception.dll", args.interception_dll)
    elif args.interception_dll:
        args.interception_dll = Path(args.interception_dll).resolve()


def make_run_dir(path):
    p = Path(path).resolve()
    if p.exists():
        shutil.rmtree(p)
    p.mkdir(parents=True, exist_ok=True)
    return p


def wait_player_after_game_exit(proc, timeout=8.0):
    try:
        return proc.wait(timeout=timeout)
    except subprocess.TimeoutExpired:
        proc.kill()
        try:
            return proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            return -1


def write_run_meta(run_dir, meta):
    meta = dict(meta)
    meta.setdefault("created_at", time.strftime("%Y-%m-%d %H:%M:%S"))
    (run_dir / "run.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2), encoding="utf-8")
    return meta


def write_jsonl_line(path, obj):
    with open(path, "a", encoding="utf-8") as f:
        f.write(json.dumps(obj, ensure_ascii=False) + "\n")


# --------------------------------------------------------------------------
# Clone runner
# --------------------------------------------------------------------------
def collect_clone(args, run_dir):
    song_dir = (ROOT / "data" / "songs" / args.song).resolve()
    if not (song_dir / "song.json").exists():
        raise SystemExit(f"clone song package not found: {song_dir}")
    ui_dir = Path(args.ui)
    if not ui_dir.is_absolute():
        ui_dir = (ROOT / ui_dir).resolve()
    if not (ui_dir / "ui.json").exists():
        raise SystemExit(f"clone UI pack not found: {ui_dir}")

    env = os.environ.copy()
    appdata = run_dir / "appdata"
    (appdata / "srplayer").mkdir(parents=True, exist_ok=True)
    env["APPDATA"] = str(appdata)

    flow_csv = run_dir / "clone_flow.csv"
    judge_csv = run_dir / "clone_judge.csv"
    live_judge_csv = run_dir / "clone_live_judge.csv"
    cmd = [
        str(CLONE), "--song", str(song_dir), "--ui", str(ui_dir),
        "--language", "zh", "--renderer", args.renderer, "--no-imgui",
        "--difficulty", args.difficulty, "--clock", args.clock,
        "--window-size", "1280x720", "--play", "--quit-on-end", "--word", "hq",
        "--flow-trace", str(flow_csv), "--judge-trace", str(judge_csv),
        "--live-judge-trace", str(live_judge_csv),
        "--phase-trace", str(run_dir / "phase_trace.csv"),
    ]
    if args.auto_free:
        cmd += ["--auto-free", str(args.auto_free)]
    if args.start_phase_ms is not None:
        cmd += ["--start-phase-ms", str(args.start_phase_ms)]
    elif args.lock_start_phase:
        cmd += ["--lock-start-phase"]
    if args.song_extra_args:
        cmd += list(args.song_extra_args)

    clone_out = open(run_dir / "clone_stdout.txt", "wb")
    clone_err = open(run_dir / "clone_stderr.txt", "wb")
    proc = subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=clone_out, stderr=clone_err)
    meta = {
        "target": "clone", "song": args.song, "ui": str(ui_dir), "renderer": args.renderer,
        "difficulty": args.difficulty, "clock": args.clock,
        "clone_cmd": cmd, "duration_s": args.duration,
        "profile": str(args.profile), "model": str(args.model),
    }
    try:
        window = wait_window(proc.pid, timeout=20.0)
        if window is None:
            raise RuntimeError(f"clone window not found (pid {proc.pid}, exit={proc.poll()})")
        focus_window(window["hwnd"])
        set_high_priority(proc.pid)
        # Re-read client origin after focus (topmost does not change size).
        window = find_window(proc.pid) or window
        meta["clone_window"] = window
        meta["clone_pid"] = proc.pid
        meta["process_priority"] = "high"

        if args.pre_player_delay > 0:
            time.sleep(args.pre_player_delay)
        player_proc, player_cmd, p_out, p_err = start_player(args, run_dir, proc.pid, args.duration)
        meta["player_cmd"] = player_cmd
        meta["player_pid"] = player_proc.pid
        write_run_meta(run_dir, meta)

        deadline = time.time() + args.duration + 30.0
        timed_out = False
        while time.time() < deadline:
            if proc.poll() is not None:
                break
            if player_proc.poll() is not None:
                break
            time.sleep(0.1)
        else:
            timed_out = True

        clone_rc = proc.poll()
        # Stop the game first if it is still alive after the player reaches its
        # duration cap, then always reap the player so both exit codes are real.
        if proc.poll() is None:
            kill_pid_tree(proc.pid)
            clone_rc = proc.poll()
        player_rc = wait_player_after_game_exit(player_proc, timeout=8.0)
        if proc.poll() is None:
            kill_pid_tree(proc.pid)
            clone_rc = proc.poll()
        p_out.close()
        p_err.close()
        meta["clone_rc"] = clone_rc
        meta["player_rc"] = player_rc
        meta["timed_out"] = timed_out
    finally:
        try:
            if proc.poll() is None:
                kill_pid_tree(proc.pid)
        except Exception:
            pass
        clone_out.close()
        clone_err.close()
        write_run_meta(run_dir, meta)
    return meta


# --------------------------------------------------------------------------
# Original runner
# --------------------------------------------------------------------------
def read_tail(path, n=256 * 1024):
    try:
        with open(path, "rb") as f:
            f.seek(0, os.SEEK_END)
            size = f.tell()
            f.seek(max(0, size - n))
            return f.read().decode("utf-8", "replace")
    except OSError:
        return ""


def _srini_path():
    local = os.environ.get("LOCALAPPDATA", "")
    return Path(local) / "KOGADO" / "SRIntl" / "SR.ini"


def ensure_windowed_sr_ini(run_dir):
    path = _srini_path()
    if not path.exists():
        raise SystemExit(f"original SR.ini not found: {path}")
    text = path.read_text(encoding="utf-8", errors="replace")
    lines = text.splitlines(keepends=True)
    saw = False
    changed = False
    new_lines = []
    for line in lines:
        stripped = line.strip()
        if stripped.lower().startswith("windowmode="):
            saw = True
            if stripped.upper() == "WINDOWMODE=ON":
                new_lines.append(line)
            else:
                ending = "\r\n" if line.endswith("\r\n") else "\n"
                new_lines.append("WindowMode=ON" + ending)
                changed = True
        else:
            new_lines.append(line)
    if not saw:
        ending = "\r\n" if "\r\n" in text else "\n"
        if new_lines and not new_lines[-1].endswith(("\n", "\r")):
            new_lines[-1] += ending
        new_lines.append("WindowMode=ON" + ending)
        changed = True
    if changed:
        backup = run_dir / "SR.ini.backup"
        shutil.copy2(path, backup)
        path.write_text("".join(new_lines), encoding="utf-8", newline="")
        return path, backup, True
    return path, None, False


def restore_sr_ini(backup):
    if backup is not None and backup.exists():
        path = _srini_path()
        shutil.copy2(backup, path)


def check_original_song(log_path, expected_song):
    """Compare original judge.hit noteTime values with the expected chart ticks.

    The retail menu uses its own persisted song slot; this catches the common
    mistake of labelling a run with a different --song than SR.exe played.
    """
    hit_ticks = []
    if log_path.exists():
        with open(log_path, "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                if '"op":"judge.hit"' not in line:
                    continue
                try:
                    item = json.loads(line)
                except json.JSONDecodeError:
                    continue
                if item.get("op") == "judge.hit":
                    try:
                        hit_ticks.append(int(item.get("noteTime", 0)))
                    except (TypeError, ValueError):
                        pass
    if not hit_ticks:
        return {"expected_song": expected_song, "hits": 0, "matched": 0, "match_ratio": None,
                "detected_song": None, "ok": None}

    def chart_ticks(song_id):
        path = ROOT / "data" / "songs" / song_id / "chart" / "hard.csv"
        ticks = set()
        if path.exists():
            with open(path, newline="", encoding="utf-8-sig") as f:
                for row in csv.DictReader(f):
                    try:
                        ticks.add(int(row.get("tick", "0")))
                    except ValueError:
                        pass
        return ticks

    expected = chart_ticks(expected_song)
    matched = sum(1 for t in hit_ticks if t in expected)
    ratio = matched / len(hit_ticks) if hit_ticks else 0.0
    best_song = expected_song
    best_matched = matched
    songs_dir = ROOT / "data" / "songs"
    if songs_dir.exists():
        for song_dir in songs_dir.iterdir():
            if song_dir.is_dir():
                ticks = chart_ticks(song_dir.name)
                count = sum(1 for t in hit_ticks if t in ticks)
                if count > best_matched:
                    best_matched = count
                    best_song = song_dir.name
    return {"expected_song": expected_song, "hits": len(hit_ticks), "matched": matched,
            "match_ratio": ratio, "detected_song": best_song, "ok": ratio >= 0.9}


def collect_original(args, run_dir):
    if user32 is None:
        raise SystemExit("original runner requires Windows")
    if not GAME.exists():
        raise SystemExit(f"original game not found: {GAME}")
    if not WIN32_LAUNCHER.exists():
        raise SystemExit(f"srhook_launcher not found: {WIN32_LAUNCHER} (build tools/win32 first)")
    existing = pids_for_image("SR.exe")
    if existing and not args.allow_existing_sr:
        raise SystemExit(f"SR.exe already running (pids {existing}); close it or pass --allow-existing-sr")

    srini, ini_backup, ini_changed = ensure_windowed_sr_ini(run_dir)
    log_path = run_dir / "original.log"
    log_path.unlink(missing_ok=True)
    env = os.environ.copy()
    for key in list(env):
        if key.startswith("SRHOOK_FIXTURE") or key in ("SRHOOK_AUTOFREE",):
            env.pop(key, None)
    env["SRHOOK_FLOW_WATCH"] = "1"
    env["SRHOOK_FLOW_DETOUR"] = "1"
    env["SRHOOK_JUDGE_WATCH"] = "1"
    env["SRHOOK_DINPUT_TRACE"] = "0"
    env["SRHOOK_VERBOSE"] = "0"

    launcher_cmd = [
        str(WIN32_LAUNCHER), "--seconds", str(int(args.duration + 180)),
        "--log", str(log_path), "--cwd", str(GAME_DIR), str(GAME),
    ]
    launcher_out = open(run_dir / "launcher_stdout.txt", "wb")
    launcher_err = open(run_dir / "launcher_stderr.txt", "wb")
    launcher = subprocess.Popen(launcher_cmd, cwd=ROOT, env=env, stdout=launcher_out, stderr=launcher_err)
    meta = {
        "target": "original", "song": args.song, "duration_s": args.duration,
        "profile": str(args.profile), "model": str(args.model),
        "sr_ini": str(srini), "sr_ini_changed_for_windowed": ini_changed,
        "select_next": args.select_next,
        "launcher_cmd": launcher_cmd,
    }
    sr_pid = 0
    try:
        deadline = time.time() + 60.0
        fresh = []
        while time.time() < deadline:
            fresh = [p for p in pids_for_image("SR.exe") if p not in existing]
            if fresh:
                sr_pid = fresh[-1]
                break
            time.sleep(0.25)
        if not sr_pid:
            raise RuntimeError("original SR.exe failed to start")
        meta["original_pid"] = sr_pid
        window = wait_window(sr_pid, timeout=30.0)
        if window is None:
            raise RuntimeError(f"original window not found (pid {sr_pid})")
        focus_window(window["hwnd"])
        set_high_priority(sr_pid)
        meta["process_priority"] = "high"
        time.sleep(args.original_start_delay)

        def focused_click_rel(fx, fy, settle):
            focus_window(window["hwnd"])
            time.sleep(0.20)
            click_rel(window["hwnd"], fx, fy, settle=settle)

        def focused_click_client(cx, cy, settle):
            focus_window(window["hwnd"])
            time.sleep(0.20)
            click_client(window["hwnd"], cx, cy, settle=settle)

        # Title -> Free Play -> (Song Select navigation) -> PLAY.
        focused_click_rel(0.5, 0.40, settle=0.5)
        time.sleep(2.2)
        focused_click_rel(0.177, 0.457, settle=0.5)
        time.sleep(3.0)
        if args.select_next:
            # Original Song Select: BEFORE (248,588,168x46) / NEXT (863,588,168x46).
            if args.select_next > 0:
                for _ in range(args.select_next):
                    focused_click_client(947, 611, settle=0.45)
            else:
                for _ in range(-args.select_next):
                    focused_click_client(332, 611, settle=0.45)
            time.sleep(0.6)
        focused_click_rel(0.5, 0.929, settle=0.15)

        player_proc, player_cmd, p_out, p_err = start_player(args, run_dir, sr_pid, args.duration)
        meta["player_cmd"] = player_cmd
        meta["player_pid"] = player_proc.pid
        write_run_meta(run_dir, meta)

        result_seen_at = None
        timed_out = False
        deadline = time.time() + args.duration + 30.0
        while time.time() < deadline:
            if player_proc.poll() is not None:
                break
            tail = read_tail(log_path)
            if (result_seen_at is None and
                    ('"op":"flow.result"' in tail or '"state":5' in tail or '"state":6' in tail)):
                result_seen_at = time.time()
            if result_seen_at is not None and time.time() - result_seen_at >= args.result_settle:
                break
            if launcher.poll() is not None and player_proc.poll() is None:
                break
            time.sleep(0.25)
        else:
            timed_out = True

        if proc_alive(sr_pid):
            kill_pid_tree(sr_pid)
        if launcher.poll() is None:
            time.sleep(0.5)
            kill_pid_tree(launcher.pid)
        player_rc = wait_player_after_game_exit(player_proc, timeout=8.0)
        p_out.close()
        p_err.close()
        meta["original_rc"] = None
        meta["player_rc"] = player_rc
        meta["result_seen_at"] = result_seen_at
        meta["timed_out"] = timed_out
        meta["original_song_check"] = check_original_song(log_path, args.song)
    finally:
        if sr_pid and proc_alive(sr_pid):
            kill_pid_tree(sr_pid)
        if launcher.poll() is None:
            kill_pid_tree(launcher.pid)
        restore_sr_ini(ini_backup)
        launcher_out.close()
        launcher_err.close()
        write_run_meta(run_dir, meta)
    return meta


def proc_alive(pid):
    return bool(pids_for_image("SR.exe") and pid in pids_for_image("SR.exe"))


# --------------------------------------------------------------------------
# Result parsing
# --------------------------------------------------------------------------
def percentile(values, p):
    if not values:
        return 0.0
    ordered = sorted(values)
    idx = min(len(ordered) - 1, max(0, int(round(p * (len(ordered) - 1)))))
    return ordered[idx]


def parse_vision(path):
    result = {"meta": None, "summary": None, "capture": None, "triggers": [], "keys": [],
              "score_events": [], "frames": 0, "frame_t_ms": [], "infer_ms": []}
    if not path.exists():
        return result
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            try:
                item = json.loads(line)
            except json.JSONDecodeError:
                continue
            kind = item.get("type")
            if kind == "meta":
                result["meta"] = item
            elif kind == "summary":
                result["summary"] = item
            elif kind == "capture":
                result["capture"] = item
            elif kind == "trigger":
                result["triggers"].append(item)
            elif kind == "key":
                result["keys"].append(item)
            elif kind == "score":
                result["score_events"].append(item)
            elif kind == "frame":
                result["frames"] += 1
                if "t_ms" in item:
                    result["frame_t_ms"].append(item["t_ms"])
                if "infer_ms" in item:
                    result["infer_ms"].append(item["infer_ms"])
    return result


def _read_judge_csv(path):
    rows = []
    if not path.exists():
        return rows
    with open(path, newline="", encoding="utf-8-sig") as f:
        try:
            for row in csv.DictReader(f):
                try:
                    grade = row.get("grade", "")
                    offset_words = int(row.get("offset_words", "0") or 0)
                    rows.append({
                        "note_tick": int(row.get("note_tick", "0") or 0),
                        "lane": int(row.get("lane", "0") or 0),
                        "grade": grade,
                        "offset_words": offset_words,
                        "offset_ms": offset_words / WORDS_PER_MS,
                        "auto": int(row.get("auto", "0") or 0),
                    })
                except Exception:
                    continue
        except Exception:
            pass
    return rows


def parse_clone(run_dir):
    out = {"judge": [], "flow": None, "grade_counts": {}}
    full_rows = _read_judge_csv(run_dir / "clone_judge.csv")
    live_rows = _read_judge_csv(run_dir / "clone_live_judge.csv")
    judge = full_rows if len(full_rows) >= len(live_rows) else live_rows
    out["judge"] = judge
    for row in judge:
        out["grade_counts"][row["grade"]] = out["grade_counts"].get(row["grade"], 0) + 1
    fpath = run_dir / "clone_flow.csv"
    if fpath.exists():
        with open(fpath, newline="", encoding="utf-8-sig") as f:
            for row in csv.DictReader(f):
                out["flow"] = row
    return out


def parse_original(run_dir):
    out = {"judge": [], "flow": None, "result": None, "grade_counts": {}}
    log_path = run_dir / "original.log"
    if not log_path.exists():
        return out
    last_flow = None
    last_result = None
    rows = []
    with open(log_path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                item = json.loads(line)
            except json.JSONDecodeError:
                continue
            op = item.get("op")
            rows.append(item)
            if op == "flow.trace":
                last_flow = item
            elif op == "flow.result":
                last_result = item
            elif op == "judge.hit":
                grade_id = int(item.get("grade", 0))
                grade = GRADE_NAME.get(grade_id, str(grade_id))
                delta_words = int(item.get("delta", 0))
                out["judge"].append({
                    "frame": item.get("frame"),
                    "tms": item.get("tms"),
                    "lane": item.get("lane"),
                    "grade_id": grade_id,
                    "grade": grade,
                    "note_idx": item.get("noteIdx"),
                    "note_time": item.get("noteTime"),
                    "now": item.get("now"),
                    "delta_words": delta_words,
                    "delta_ms": delta_words / WORDS_PER_MS,
                    "offset_ms": delta_words / WORDS_PER_MS,
                    "auto": item.get("auto"),
                })
                out["grade_counts"][grade] = out["grade_counts"].get(grade, 0) + 1
    out["flow"] = last_flow
    out["result"] = last_result
    out["log_events"] = len(rows)
    return out


def judge_metrics(judge):
    offsets = [j["offset_ms"] for j in judge if j.get("grade") != "Miss"]
    counts = {}
    for j in judge:
        k = j["grade"]
        counts[k] = counts.get(k, 0) + 1
    if offsets:
        mean = statistics.mean(offsets)
        stdev = statistics.pstdev(offsets) if len(offsets) > 1 else 0.0
        abs_mean = statistics.mean(abs(x) for x in offsets)
        median = statistics.median(offsets)
        p10 = percentile(offsets, 0.10)
        p90 = percentile(offsets, 0.90)
    else:
        mean = stdev = abs_mean = median = p10 = p90 = None
    return {"hits": len(judge), "grade_counts": counts, "offset_ms_mean": mean,
            "offset_ms_pstdev": stdev, "offset_ms_abs_mean": abs_mean,
            "offset_ms_median": median, "offset_ms_p10": p10, "offset_ms_p90": p90}


def summarize_run(run_dir):
    run_dir = Path(run_dir).resolve()
    meta_path = run_dir / "run.json"
    meta = json.loads(meta_path.read_text(encoding="utf-8")) if meta_path.exists() else {}
    target = meta.get("target")
    vision = parse_vision(run_dir / "vision.jsonl")
    summary = vision["summary"] or {}
    result = {
        "run": str(run_dir),
        "target": target,
        "song": meta.get("song"),
        "meta": {k: meta.get(k) for k in ("target", "song", "renderer", "ui", "profile", "model",
                                          "player_rc", "clone_rc", "original_rc", "timed_out",
                                          "duration_s", "clone_window", "player_cmd",
                                          "original_song_check")},
        "vision": {
            "frames": summary.get("frames", vision["frames"]),
            "triggers": summary.get("triggers", len(vision["triggers"])),
            "late_commits": summary.get("late_commits"),
            "key_downs": summary.get("key_downs"),
            "key_ups": summary.get("key_ups"),
            "score_events": summary.get("score_events"),
            "score_final": summary.get("score_final"),
            "duration_ms": summary.get("duration_ms"),
            "fps": summary.get("fps"),
            "infer_ms": summary.get("infer_ms"),
            "frame_interval_ms": summary.get("frame_interval_ms"),
            "load_ms": summary.get("load_ms"),
            "warmup_ms": summary.get("warmup_ms"),
            "target_closed": summary.get("target_closed"),
            "stop_reason": summary.get("stop_reason"),
            "error": summary.get("error"),
            "capture": vision["capture"],
            "key_events": len(vision["keys"]),
            "trigger_events": len(vision["triggers"]),
            "meta_model": (vision["meta"] or {}).get("model"),
            "meta_target": (vision["meta"] or {}).get("target"),
            "meta_interception": (vision["meta"] or {}).get("interception"),
        },
    }
    if target == "clone":
        game = parse_clone(run_dir)
        flow = game["flow"] or {}
        result["game"] = {
            "judge": judge_metrics(game["judge"]),
            "grade_counts": game["grade_counts"],
            "score": int(flow.get("score", "0") or 0) if flow else None,
            "gauge": int(flow.get("gauge", "0") or 0) if flow else None,
            "result_code": int(flow.get("result_code", "-1") or -1) if flow else None,
            "final_phase": flow.get("phase") if flow else None,
        }
    elif target == "original":
        game = parse_original(run_dir)
        flow = game["flow"] or {}
        result_row = game["result"] or {}
        result["game"] = {
            "judge": judge_metrics(game["judge"]),
            "grade_counts": game["grade_counts"],
            "score": flow.get("score"),
            "gauge": flow.get("gauge"),
            "result_code": result_row.get("result", flow.get("result")),
            "final_state": flow.get("state"),
            "log_events": game.get("log_events"),
            "result_event": bool(game["result"]),
        }
    return result


def format_summary_row(item):
    vis = item["vision"]
    game = item.get("game", {})
    judge = game.get("judge", {}) if game else {}
    inf = vis.get("infer_ms") or {}
    fi = vis.get("frame_interval_ms") or {}
    counts = judge.get("grade_counts") or {}
    grade_text = "/".join(f"{k}:{counts.get(k, 0)}" for k in ("Perfect", "Great", "Good", "Miss") if k in counts) or "-"
    off = judge.get("offset_ms_mean")
    note = vis.get("error") or (f"stop={vis.get('stop_reason')}" if vis.get("stop_reason") else "-")
    late = vis.get("late_commits")
    late_text = f" late={late}" if late is not None else ""
    return (f"{item['target']} {item['song']} frames={vis.get('frames')} fps={vis.get('fps', 0):.2f} "
            f"triggers={vis.get('triggers')}{late_text} down/up={vis.get('key_downs')}/{vis.get('key_ups')} "
            f"infer_avg/p95={inf.get('avg_ms', 0):.3f}/{inf.get('p95_ms', 0):.3f}ms "
            f"judge={judge.get('hits', 0)}({grade_text}) "
            f"off_mean={off if off is None else round(off, 2)}ms score={game.get('score')} "
            f"gauge={game.get('gauge')} result={game.get('result_code')} "
            f"note={note}")


def cmd_compare(args):
    runs = [summarize_run(Path(p)) for p in args.run]
    report = {"runs": runs}
    print("=== srvision runs ===")
    for item in runs:
        print(format_summary_row(item))
    by_target = {}
    for item in runs:
        by_target.setdefault(item["target"], []).append(item)
    print("=== groups ===")
    for target, items in by_target.items():
        scores = [i["game"].get("score") for i in items if i.get("game", {}).get("score") is not None]
        misses = [i["game"]["judge"]["grade_counts"].get("Miss", 0) for i in items if i.get("game")]
        offsets = [i["game"]["judge"].get("offset_ms_mean") for i in items
                   if i.get("game") and i["game"]["judge"].get("offset_ms_mean") is not None]
        infers = [i["vision"]["infer_ms"].get("avg_ms") for i in items if i["vision"].get("infer_ms")]
        group = {
            "n": len(items),
            "scores": scores,
            "misses": misses,
            "offset_ms_mean": offsets,
            "infer_avg_ms": infers,
        }
        report.setdefault("groups", {})[target] = group
        print(f"{target}: n={len(items)} scores={scores} misses={misses} "
              f"offset_mean={[None if x is None else round(x, 2) for x in offsets]} "
              f"infer_avg={[None if x is None else round(x, 3) for x in infers]}")
    out_path = Path(args.out).resolve() if args.out else None
    if out_path is not None:
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
        print(f"report written: {out_path}")
    return report


def _group_metrics(items):
    scores = []
    misses = []
    hits = []
    offsets = []
    infers = []
    fps = []
    grade_counts = {}
    for item in items:
        game = item.get("game") or {}
        judge = game.get("judge") or {}
        if game.get("score") is not None:
            scores.append(game.get("score"))
        if judge:
            misses.append((judge.get("grade_counts") or {}).get("Miss", 0))
            hits.append(judge.get("hits", 0))
            if judge.get("offset_ms_mean") is not None:
                offsets.append(judge["offset_ms_mean"])
            for name, count in (judge.get("grade_counts") or {}).items():
                grade_counts[name] = grade_counts.get(name, 0) + int(count)
        inf = item["vision"].get("infer_ms") or {}
        if inf.get("avg_ms") is not None:
            infers.append(inf["avg_ms"])
        if item["vision"].get("fps") is not None:
            fps.append(item["vision"]["fps"])
    return {
        "n": len(items), "scores": scores, "misses": misses, "hits": hits,
        "offset_ms_mean": offsets, "infer_avg_ms": infers, "fps": fps,
        "grade_counts_total": grade_counts,
    }


def _git_head():
    try:
        return subprocess.check_output(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT,
                                       text=True, stderr=subprocess.DEVNULL).strip()
    except Exception:
        return None


def cmd_baseline(args):
    runs = [summarize_run(Path(p)) for p in args.run]
    groups = {}
    for item in runs:
        groups.setdefault(item["target"], []).append(item)
    baseline = {
        "schema": 2,
        "created_at": time.strftime("%Y-%m-%d %H:%M:%S"),
        "tool": "srvision_verify.py",
        "git_head": _git_head(),
        "groups": {},
        "runs": [],
    }
    for item in runs:
        meta = item.get("meta") or {}
        model = (item["vision"].get("meta_model") or {})
        baseline["runs"].append({
            "run": os.path.relpath(item["run"], ROOT).replace("\\", "/"),
            "target": item["target"],
            "song": item["song"],
            "profile": meta.get("profile"),
            "model_sha256": model.get("sha256"),
            "model_device": model.get("device"),
            "frames": item["vision"].get("frames"),
            "fps": item["vision"].get("fps"),
            "infer_ms": item["vision"].get("infer_ms"),
            "error": item["vision"].get("error"),
            "stop_reason": item["vision"].get("stop_reason"),
            "score": (item.get("game") or {}).get("score"),
            "gauge": (item.get("game") or {}).get("gauge"),
            "result_code": (item.get("game") or {}).get("result_code"),
            "judge": (item.get("game") or {}).get("judge"),
        })
    for target, items in groups.items():
        gm = _group_metrics(items)
        gm["song"] = items[0].get("song") if items else None
        gm["profile"] = (items[0].get("meta") or {}).get("profile")
        gm["model_sha256"] = (items[0]["vision"].get("meta_model") or {}).get("sha256")
        gm["ok_runs"] = sum(1 for i in items if not i["vision"].get("error"))
        baseline["groups"][target] = gm
    out_path = Path(args.out).resolve()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(baseline, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"baseline written: {out_path}")
    return baseline


def cmd_check(args):
    baseline = json.loads(Path(args.baseline).read_text(encoding="utf-8"))
    runs = [summarize_run(Path(p)) for p in args.run]
    groups = {}
    for item in runs:
        groups.setdefault(item["target"], []).append(item)
    failures = []
    for target, items in groups.items():
        base = (baseline.get("groups") or {}).get(target)
        if not base:
            print(f"{target}: no baseline group (skipped)")
            continue
        gm = _group_metrics(items)
        expected_song = base.get("song")
        for item in items:
            vis = item["vision"]
            if item.get("song") != expected_song:
                failures.append(f"{target}: song {item.get('song')} != baseline {expected_song}")
            if vis.get("error"):
                failures.append(f"{target}: vision error: {vis['error']}")
            if vis.get("stop_reason") not in (None, "", "foreground_lost", "target_closed"):
                failures.append(f"{target}: unexpected stop_reason {vis.get('stop_reason')}")
        min_hits = min(base.get("hits") or [0])
        max_misses = max(base.get("misses") or [0])
        min_score = min(base.get("scores") or [0])
        for item in items:
            judge = (item.get("game") or {}).get("judge") or {}
            score = (item.get("game") or {}).get("score")
            hits = judge.get("hits", 0)
            misses = (judge.get("grade_counts") or {}).get("Miss", 0)
            if hits < min_hits - args.hit_tolerance:
                failures.append(f"{item['run']}: hits {hits} < baseline {min_hits}")
            if misses > max_misses + args.miss_tolerance:
                failures.append(f"{item['run']}: misses {misses} > baseline {max_misses}")
            if score is None or score < min_score - args.score_tolerance:
                failures.append(f"{item['run']}: score {score} < baseline {min_score}")
        print(f"{target} check: n={gm['n']} scores={gm['scores']} misses={gm['misses']} "
              f"hits={gm['hits']} baseline_min_score={min_score}")
    if failures:
        print("srvision check: FAIL")
        for f in failures:
            print("  - " + f)
        return 1
    print("srvision check: OK")
    return 0


# --------------------------------------------------------------------------
# CLI
# --------------------------------------------------------------------------
def add_common_collect_args(p):
    p.add_argument("--run", required=True, help="run output directory")
    p.add_argument("--song", default="SR01")
    p.add_argument("--duration", type=float, default=170.0, help="max player seconds")
    p.add_argument("--profile", help="profile JSON (default tools/vision/profiles/legacy.json)")
    p.add_argument("--model", help="exported.pt")
    p.add_argument("--player", help="srvision_player.exe")
    p.add_argument("--libtorch-dir", help="LibTorch root")
    p.add_argument("--interception-dll", help="interception.dll")
    p.add_argument("--device", default="cuda")
    p.add_argument("--input-device", type=int, default=1)
    p.add_argument("--dry-run", action="store_true")
    p.add_argument("--no-score", action="store_true")
    p.add_argument("--client-roi")
    p.add_argument("--warmup", type=int)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)

    p_clone = sub.add_parser("collect-clone", help="run srvision_player against the clone")
    add_common_collect_args(p_clone)
    p_clone.add_argument("--renderer", default="gl", choices=("sdl", "gl"))
    p_clone.add_argument("--difficulty", default="hard", choices=("hard", "normal", "easy"))
    p_clone.add_argument("--clock", default="original", choices=("original", "precise"))
    p_clone.add_argument("--ui", default=str(DEFAULT_UI.relative_to(ROOT)))
    p_clone.add_argument("--pre-player-delay", type=float, default=0.0)
    p_clone.add_argument("--auto-free", type=int, default=0)
    p_clone.add_argument("--start-phase-ms", type=float, default=None,
                         help="lock startup heartbeat phase to first audio anchor + offset ms")
    p_clone.add_argument("--lock-start-phase", action="store_true")
    p_clone.add_argument("--song-extra-args", nargs=argparse.REMAINDER)

    p_orig = sub.add_parser("collect-original", help="run srvision_player against the original SR.exe")
    add_common_collect_args(p_orig)
    p_orig.add_argument("--original-start-delay", type=float, default=2.0)
    p_orig.add_argument("--result-settle", type=float, default=2.0)
    p_orig.add_argument("--select-next", type=int, default=0,
                        help="click NEXT N times on original Song Select before PLAY")
    p_orig.add_argument("--allow-existing-sr", action="store_true")

    p_cmp = sub.add_parser("compare", help="summarize and compare run directories")
    p_cmp.add_argument("--run", action="append", required=True)
    p_cmp.add_argument("--out")

    p_base = sub.add_parser("baseline", help="write baseline JSON from run directories")
    p_base.add_argument("--run", action="append", required=True)
    p_base.add_argument("--out", required=True)

    p_check = sub.add_parser("check", help="check new run directories against a baseline JSON")
    p_check.add_argument("--baseline", required=True)
    p_check.add_argument("--run", action="append", required=True)
    p_check.add_argument("--hit-tolerance", type=int, default=0)
    p_check.add_argument("--miss-tolerance", type=int, default=0)
    p_check.add_argument("--score-tolerance", type=int, default=0)

    args = parser.parse_args(argv)
    if args.command in ("collect-clone", "collect-original"):
        acquire_collect_lock()
        prepare_common_args(args, need_interception=not args.dry_run)
        run_dir = make_run_dir(args.run)
        if args.command == "collect-clone":
            meta = collect_clone(args, run_dir)
        else:
            meta = collect_original(args, run_dir)
        item = summarize_run(run_dir)
        print(format_summary_row(item))
        check = (meta.get("original_song_check") or {}) if args.command == "collect-original" else None
        if check and check.get("ok") is False:
            print(f"WARNING: original song slot check failed: expected {check.get('expected_song')} "
                  f"but {check.get('matched')}/{check.get('hits')} judge hits match its chart "
                  f"(closest: {check.get('detected_song')})")
        write_run_meta(run_dir, meta)
        return 0
    if args.command == "compare":
        cmd_compare(args)
        return 0
    if args.command == "baseline":
        cmd_baseline(args)
        return 0
    if args.command == "check":
        return cmd_check(args)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
