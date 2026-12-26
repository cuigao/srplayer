"""Run the audio/input jitter matrix against the fixture.

Generates 30 s, 60 FPS fixtures with audio shifts
(+/-1/2/5/10/20/40 ms) and input frame shifts (+/-1/2 frames), runs the clone
via headless `srplayer --fixture` (cross-checked against `srreplay --frames`)
and the original via srhook_launcher, and compares per-hit lane/note/grade
plus score.

Usage:
  python tools/analysis/fixture_jitter_matrix.py [variant]
  python tools/analysis/fixture_jitter_matrix.py --offline [variant]

`--offline` reuses saved original logs and does not launch the game.
The original navigation is a local desktop helper: it focuses SR.exe, clicks
through the title / Free Play / PLAY screens, and verifies state 3 in the log.
"""

from __future__ import annotations

import ctypes
import ctypes.wintypes as wt
import json
import os
import subprocess
import sys
import time
from pathlib import Path

from out_paths import out_path, set_archive_root

ROOT = Path(__file__).resolve().parents[2]
PY = sys.executable
LAUNCHER = ROOT / "build-win32" / "Release" / "srhook_launcher.exe"
GAME = ROOT / "archive" / "Symphonic Rain" / "SR.exe"
GAMEDIR = ROOT / "archive" / "Symphonic Rain"
CLONE = ROOT / "build-cmake" / "Release" / "srreplay.exe"
READER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
SONG = ROOT / "data" / "songs" / "SR01"
BASE_LOG = out_path("game-run/dinput_trace2.log")
OUT = ROOT / "out" / "fixture_jitter"

user32 = ctypes.windll.user32
kernel32 = ctypes.windll.kernel32

VK_MENU = 0x12


class RECT(ctypes.Structure):
    _fields_ = [("left", wt.LONG), ("top", wt.LONG), ("right", wt.LONG), ("bottom", wt.LONG)]


def sr_pid() -> int:
    out = subprocess.check_output(
        ["tasklist", "/FI", "IMAGENAME eq SR.exe", "/FO", "CSV", "/NH"],
        text=True, errors="replace")
    pids = []
    for line in out.splitlines():
        parts = [p.strip('"') for p in line.split('","')]
        if parts and parts[0].lower() == "sr.exe":
            try:
                pids.append(int(parts[1]))
            except ValueError:
                pass
    # Prefer the newest live SR.exe (a killed previous run may leave a
    # terminating/zombie entry at the top of tasklist).
    return pids[-1] if pids else 0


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
    user32.ShowWindow(hwnd, 9)
    user32.SetWindowPos(hwnd, -1, 0, 0, 0, 0, 0x0002 | 0x0001 | 0x0040)
    user32.keybd_event(VK_MENU, 0, 0, 0)
    time.sleep(0.20)
    user32.SetForegroundWindow(hwnd)
    user32.BringWindowToTop(hwnd)
    time.sleep(0.15)
    user32.keybd_event(VK_MENU, 0, 2, 0)
    time.sleep(0.8)


def click_rel(hwnd: int, fx: float, fy: float) -> None:
    saved = wt.POINT()
    user32.GetCursorPos(ctypes.byref(saved))
    r = RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(r))
    x = int(r.left + (r.right - r.left) * fx)
    y = int(r.top + (r.bottom - r.top) * fy)
    user32.SetCursorPos(x, y)
    time.sleep(0.25)
    user32.mouse_event(0x0002, 0, 0, 0, 0)
    time.sleep(0.25)
    user32.mouse_event(0x0004, 0, 0, 0, 0)
    time.sleep(0.20)
    user32.SetCursorPos(saved.x, saved.y)


def read_tail(path: Path, n: int = 64 * 1024) -> str:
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
        if '"op":"flow.trace"' in read_tail(log) and '"state":3,' in read_tail(log):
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
        click_rel(hwnd, 0.5, 0.40)  # title
        time.sleep(2.2)
        click_rel(hwnd, 0.177, 0.457)  # Free Play
        time.sleep(3.0)  # wait for Free Play transition
        click_rel(hwnd, 0.5, 0.929)  # PLAY
        if wait_state3(log, 8):
            return True
        time.sleep(0.8)
        click_rel(hwnd, 0.5, 0.929)
        if wait_state3(log, 6):
            return True
        print(f"  nav attempt {attempt + 1} did not reach state 3")
    return False


