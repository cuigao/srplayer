"""Compare headless reader draw cues with render state and original blit logs.

Runs `srplayer --fixture` twice with `--draw-trace` and `--render-trace`,
checks deterministic output, validates UI cue invariants (overlay, caption,
lamp, score/gauge, sheet, clef, frames), and optionally checks available
original `blit.ring` background cues for fixture frames.

Usage:
  python tools/analysis/fixture_render_compare.py [case ...]
  python tools/analysis/fixture_render_compare.py --fixture <dir> --log <log>
"""

from __future__ import annotations

import argparse
import csv
import json
import os
import subprocess
import sys
from pathlib import Path

from out_paths import out_path, set_archive_root

ROOT = Path(__file__).resolve().parents[2]
READER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
SONG = ROOT / "data" / "songs" / "SR01"
OUT = ROOT / "out" / "fixture_render_compare"

CASES = [
    ("base", "fixture_trace2", "flow_fixture2.log", []),
    ("fail", "fixture_fail", "flow_fixture_fail_tail.log", []),
    ("clear", "fixture_clear", "flow_fixture_clear.log", ["--auto-free", "1"]),
    ("retry", "fixture_retry4_enter", "flow_fixture_retry.log", []),
    ("abort_render", "fixture_abort", "flow_fixture_abort_render.log", []),
    ("jitter_render", "fixture_jitter/a+0ms_i+0f",
     "flow_fixture_jitter_render.log", []),
    ("short_fail_render", "fixture_path_matrix/fail_a+0ms_short60",
     "render_short_fail.log", []),
    ("short_clear_render", "fixture_path_matrix/clear_a+0ms_short60",
     "render_short_clear.log", ["--auto-free", "1"]),
    ("short_retry_render", "fixture_path_matrix/retry_a+0ms_short60",
     "render_short_retry.log", []),
    ("rate30_render", "fixture_rate10_30", "render_rate10_30.log", []),
    ("rate60_render", "fixture_rate10_60", "render_rate10_60.log", []),
    ("rate144_render", "fixture_rate10_144", "render_rate10_144.log", []),
]


def classify(texture: str) -> str:
    path = texture.replace("\\", "/").lower()
    name = path.rsplit("/", 1)[-1]
    if "curtain" in name:
        return "curtain"
    if "/bg/" in path:
        return "background"
    if name == "sheet.png":
        return "sheet"
    if name == "score_frame.png":
        return "score_frame"
    if name == "score_digits.png":
        return "score_digits"
    if name == "gauge_big.png":
        return "gauge_big"
    if name == "gauge_small.png":
        return "gauge_small"
    if name == "note.png":
        return "note"
    if name == "alphabet.png":
        return "alphabet"
    if name == "clef.png":
        return "clef"
    if name.startswith("hit_lamp."):
        return "hit_lamp"
    if name.startswith("frame_"):
        return "frame"
    if name.startswith("caption_"):
        return "caption"
    if name.startswith("continue_"):
        return "overlay"
    return "other"


def run_reader(fixture: Path, extra: list[str], tag: str):
    OUT.mkdir(parents=True, exist_ok=True)
    draw_path = OUT / f"{tag}_draw.csv"
    render_path = OUT / f"{tag}_render.csv"
    cmd = [
        str(READER), "--song", str(SONG),
        "--fixture", str(fixture / "frames.csv"),
        "--fixture-inputs", str(fixture / "inputs.csv"),
        "--difficulty", "hard", "--input-offset-ms", "0",
        "--draw-trace", str(draw_path),
        "--render-trace", str(render_path),
        *extra,
    ]
    appdata = OUT / "appdata"
    appdata.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env["APPDATA"] = str(appdata)
    result = subprocess.run(cmd, capture_output=True, timeout=180, env=env)
    if result.returncode != 0:
        raise RuntimeError(
            "srplayer render fixture failed: " +
            result.stderr.decode("utf-8", "replace")[-1000:])
    return draw_path, render_path


