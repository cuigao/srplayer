#!/usr/bin/env python3
"""Inspect srhook blit traces for Free Play render order.

Usage:
  python tools/analysis/render_blits.py out/game-run/ring2.log
  python tools/analysis/render_blits.py out/game-run/ring2.log --frame 2040

The hook logs one JSON object per line. `op=blit` entries carry:
  a = [dstX, dstY, width, height, srcBits, srcPitch, ...]
  caller = module+RVA of the blit caller
"""

from __future__ import annotations

import argparse
import collections
import json
from pathlib import Path


def is_note(w: int, h: int) -> bool:
    return h == 99 and 18 <= w <= 50


def is_clef(w: int, h: int) -> bool:
    return 120 <= w <= 132 and 34 <= h <= 44


def is_lamp(w: int, h: int) -> bool:
    return 35 <= w <= 45 and 40 <= h <= 50


def is_text(w: int, h: int) -> bool:
    return w >= 1000 and h <= 60


def parse(path: Path):
    frames: dict[int, list[dict]] = collections.defaultdict(list)
    with path.open("r", encoding="utf-8", errors="replace") as f:
        for line in f:
            try:
                obj = json.loads(line)
            except json.JSONDecodeError:
                continue
            if obj.get("op") not in ("blit", "blit.ring"):
                continue
            a = obj.get("a") or []
            if len(a) < 4:
                continue
            frames[int(obj.get("frame", -1))].append(obj)
    return frames


def describe(obj: dict) -> str:
    a = obj["a"]
    w, h = a[2], a[3]
    tag = "note" if is_note(w, h) else "clef" if is_clef(w, h) else "lamp" if is_lamp(w, h) else "text" if is_text(w, h) else "bg"
    return (
        f"{tag:4s} {w:4d}x{h:<4d} at ({a[0]:4d},{a[1]:4d}) "
        f"caller={obj.get('caller')} dest={obj.get('dest')}"
    )


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("log", type=Path)
    ap.add_argument("--frame", type=int, action="append", default=[])
    ap.add_argument("--limit", type=int, default=6)
    ap.add_argument("--tag", choices=["note", "clef", "lamp", "text"], default="note")
    ap.add_argument("--also", choices=["note", "clef", "lamp", "text"], default=None)
    args = ap.parse_args()
    matchers = {"note": is_note, "clef": is_clef, "lamp": is_lamp, "text": is_text}
    match = matchers[args.tag]
    also = matchers[args.also] if args.also else None

    frames = parse(args.log)
    wanted = set(args.frame)
    if not wanted:
        for frame, items in frames.items():
            if not any(match(x["a"][2], x["a"][3]) for x in items):
                continue
            if also and not any(also(x["a"][2], x["a"][3]) for x in items):
                continue
            wanted.add(frame)
            if len(wanted) >= args.limit:
                break

    if not wanted:
        print(f"no {args.tag} blits found")
        return 1

    for frame in sorted(wanted):
        items = frames.get(frame, [])
        print(f"frame {frame} ({len(items)} blits)")
        for obj in items:
            print("  " + describe(obj))
        print()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