def kill_game() -> None:
    subprocess.run(["taskkill", "/F", "/IM", "SR.exe"], capture_output=True)
    subprocess.run(["taskkill", "/F", "/IM", "srhook_launcher.exe"], capture_output=True)
    time.sleep(0.6)


def make_fixture(out_dir: Path, audio_shift: int, input_shift: int) -> None:
    subprocess.run(
        [PY, str(ROOT / "tools" / "analysis" / "make_fixture_fps.py"),
         str(BASE_LOG), str(out_dir), "60", "30",
         str(audio_shift), str(input_shift)],
        check=True, capture_output=True, text=True)


def parse_clone_output(text: str):
    hits = []
    score = 0
    for line in text.splitlines():
        parts = line.split(",")
        if len(parts) == 5 and parts[0] == "hit":
            grade = {"Perfect": 3, "Great": 2, "Good": 1, "Miss": 0}.get(parts[4])
            hits.append((int(parts[1]), int(parts[2]), int(parts[3]), grade))
        elif len(parts) >= 9 and parts[0].isdigit():
            score = int(parts[5])
    return hits, score


def run_reader(fixture: Path):
    out = subprocess.run(
        [str(READER), "--song", str(SONG),
         "--fixture", str(fixture / "frames.csv"),
         "--fixture-inputs", str(fixture / "inputs.csv"),
         "--difficulty", "hard", "--input-offset-ms", "0"],
        capture_output=True, timeout=120)
    if out.returncode != 0:
        raise RuntimeError(
            "srplayer fixture failed: " +
            out.stderr.decode("utf-8", "replace")[-1000:])
    return parse_clone_output(out.stdout.decode("utf-8", "replace"))


def run_replay(fixture: Path):
    out = subprocess.run(
        [str(CLONE), "--song", str(SONG),
         "--frames", str(fixture / "frames.csv"),
         "--fixture-inputs", str(fixture / "inputs.csv")],
        capture_output=True, timeout=120)
    if out.returncode != 0:
        raise RuntimeError(
            "srreplay fixture failed: " +
            out.stderr.decode("utf-8", "replace")[-1000:])
    return parse_clone_output(out.stdout.decode("utf-8", "replace"))


def run_clone(fixture: Path):
    reader_hits, reader_score = run_reader(fixture)
    replay_hits, replay_score = run_replay(fixture)
    if reader_hits != replay_hits or reader_score != replay_score:
        raise RuntimeError(
            f"reader/replay mismatch: reader={len(reader_hits)}/{reader_score} "
            f"replay={len(replay_hits)}/{replay_score}")
    return reader_hits, reader_score


