#!/usr/bin/env python3
"""Deterministically render a showcase HTML scene to PNG frames.

The page exposes `window.setTime(t)` (seconds). Each frame is rendered by
calling setTime(t) in headless Chromium/Edge and saving the 1920x1080 page.
"""

from __future__ import annotations

import argparse
import math
import os
import shutil
import sys
import time
from pathlib import Path

from playwright.sync_api import sync_playwright

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def ensure_video_assets() -> None:
    """Restore missing static out/video/assets files from the archive snapshot."""
    live = ROOT / "out" / "video" / "assets"
    override = os.environ.get("SR_OUT_ARCHIVE")
    snapshot_root = Path(override).resolve() if override else ROOT / "archive" / "out-archive"
    snapshot = snapshot_root / "video" / "assets"
    if not snapshot.is_dir():
        return
    for src in snapshot.iterdir():
        if src.is_file():
            dst = live / src.name
            if not dst.exists():
                live.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, dst)


def find_edge() -> str | None:
    candidates = [
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Google\Chrome\Application\chrome.exe",
        r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
    ]
    for c in candidates:
        if Path(c).exists():
            return c
    return None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--page", required=True, help="html file under tools/video/showcase")
    ap.add_argument("--out", required=True, help="output directory for PNG frames")
    ap.add_argument("--fps", type=int, default=30)
    ap.add_argument("--duration", type=float, default=0.0)
    ap.add_argument("--frames", type=int, default=0)
    ap.add_argument("--times", default="", help="comma-separated sample times (seconds)")
    ap.add_argument("--prefix", default="frame_")
    ap.add_argument("--width", type=int, default=1920)
    ap.add_argument("--height", type=int, default=1080)
    ap.add_argument("--archive", default="",
                    help="fallback snapshot root (default archive/out-archive, or SR_OUT_ARCHIVE)")
    args = ap.parse_args()
    if args.archive:
        os.environ["SR_OUT_ARCHIVE"] = str(Path(args.archive).resolve())
    ensure_video_assets()

    page_path = (HERE / args.page).resolve()
    if not page_path.exists():
        raise SystemExit(f"missing page: {page_path}")
    out_dir = Path(args.out).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    if args.frames > 0:
        frames = args.frames
    elif args.duration > 0:
        frames = int(math.ceil(args.duration * args.fps - 1e-9))
    elif args.times:
        frames = 0
    else:
        raise SystemExit("provide --duration, --frames or --times")

    exe = find_edge()
    with sync_playwright() as p:
        launch_args = {"headless": True}
        if exe:
            launch_args["executable_path"] = exe
        browser = p.chromium.launch(**launch_args)
        page = browser.new_page(viewport={"width": args.width, "height": args.height}, device_scale_factor=1)
        page.goto(page_path.as_uri(), wait_until="load")
        page.evaluate("document.fonts && document.fonts.ready")
        page.wait_for_timeout(120)
        if args.times:
            times = [float(x) for x in args.times.split(",") if x.strip()]
            for t in times:
                idx = int(round(t * args.fps))
                page.evaluate("t => window.setTime(t)", t)
                page.screenshot(path=str(out_dir / f"{args.prefix}{idx:05d}.png"))
            print(f"sampled {len(times)} frames -> {out_dir}")
            browser.close()
            return 0
        started = time.time()
        for i in range(frames):
            t = i / args.fps
            page.evaluate("t => window.setTime(t)", t)
            page.screenshot(path=str(out_dir / f"{args.prefix}{i:05d}.png"))
            if i and i % 120 == 0:
                elapsed = time.time() - started
                print(f"  {args.page}: {i}/{frames} frames ({i / elapsed:.1f} fps)", flush=True)
        print(f"rendered {frames} frames -> {out_dir} in {time.time() - started:.1f}s")
        browser.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
