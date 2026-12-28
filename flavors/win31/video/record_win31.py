"""Record the Win3.1 port in DOSBox-X: boot -> SR.EXE -> SR01 -> RESULT.

Uses DOSBox-X built-in video capture (DX-CAPTURE /V, AVI + ZMBV + PCM audio)
and injects keyboard input on the host. For the full run, note keys are
scheduled from CHART.TXT so the performance reaches the RESULT/CLEAR screen.

Usage:
  python flavors/win31/video/record_win31.py
  python flavors/win31/video/record_win31.py --max-play-seconds 25 --out-dir out/win31/video_test
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wt
import json
import shutil
import subprocess
import time
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
USER32 = ctypes.windll.user32
WINMM = ctypes.windll.winmm


def find_dosbox_window():
    found = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(hwnd, _):
        if USER32.IsWindowVisible(hwnd):
            n = USER32.GetWindowTextLengthW(hwnd)
            buf = ctypes.create_unicode_buffer(n + 1)
            USER32.GetWindowTextW(hwnd, buf, n + 1)
            if "DOSBox-X" in buf.value:
                found.append((hwnd, buf.value))
        return True

    USER32.EnumWindows(cb, 0)
    return found[0][0] if found else None


def focus_window(hwnd):
    # Do not send an Alt tap here: it opens the guest menu and eats keys.
    USER32.ShowWindow(hwnd, 6)
    time.sleep(0.05)
    USER32.ShowWindow(hwnd, 9)
    time.sleep(0.05)
    USER32.SwitchToThisWindow(hwnd, True)
    time.sleep(0.15)


def park_cursor(hwnd):
    """Move the Win3.1 pointer to a screen corner and park the host cursor outside."""
    rect = wt.RECT()
    USER32.GetWindowRect(hwnd, ctypes.byref(rect))
    sw = USER32.GetSystemMetrics(0)
    sh = USER32.GetSystemMetrics(1)
    # Drive a real mouse event to the guest's lower-right blank desktop area:
    # SetCursorPos alone does not reliably produce SDL mouse motion events.
    gx = rect.right - 36
    gy = rect.bottom - 46
    nx = int(gx * 65535 / max(1, sw - 1))
    ny = int(gy * 65535 / max(1, sh - 1))
    USER32.mouse_event(0x8001, nx, ny, 0, 0)  # MOVE | ABSOLUTE
    time.sleep(0.25)
    # Harmless left click on blank Program Manager desktop: moves Win3.1's
    # software pointer away from the center and lets DOSBox-X keep it there.
    USER32.mouse_event(0x0002, 0, 0, 0, 0)
    time.sleep(0.04)
    USER32.mouse_event(0x0004, 0, 0, 0, 0)
    time.sleep(0.25)
    # Then park the host cursor outside the DOSBox-X window.
    candidates = [
        (0, sh - 1),
        (sw - 1, sh - 1),
        (0, 0),
        (sw - 1, 0),
    ]
    for x, y in candidates:
        if not (rect.left <= x < rect.right and rect.top <= y < rect.bottom):
            USER32.SetCursorPos(x, y)
            break
    time.sleep(0.25)


def key_down(vk, scan):
    USER32.keybd_event(vk, scan, 0, 0)


def key_up(vk, scan):
    USER32.keybd_event(vk, scan, 2, 0)


def tap(vk, scan, hold=0.06, gap=0.08):
    key_down(vk, scan)
    time.sleep(hold)
    key_up(vk, scan)
    time.sleep(gap)


def tap_vk(vk, hold=0.06, gap=0.08):
    tap(vk, USER32.MapVirtualKeyW(vk, 0), hold, gap)


def type_text(text):
    for ch in text:
        res = USER32.VkKeyScanW(ord(ch))
        if res == -1:
            raise ValueError(f"cannot type {ch!r}")
        vk = res & 0xFF
        shift = bool(res & 0x100)
        scan = USER32.MapVirtualKeyW(vk, 0)
        if shift:
            key_down(0x10, 0x2A)
        tap(vk, scan, hold=0.035, gap=0.035)
        if shift:
            key_up(0x10, 0x2A)


def load_chart(path: Path):
    notes = []
    for line in path.read_text(encoding="ascii").splitlines():
        line = line.strip()
        if not line:
            continue
        t, vk, lane = line.split(",")[:3]
        notes.append((int(t), int(vk), int(lane)))
    notes.sort(key=lambda x: (x[0], x[1]))
    return notes


def wait_until(perf_target: float):
    remaining = perf_target - time.perf_counter()
    if remaining > 0.004:
        time.sleep(remaining - 0.002)
    while time.perf_counter() < perf_target:
        pass


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--song", default="SR01")
    ap.add_argument("--out-dir", default=str(ROOT / "out" / "win31" / "video"))
    ap.add_argument("--deploy-dir", default=str(ROOT / "out" / "win31" / "deploy"))
    ap.add_argument("--win31-dir", default=str(ROOT / "local" / "win31" / "c"))
    ap.add_argument("--dosbox-exe", default=str(
        ROOT / "local" / "tools" / "dosbox-x" / "bin" / "x64" / "Release" / "dosbox-x.exe"))
    ap.add_argument("--max-play-seconds", type=float, default=0.0,
                    help="testing only: stop after N seconds of play")
    ap.add_argument("--result-hold", type=float, default=8.0)
    ap.add_argument("--timing-offset-ms", type=float, default=0.0,
                    help="extra host offset added to chart note arrival times; adjusted from SR.LOG hits")
    args = ap.parse_args()

    song = args.song.upper()
    out_dir = Path(args.out_dir).resolve()
    cap_dir = out_dir / "capture"
    deploy_dir = Path(args.deploy_dir).resolve()
    win31_dir = Path(args.win31_dir).resolve()
    dosbox_exe = Path(args.dosbox_exe).resolve()
    chart_path = deploy_dir / "SONGS" / song / "CHART.TXT"
    pack_path = deploy_dir / "SONGS" / song / "PACK.INI"
    if not chart_path.is_file() or not pack_path.is_file():
        raise SystemExit(f"missing song files under {deploy_dir / 'SONGS' / song}")

    pack = {}
    for line in pack_path.read_text(encoding="ascii").splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            pack[k.strip()] = v.strip()
    duration_ms = int(pack.get("DURATIONMS", "0"))
    notes = load_chart(chart_path)

    if out_dir.exists():
        shutil.rmtree(out_dir)
    cap_dir.mkdir(parents=True, exist_ok=True)
    log_path = deploy_dir / "SR.LOG"
    if log_path.exists():
        log_path.unlink()

    conf = out_dir / "record.conf"
    conf.write_text(f"""[sdl]