def run_original(fixture: Path, log: Path):
    log.unlink(missing_ok=True)
    env = os.environ.copy()
    env.pop("SRHOOK_DINPUT_TRACE", None)
    env["SRHOOK_FIXTURE_FRAMES"] = str(fixture / "frames.csv")
    env["SRHOOK_FIXTURE_INPUTS"] = str(fixture / "inputs.csv")
    env["SRHOOK_FIXTURE_FPS"] = "60"
    env["SRHOOK_AUTOFREE"] = "0"
    env["SRHOOK_FLOW_WATCH"] = "1"
    env["SRHOOK_FLOW_DETOUR"] = "1"
    env["SRHOOK_JUDGE_WATCH"] = "1"
    env["SRHOOK_VERBOSE"] = "0"
    proc = subprocess.Popen(
        [str(LAUNCHER), "--seconds", "90", "--log", str(log),
         "--cwd", str(GAMEDIR), str(GAME)],
        env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        startup_deadline = time.time() + 60
        while time.time() < startup_deadline:
            pid = sr_pid()
            if pid != 0 and find_window(pid) != 0:
                break
            time.sleep(0.5)
        time.sleep(2.0)
        if not navigate(log):
            return None, None, None
        # Wait for all fixture frames or 40 s.
        deadline = time.time() + 45
        while time.time() < deadline:
            tail = read_tail(log)
            if '"op":"fixture.frame"' in tail and '"index":1800' in tail:
                break
            time.sleep(0.5)
        time.sleep(0.5)
        orig, max_idx, score = parse_original_log(log)
        return orig, max_idx, score
    finally:
        kill_game()
        try:
            proc.wait(timeout=5)
        except Exception:
            proc.kill()


def parse_original_log(log: Path):
    idx_by_g = {}
    hits = []
    score = 0
    last_g = None
    with open(log, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            if '"op":"fixture.frame"' in line:
                o = json.loads(line)
                idx_by_g[o["frame"]] = o["index"]
                last_g = o["frame"]
            elif '"op":"judge.hit"' in line:
                o = json.loads(line)
                hits.append((idx_by_g.get(o["frame"]), o["lane"], o["noteTime"], o["grade"]))
            elif '"op":"flow.trace"' in line:
                o = json.loads(line)
                if o.get("state") == 3 and last_g is not None and o["frame"] <= last_g:
                    score = o.get("score", score)
    max_idx = max(idx_by_g.values()) if idx_by_g else 0
    orig = [h for h in hits if h[0] is not None]
    return orig, max_idx, score


def compare_clone(fixture: Path, orig, max_idx: int, score: int):
    clone_hits, clone_score = run_clone(fixture)
    clone_window = [h for h in clone_hits if h[0] <= max_idx]
    mismatches = 0
    for a, b in zip(orig, clone_window):
        if a[1:] != b[1:]:
            mismatches += 1
    mismatches += abs(len(orig) - len(clone_window))
    return orig, clone_window, (max_idx, score, clone_score, mismatches)


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    args = list(sys.argv[1:])
    if "--archive" in args:
        idx = args.index("--archive")
        if idx + 1 >= len(args):
            raise SystemExit("--archive requires a directory")
        set_archive_root(args[idx + 1])
        del args[idx:idx + 2]
    offline = "--offline" in args
    positional = [a for a in args if not a.startswith("--")]
    variant_filter = positional[0] if positional else None

    variants = []
    for ms in (-40, -20, -10, -5, -2, -1, 0, 1, 2, 5, 10, 20, 40):
        variants.append((ms, 0))
    for frames in (-2, -1, 1, 2):
        variants.append((0, frames))
    results = []
    for ms, frames in variants:
        name = f"a{ms:+d}ms_i{frames:+d}f"
        if variant_filter and variant_filter != name:
            continue
        fixture = OUT / name
        log_name = f"fixture_jitter_{name}.log"
        log = (out_path(Path("game-run") / log_name) if offline
               else ROOT / "out" / "game-run" / log_name)
        print(f"=== {name}")
        if not offline:
            make_fixture(fixture, int(round(ms * 88.2)), frames)
        elif not (fixture / "frames.csv").exists():
            make_fixture(fixture, int(round(ms * 88.2)), frames)
        if offline and not log.exists():
            print("  offline: missing original log, skipped")
            results.append((name, ms, frames, -1, -1, -1, -1, -1, "missing_log"))
            continue
        if offline:
            orig, max_idx, orig_score = parse_original_log(log)
        else:
            orig, max_idx, orig_score = run_original(fixture, log)
            if orig is None:
                print("  original run failed to enter Play")
                results.append((name, ms, frames, -1, -1, -1, -1, -1, "nav_fail"))
                continue
        orig, clone, meta = compare_clone(fixture, orig, max_idx, orig_score)
        max_idx, orig_score, clone_score, mism = meta
        print(f"  orig hits={len(orig)} score={orig_score} clone hits={len(clone)} "
              f"score={clone_score} mismatch={mism} max_idx={max_idx}")
        results.append((name, ms, frames, len(orig), len(clone), orig_score,
                        clone_score, mism, "ok"))
    with open(OUT / "results.csv", "w", encoding="utf-8") as f:
        f.write("variant,audio_ms,input_frames,orig_hits,clone_hits,orig_score,"
                "clone_score,mismatches,status\n")
        for row in results:
            f.write(",".join(str(v) for v in row) + "\n")
    print("wrote", OUT / "results.csv")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