def load_draw(path: Path):
    frames: dict[int, dict] = {}
    rects: dict[int, list[tuple]] = {}
    total = 0
    with path.open(newline="", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            frame = int(row["frame"])
            op = row["op"]
            cat = classify(row["texture"]) if op == "copy" else "fill"
            bucket = frames.setdefault(frame, {})
            bucket[cat] = bucket.get(cat, 0) + 1
            if op == "copy":
                rects.setdefault(frame, []).append((
                    cat,
                    int(row["dst_x"]), int(row["dst_y"]),
                    int(row["dst_w"]), int(row["dst_h"]),
                ))
            total += 1
    return frames, rects, total


def load_render(path: Path):
    rows = {}
    with path.open(newline="", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            rows[int(row["index"])] = row
    return rows


def parse_original(log: Path):
    frames = {}
    bg_frames = set()
    draw_frames = set()
    render_blits: dict[int, set[tuple]] = {}
    if not log.exists():
        return frames, bg_frames, draw_frames, render_blits
    with log.open("r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if not line.startswith("{"):
                continue
            try:
                item = json.loads(line)
            except json.JSONDecodeError:
                continue
            op = item.get("op")
            if op == "fixture.frame":
                frames[int(item["frame"])] = int(item["index"])
            elif op == "blit.ring":
                a = item.get("a") or []
                if (len(a) >= 4 and item.get("reason") == "bg" and
                        a[2] == 1280 and a[3] == 720):
                    bg_frames.add(int(item.get("frame", -1)))
            elif op == "d3d9.draw_up":
                draw_frames.add(int(item.get("frame", -1)))
            elif op == "render.blit":
                a = item.get("a") or []
                if len(a) >= 4:
                    # The hook increments g_fixtureIndex right after the
                    # music update, before the scene renders, so blits are
                    # tagged with the *next* fixture index. Map them back to
                    # the update/frame that produced the rendered state.
                    fixture = int(item.get("fixture", -1)) - 1
                    if fixture >= 0:
                        render_blits.setdefault(fixture, set()).add(
                            (int(item.get("kind", 0)), int(a[0]), int(a[1]),
                             int(a[2]), int(a[3])))
    return frames, bg_frames, draw_frames, render_blits


def check_case(name: str, fixture: Path, log: Path, extra: list[str]):
    d1, r1 = run_reader(fixture, extra, f"{name}_a")
    d2, r2 = run_reader(fixture, extra, f"{name}_b")
    problems = []
    if d1.read_bytes() != d2.read_bytes():
        problems.append("draw trace is not deterministic")
    if r1.read_bytes() != r2.read_bytes():
        problems.append("render trace is not deterministic")

    draws, draw_rects, total_ops = load_draw(d1)
    renders = load_render(r1)
    max_frame = max(renders) if renders else -1
    if sorted(draws) != sorted(renders):
        problems.append(
            f"draw/render frame mismatch draw={len(draws)} render={len(renders)}")

    for frame, row in renders.items():
        counts = draws.get(frame, {})
        if counts.get("sheet", 0) < 1:
            problems.append(f"frame {frame}: missing sheet")
            break
        if counts.get("score_frame", 0) < 1:
            problems.append(f"frame {frame}: missing score_frame")
            break
        if counts.get("score_digits", 0) < 1:
            problems.append(f"frame {frame}: missing score_digits")
            break
        if counts.get("clef", 0) < 1:
            problems.append(f"frame {frame}: missing clef")
            break
        if counts.get("frame", 0) + counts.get("fill", 0) < 3:
            problems.append(f"frame {frame}: missing frame layers")
            break
        overlay = row["overlay_visible"] == "1" and int(row["overlay_frame"]) >= 0
        if bool(counts.get("overlay", 0)) != overlay:
            problems.append(f"frame {frame}: overlay cue mismatch")
            break
        caption = int(row["caption_mode"]) != 0
        if bool(counts.get("caption", 0)) != caption:
            problems.append(f"frame {frame}: caption cue mismatch")
            break
        lamp = row["lamp_visible"] == "1"
        if bool(counts.get("hit_lamp", 0)) != lamp:
            problems.append(f"frame {frame}: lamp cue mismatch")
            break

    frames_map, bg_frames, draw_frames, render_blits = parse_original(log)
    checked_bg = 0
    bg_mismatch = 0
    for main_frame in bg_frames:
        if main_frame not in frames_map:
            continue
        idx = frames_map[main_frame]
        if idx > max_frame:
            continue
        checked_bg += 1
        counts = draws.get(idx, {})
        if not (counts.get("background", 0) or counts.get("curtain", 0)):
            bg_mismatch += 1
    if bg_mismatch:
        problems.append(
            f"original bg cues mismatch {bg_mismatch}/{checked_bg}")
    checked_draw = sum(
        1 for main_frame in draw_frames
        if main_frame in frames_map and frames_map[main_frame] <= max_frame)
    if checked_draw == 0 and log.exists():
        problems.append("no original d3d9.draw_up frames mapped to fixture")

    note_checked = 0
    note_matched = 0
    full_bg_checked = 0
    full_bg_mismatch = 0
    sheet_checked = 0
    sheet_mismatch = 0
    fade_curtain_checked = 0
    fade_curtain_frames = set()
    fade_bottom: dict[int, int] = {}
    cursor_checked = 0
    text_checked = 0
    for idx, blits in render_blits.items():
        if idx > max_frame:
            continue
        reader_ops = draw_rects.get(idx, [])
        for kind, x, y, w, h in blits:
            if kind == 2:
                note_checked += 1
                matched = False
                for cat, rx, ry, rw, rh in reader_ops:
                    if cat != "note":
                        continue
                    if abs(ry - y) <= 12 and rx < x + w and x < rx + rw:
                        matched = True
                        break
                if matched:
                    note_matched += 1
            elif kind == 3 and w == 1280 and h == 454:
                full_bg_checked += 1
                if not any(cat == "background" and rx == x and ry == y and
                           rw == w and rh == h
                           for cat, rx, ry, rw, rh in reader_ops):
                    full_bg_mismatch += 1
            elif kind == 3 and x == 267 and y == 450 and w == 1013 and h == 270:
                sheet_checked += 1
                if not any(cat == "sheet" and rx == x and ry == y and
                           rw == w and rh == h
                           for cat, rx, ry, rw, rh in reader_ops):
                    sheet_mismatch += 1
            elif kind == 0 and w == 1280 and h <= 72 and y >= 0 and y <= 450:
                fade_curtain_checked += 1
                fade_curtain_frames.add(idx)
                fade_bottom[idx] = max(fade_bottom.get(idx, 0),
                                       min(450, y + h))
            elif kind == 1:
                cursor_checked += 1
            elif kind == 4:
                text_checked += 1
    if note_matched != note_checked:
        problems.append(
            f"original note cues matched {note_matched}/{note_checked}")
    if full_bg_mismatch:
        problems.append(
            f"original full-bg cues mismatch {full_bg_mismatch}/{full_bg_checked}")
    if sheet_mismatch:
        problems.append(
            f"original sheet cues mismatch {sheet_mismatch}/{sheet_checked}")
    fade_curtain_mismatch = 0
    for idx in fade_curtain_frames:
        if idx > max_frame:
            continue
        curtain_ops = [(ry, rh) for cat, rx, ry, rw, rh
                       in draw_rects.get(idx, []) if cat == "curtain"]
        if not curtain_ops:
            fade_curtain_mismatch += 1
            continue
        # drawFadeCurtain deliberately advances past the 450px background
        # clip at the end of the fade; render-trace records the unclipped
        # destination rect, so compare the visible bottom like the original
        # blit log does.
        reader_bottom = min(450, max(ry + rh for ry, rh in curtain_ops))
        if reader_bottom != fade_bottom.get(idx):
            fade_curtain_mismatch += 1
    if fade_curtain_mismatch:
        problems.append(
            f"original fade curtain cues mismatch "
            f"{fade_curtain_mismatch}/{len(fade_curtain_frames)}")

    ok = not problems
    detail = (
        f"frames={len(renders)} ops={total_ops} "
        f"bg_checked={checked_bg} draw_frames={checked_draw} "
        f"orig_notes={note_matched}/{note_checked} "
        f"orig_bg={full_bg_checked-full_bg_mismatch}/{full_bg_checked} "
        f"orig_sheet={sheet_checked-sheet_mismatch}/{sheet_checked} "
        f"orig_fade={fade_curtain_checked} orig_cursor={cursor_checked} "
        f"orig_text={text_checked}"
    )
    if problems:
        detail += " problems=" + "; ".join(problems[:4])
    return ok, detail


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("cases", nargs="*")
    parser.add_argument("--fixture", type=Path)
    parser.add_argument("--log", type=Path)
    parser.add_argument("--auto-free", type=int, default=0)
    parser.add_argument("--archive", default="",
                        help="fallback snapshot root (default archive/out-archive, "
                             "or SR_OUT_ARCHIVE)")
    args = parser.parse_args()
    if args.archive:
        set_archive_root(args.archive)
    selected = set(args.cases)
    jobs = []
    if args.fixture is not None:
        extra = ["--auto-free", str(args.auto_free)] if args.auto_free else []
        jobs.append(("custom", args.fixture, args.log or Path(), extra))
    else:
        for name, fixture_name, log_name, extra in CASES:
            if selected and name not in selected:
                continue
            jobs.append((
                name,
                out_path(fixture_name),
                out_path(Path("game-run") / log_name),
                extra,
            ))
    if not jobs:
        print("no matching render cases")
        return 2
    failures = 0
    for name, fixture, log, extra in jobs:
        if not (fixture / "frames.csv").exists():
            print(f"=== {name}: missing fixture")
            failures += 1
            continue
        ok, detail = check_case(name, fixture, log, extra)
        print(f"=== {name}: {'OK' if ok else 'FAIL'}  {detail}")
        if not ok:
            failures += 1
    print(f"render cases={len(jobs)} failures={failures}")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