fullscreen=false
autolock=true

[dosbox]
machine=svga_s3
memsize=16
vmemsize=2
captures={cap_dir}
quit warning=false
show recorded filename=false
capture format=avi-zmbv

[render]
aspect=true
frameskip=0

[cpu]
core=auto
cycles=max

[sblaster]
sbtype=sb2
sbbase=220
irq=5
dma=1

[autoexec]
mount c "{win31_dir}"
mount d "{deploy_dir}"
c:
cd \\WINDOWS
DX-CAPTURE /V win
exit
""", encoding="ascii")

    events = {}
    proc = subprocess.Popen(
        [str(dosbox_exe), "-conf", str(conf)],
        cwd=str(dosbox_exe.parent),
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    events["process_start"] = time.time()
    hwnd = None
    for _ in range(150):
        hwnd = find_dosbox_window()
        if hwnd:
            break
        time.sleep(0.1)
    if not hwnd:
        proc.kill()
        raise SystemExit("DOSBox-X window not found")

    # Wait until the guest video capture has switched to the 640x480 Win3.1
    # graphical segment (the largest growing AVI in the capture directory).
    main_hint = None
    for _ in range(300):
        avis = sorted(cap_dir.glob("*.avi"), key=lambda p: p.stat().st_size, reverse=True)
        if avis and avis[0].stat().st_size > 250_000:
            main_hint = avis[0]
            break
        time.sleep(0.1)
    if main_hint is None:
        proc.kill()
        raise SystemExit("Win3.1 capture segment did not appear")
    # Let the Program Manager desktop remain visible briefly.
    time.sleep(2.2)
    focus_window(hwnd)
    park_cursor(hwnd)

    # File -> Run... -> D:\SRWIN31\SR.EXE
    events["run_dialog"] = time.time()
    key_down(0x12, 0x38)
    time.sleep(0.08)
    tap(0x46, 0x21)
    key_up(0x12, 0x38)
    time.sleep(0.35)
    tap(0x52, 0x13)
    time.sleep(0.45)
    type_text(r"D:\SRWIN31\SR.EXE")
    time.sleep(0.25)
    events["run_enter"] = time.time()
    tap(0x0D, 0x1C)
    time.sleep(3.4)
    events["title"] = time.time()
    time.sleep(2.4)

    # Title -> Song Select; browse SR02 then back to SR01; start.
    events["select_enter"] = time.time()
    tap(0x20, 0x39)
    time.sleep(2.0)
    events["select_down"] = time.time()
    tap(0x28, 0x50)
    time.sleep(1.6)
    events["select_up"] = time.time()
    tap(0x26, 0x48)
    time.sleep(1.6)

    WINMM.timeBeginPeriod(1)
    events["play_enter"] = time.time()
    play_epoch = events["play_enter"]
    play_perf = time.perf_counter()
    tap(0x0D, 0x1C, hold=0.05, gap=0.05)

    def read_log_lines():
        try:
            return log_path.read_text(encoding="ascii", errors="replace").splitlines()
        except OSError:
            return []

    def probe_elapsed(probe_vk, count):
        prefix = f"game: key vk={probe_vk} no note elapsed="
        for _ in range(60):
            vals = [int(line.split("=")[-1]) for line in read_log_lines()
                    if line.startswith(prefix)]
            if len(vals) >= count:
                return vals[count - 1]
            time.sleep(0.012)
        raise RuntimeError("Win3.1 timing probe was not logged")

    # Calibrate guest timeGetTime against host perf_counter before the first
    # note: VK 0x30 ('0') is not in SR01's chart and is harmless in PLAY.
    probe_vk = 0x30
    probe_scan = USER32.MapVirtualKeyW(probe_vk, 0)
    probe_h1, probe_h2 = 1.5, 5.5
    wait_until(play_perf + probe_h1)
    key_down(probe_vk, probe_scan)
    time.sleep(0.004)
    key_up(probe_vk, probe_scan)
    probe_e1 = probe_elapsed(probe_vk, 1)
    wait_until(play_perf + probe_h2)
    key_down(probe_vk, probe_scan)
    time.sleep(0.004)
    key_up(probe_vk, probe_scan)
    probe_e2 = probe_elapsed(probe_vk, 2)
    guest_rate = (probe_e2 - probe_e1) / 1000.0 / (probe_h2 - probe_h1)
    guest_rate = min(1.05, max(0.95, guest_rate))
    events["timing_probe_h1"] = probe_h1
    events["timing_probe_e1"] = probe_e1
    events["timing_probe_h2"] = probe_h2
    events["timing_probe_e2"] = probe_e2
    events["guest_rate"] = guest_rate
    events["calibrated"] = True
    print(f"timing probe: e1={probe_e1}ms e2={probe_e2}ms rate={guest_rate:.5f}", flush=True)

    partial = args.max_play_seconds > 0
    limit_s = args.max_play_seconds if partial else (duration_ms / 1000.0 + 2.0)

    # Group notes by timestamp so same-time chords are sent together.
    groups = defaultdict(list)
    for t_ms, vk, _lane in notes:
        if t_ms <= limit_s * 1000.0 + 200:
            groups[t_ms].append(vk)

    feedback_corr_s = 0.0
    manual_offset_s = args.timing_offset_ms / 1000.0
    seen_hits = 0

    def update_offset_from_log():
        nonlocal feedback_corr_s, seen_hits
        hits = []
        for line in read_log_lines():
            if line.startswith("game: hit note="):
                parts = dict(kv.split("=", 1) for kv in line[len("game: "):].split() if "=" in kv)
                hits.append(int(parts["diff"]))
        for diff_ms in hits[seen_hits:]:
            # diff = note_time - elapsed. Positive means the key was early,
            # so delay the following keys by that amount.
            feedback_corr_s += 0.25 * (diff_ms / 1000.0) / guest_rate
        seen_hits = len(hits)

    def host_target(t_ms):
        return (play_perf + probe_h1 +
                (t_ms - probe_e1) / (1000.0 * guest_rate) +
                feedback_corr_s + manual_offset_s)

    for t_ms in sorted(groups):
        update_offset_from_log()
        vks = groups[t_ms]
        wait_until(host_target(t_ms))
        scans = [(vk, USER32.MapVirtualKeyW(vk, 0)) for vk in vks]
        for vk, scan in scans:
            key_down(vk, scan)
        time.sleep(0.008)
        for vk, scan in scans:
            key_up(vk, scan)
    update_offset_from_log()
    events["final_feedback_corr"] = feedback_corr_s

    if partial:
        wait_until(play_perf + limit_s)
        events["partial_stop"] = time.time()
    else:
        # Wait for game_update to switch to RESULT and log it.
        result_line = ""
        result_seen = None
        while time.time() < play_epoch + duration_ms / 1000.0 + 12.0:
            if log_path.is_file():
                try:
                    text = log_path.read_text(encoding="ascii", errors="replace")
                except OSError:
                    text = ""
                for line in text.splitlines():
                    if line.startswith("game: result"):
                        result_line = line
                        result_seen = time.time()
                        break
            if result_seen is not None:
                break
            time.sleep(0.1)
        events["result"] = result_seen or (play_epoch + duration_ms / 1000.0)
        events["result_line"] = result_line
        print("result:", result_line, flush=True)
        time.sleep(args.result_hold)
        events["result_end"] = time.time()
    WINMM.timeEndPeriod(1)

    # Exit SR.EXE: Select/Title/Result -> close window -> Program Manager.
    for _ in range(3):
        tap(0x1B, 0x01)
        time.sleep(0.7)
    events["sr_closed"] = time.time()
    # Program Manager -> Exit Windows -> OK.
    time.sleep(0.8)
    key_down(0x12, 0x38)
    time.sleep(0.08)
    tap(0x73, 0x3E)
    key_up(0x12, 0x38)
    time.sleep(0.9)
    tap(0x0D, 0x1C)
    time.sleep(1.0)

    try:
        proc.wait(timeout=15)
    except subprocess.TimeoutExpired:
        print("DOSBox-X still running after capture stop; terminating", flush=True)
        proc.kill()
        time.sleep(0.5)

    # Collect capture files and parse hit diffs from SR.LOG.
    files = []
    for p in sorted(cap_dir.glob("*.avi")):
        st = p.stat()
        files.append({
            "name": p.name,
            "path": str(p),
            "size": st.st_size,
            "ctime": st.st_ctime,
            "mtime": st.st_mtime,
        })
    hits = []
    log_lines = []
    if log_path.is_file():
        text = log_path.read_text(encoding="ascii", errors="replace")
        log_lines = text.splitlines()
        for line in log_lines:
            if line.startswith("game: hit note="):
                parts = dict(kv.split("=", 1) for kv in line[len("game: "):].split() if "=" in kv)
                hits.append({
                    "note": int(parts["note"]),
                    "diff": int(parts["diff"]),
                    "grade": int(parts["grade"]),
                })
    record = {
        "song": song,
        "title": pack.get("TITLE", ""),
        "duration_ms": duration_ms,
        "notes_total": len(notes),
        "events": events,
        "capture_files": files,
        "main_hint": main_hint.name if main_hint else "",
        "log_lines": log_lines[-60:],
        "hit_diffs": hits[-260:],
    }
    (out_dir / "record.json").write_text(json.dumps(record, ensure_ascii=False, indent=2), encoding="utf-8")
    if hits:
        absd = [abs(h["diff"]) for h in hits]
        print(f"hits={len(hits)} avg_abs={sum(absd)/len(absd):.1f}ms "
              f"max_abs={max(absd)}ms grades={[sum(1 for h in hits if h['grade']==g) for g in (3,2,1)]}",
              flush=True)
    print("capture files:", [(f["name"], f["size"]) for f in files], flush=True)
    print("record.json written:", out_dir / "record.json", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
