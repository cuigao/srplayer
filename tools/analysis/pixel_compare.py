"""Pixel-level comparison for software framebuffer dumps.

Inputs are 1280x720 BGRA raw frames as emitted by:
  - original hook: SRHOOK_FB_DUMP (fb_<frame>.raw, alpha is ignored)
  - clone reader:  --pixel-dump <dir> (fb_<fixtureIndex>.raw)

Diff is computed on RGB channels only (BGRA byte order, alpha ignored) unless a
different --channels value is requested. Two modes are supported:

  explicit pair:
    python tools/analysis/pixel_compare.py ORIG.raw CLONE.raw
        [--out-dir out/pixel_diff] [--json report.json] [--csv report.csv]

  fixture directory auto-pair:
    python tools/analysis/pixel_compare.py
        --original-dir out/game-run/fb_pixel_test
        --original-log out/game-run/flow_pixel_test.log
        --clone-dir out/pixel_clone/cn600
        [--indices 0,600] [--out-dir out/pixel_diff]

The original log must contain fb_dump lines with a "fixture" field (emitted by
the hook when SRHOOK_FB_FIXTURE_ONLY / SRHOOK_FB_INDICES are used). The clone
directory is expected to contain fb_<index:06d>.raw plus pixel_trace.csv.

Exit status is 0 when every compared frame satisfies --max-diff-pixels and
--tolerance; otherwise 1. Raw frames and diff images are local artifacts only
(out/ is gitignored), never committed.
"""

from __future__ import annotations

import argparse
import csv
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

from out_paths import ensure_from_7z

WIDTH = 1280
HEIGHT = 720
RAW_BYTES = WIDTH * HEIGHT * 4

# Ordered layer ROIs (overlap is intentional; every ROI reports independently).
ROIS: list[tuple[str, tuple[int, int, int, int]]] = [
    ("background", (0, 0, 1280, 450)),
    ("frame_top", (46, 0, 1185, 59)),
    ("frame_left", (0, 0, 46, 459)),
    ("frame_right", (1231, 0, 49, 459)),
    ("frame_bottom", (46, 434, 1185, 16)),
    ("lyrics", (64, 375, 1152, 38)),
    ("caption", (512, 60, 256, 72)),
    ("score_frame", (0, 450, 267, 270)),
    ("sheet", (267, 450, 1013, 270)),
    ("clef", (261, 412, 126, 308)),
    ("hit_lamp", (392, 450, 39, 45)),
    ("cursor", (630, 650, 64, 64)),
    ("fade_curtain", (0, 0, 1280, 450)),
]


def load_frame(path: Path, pitch: int | None = None) -> np.ndarray:
    """Return an (H, W, 4) uint8 array in BGRA order."""
    data = path.read_bytes()
    suffix = path.suffix.lower()
    if suffix in (".png", ".bmp", ".jpg", ".jpeg"):
        image = Image.open(path).convert("RGBA")
        # PIL gives RGBA; convert to BGRA to match raw dumps.
        arr = np.array(image, dtype=np.uint8)
        return arr[:, :, [2, 1, 0, 3]].copy()
    stride = pitch if pitch is not None else WIDTH * 4
    if len(data) < stride * HEIGHT:
        raise ValueError(
            f"{path}: raw frame too small ({len(data)} bytes, need {stride * HEIGHT})")
    frame = np.frombuffer(data, dtype=np.uint8, count=stride * HEIGHT)
    frame = frame.reshape(HEIGHT, stride)[:, : WIDTH * 4]
    return frame.reshape(HEIGHT, WIDTH, 4).copy()


def first_difference(diff_map: np.ndarray):
    ys, xs = np.where(diff_map > 0)
    if len(xs) == 0:
        return None
    order = np.lexsort((xs, ys))
    y = int(ys[order[0]])
    x = int(xs[order[0]])
    return x, y


def compare_arrays(
    original: np.ndarray,
    clone: np.ndarray,
    tolerance: int = 0,
    channels: tuple[int, int, int, int] = (0, 1, 2),
    mask_rects: list[tuple[int, int, int, int]] | None = None,
    column_tolerances: dict[int, int] | None = None,
) -> dict:
    if original.shape != clone.shape:
        raise ValueError(f"frame shape mismatch: {original.shape} vs {clone.shape}")
    a = original[:, :, channels].astype(np.int16)
    b = clone[:, :, channels].astype(np.int16)
    per_channel = np.abs(a - b)
    max_diff = per_channel.max(axis=2)
    if mask_rects:
        for x, y, w, h in mask_rects:
            max_diff[y : y + h, x : x + w] = 0
    limit = np.full(max_diff.shape, tolerance, dtype=np.int16)
    if column_tolerances:
        for column, column_tolerance in column_tolerances.items():
            if 0 <= int(column) < WIDTH:
                limit[:, int(column)] = max(int(column_tolerance), tolerance)
    diff_mask = max_diff > limit
    gt1_mask = max_diff > np.maximum(1, limit)
    diff_map = np.where(diff_mask, max_diff, 0)
    ys, xs = np.where(diff_mask)
    total_channels = int(per_channel.size)
    stats = {
        "diff_pixels": int(diff_mask.sum()),
        "gt1_pixels": int(gt1_mask.sum()),
        "max_channel_diff": int(per_channel.max()) if total_channels else 0,
        "mean_abs_diff": float(per_channel.mean()) if total_channels else 0.0,
        "diff_bbox": None,
        "first_diff": None,
        "rois": {},
        "pixels": int(WIDTH * HEIGHT),
        "tolerance": int(tolerance),
        "column_tolerances": {
            str(int(k)): int(v) for k, v in (column_tolerances or {}).items()
        },
    }
    if len(xs):
        stats["diff_bbox"] = [
            int(xs.min()),
            int(ys.min()),
            int(xs.max()),
            int(ys.max()),
        ]
        fx, fy = first_difference(diff_map)
        stats["first_diff"] = {
            "x": fx,
            "y": fy,
            "original_bgr": [int(v) for v in original[fy, fx, :3]],
            "clone_bgr": [int(v) for v in clone[fy, fx, :3]],
            "diff": int(diff_map[fy, fx]),
        }
        # Top 5 differing coordinates (for quick diagnostics).
        flat_order = np.argsort(-diff_map.ravel())[:5]
        top = []
        for flat in flat_order:
            if diff_map.ravel()[flat] <= 0:
                break
            y, x = divmod(int(flat), WIDTH)
            top.append(
                {
                    "x": x,
                    "y": y,
                    "diff": int(diff_map[y, x]),
                    "original_bgr": [int(v) for v in original[y, x, :3]],
                    "clone_bgr": [int(v) for v in clone[y, x, :3]],
                }
            )
        stats["top_diffs"] = top
    for name, (x, y, w, h) in ROIS:
        sub = max_diff[y : y + h, x : x + w]
        sub_limit = limit[y : y + h, x : x + w]
        sub_ch = per_channel[y : y + h, x : x + w, :]
        stats["rois"][name] = {
            "diff_pixels": int((sub > sub_limit).sum()),
            "gt1_pixels": int((sub > np.maximum(1, sub_limit)).sum()),
            "max_channel_diff": int(sub.max()) if sub.size else 0,
            "mean_abs_diff": float(sub_ch.mean()) if sub_ch.size else 0.0,
        }
    return stats, diff_map


def save_diff_image(
    out_dir: Path,
    tag: str,
    original: np.ndarray,
    clone: np.ndarray,
    diff_map: np.ndarray,
) -> Path:
    out_dir.mkdir(parents=True, exist_ok=True)
    rgb_a = original[:, :, [2, 1, 0]]
    rgb_b = clone[:, :, [2, 1, 0]]
    # 1-LSB differences are almost invisible; amplify only the visualization
    # panel while keeping numeric stats exact.
    vis = np.clip(diff_map.astype(np.int32) * 8, 0, 255).astype(np.uint8)
    panel = np.concatenate([rgb_a, rgb_b, np.repeat(vis[:, :, None], 3, axis=2)], axis=1)
    path = out_dir / f"{tag}.png"
    Image.fromarray(panel).save(path)
    return path


def parse_fb_log(log_path: Path) -> dict[int, Path]:
    """Parse fb_dump lines. The hook writes Windows paths without JSON escaping,
    so fall back to a regex extractor when json.loads rejects the line."""
    import re

    mapping: dict[int, Path] = {}
    pattern = re.compile(r'"path":"([^"]+)".*?"fixture":(-?\d+)')
    with log_path.open("r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if '"op":"fb_dump"' not in line:
                continue
            item = None
            try:
                item = json.loads(line)
            except json.JSONDecodeError:
                item = None
            if item is not None:
                if item.get("op") != "fb_dump":
                    continue
                fixture = item.get("fixture")
                path_text = item.get("path", "")
            else:
                match = pattern.search(line)
                if match is None:
                    continue
                path_text, fixture_text = match.group(1), match.group(2)
                fixture = int(fixture_text)
            if fixture is None or int(fixture) < 0:
                continue
            path = Path(path_text)
            if not path.exists():
                # Archived logs keep the original absolute out/... paths;
                # resolve the out-relative tail against out/ then archive/.
                norm = path_text.replace("\\", "/")
                marker = "/out/"
                idx = norm.rfind(marker)
                if idx >= 0:
                    rel = norm[idx + len(marker):]
                elif norm.startswith("out/"):
                    rel = norm[len("out/"):]
                else:
                    rel = ""
                if rel:
                    path = ensure_from_7z(rel)
            if path.exists():
                mapping[int(fixture)] = path
    return mapping


def compare_pair(
    original_path: Path,
    clone_path: Path,
    args: argparse.Namespace,
    tag: str,
) -> tuple[dict, np.ndarray, np.ndarray, np.ndarray]:
    original = load_frame(original_path, args.original_pitch)
    clone = load_frame(clone_path, args.clone_pitch)
    mask_rects = [(630, 650, 64, 64)] if args.mask_cursor else []
    stats, diff_map = compare_arrays(
        original,
        clone,
        tolerance=args.tolerance,
        mask_rects=mask_rects,
    )
    stats["original"] = str(original_path)
    stats["clone"] = str(clone_path)
    stats["tag"] = tag
    if args.out_dir is not None:
        stats["diff_image"] = str(
            save_diff_image(args.out_dir, tag, original, clone, diff_map)
        )
    return stats, original, clone, diff_map


def print_frame_line(stats: dict) -> None:
    bbox = stats.get("diff_bbox")
    roi_text = " ".join(
        f"{name}={info['diff_pixels']}"
        for name, info in stats["rois"].items()
        if info["diff_pixels"]
    )
    print(
        f"  {stats['tag']}: diff_pixels={stats['diff_pixels']} "
        f"gt1={stats['gt1_pixels']} max={stats['max_channel_diff']} "
        f"mean={stats['mean_abs_diff']:.5f} bbox={bbox}"
        + (f" rois[{roi_text}]" if roi_text else "")
    )


def exceeds(stats: dict, args: argparse.Namespace) -> bool:
    if stats["diff_pixels"] > args.max_diff_pixels:
        return True
    if stats["max_channel_diff"] > args.max_channel_diff:
        return True
    return False


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", nargs="?", type=Path)
    parser.add_argument("clone", nargs="?", type=Path)
    parser.add_argument("--original-dir", type=Path)
    parser.add_argument("--original-log", type=Path)
    parser.add_argument("--clone-dir", type=Path)
    parser.add_argument("--indices", default="")
    parser.add_argument("--out-dir", type=Path)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--csv", type=Path)
    parser.add_argument("--tolerance", type=int, default=0,
                        help="per-channel difference tolerated as equal (default 0)")
    parser.add_argument("--allow-column", type=int, action="append", default=[],
                        help="column x allowed a larger tolerance (repeatable)")
    parser.add_argument("--allow-column-tolerance", type=int, default=None,
                        help="tolerance for --allow-column (default: --tolerance + 1)")
    parser.add_argument("--max-diff-pixels", type=int, default=0)
    parser.add_argument("--max-channel-diff", type=int, default=255)
    parser.add_argument("--original-pitch", type=int, default=None)
    parser.add_argument("--clone-pitch", type=int, default=None)
    parser.add_argument("--mask-cursor", action="store_true",
                        help="ignore the 64x64 cursor area in comparisons")
    parser.add_argument("--channels", default="rgb",
                        help="channels to compare: rgb (BGRA indices 0,1,2) or bgra")
    args = parser.parse_args()
    channels = (0, 1, 2, 3) if args.channels.lower() == "bgra" else (0, 1, 2)
    column_tolerances: dict[int, int] = {}
    if args.allow_column:
        column_limit = (
            args.allow_column_tolerance
            if args.allow_column_tolerance is not None
            else args.tolerance + 1
        )
        for column in args.allow_column:
            column_tolerances[int(column)] = int(column_limit)

    jobs: list[tuple[str, Path, Path]] = []
    if args.original_dir and args.original_log and args.clone_dir:
        mapping = parse_fb_log(args.original_log)
        if not mapping:
            print(f"no fb_dump fixture entries in {args.original_log}", file=sys.stderr)
            return 2
        selected = None
        if args.indices.strip():
            selected = {int(v) for v in args.indices.replace(";", ",").split(",") if v.strip()}
        for index in sorted(mapping):
            if selected is not None and index not in selected:
                continue
            clone_path = args.clone_dir / f"fb_{index:06d}.raw"
            if not clone_path.exists():
                print(f"missing clone frame for fixture {index}: {clone_path}",
                      file=sys.stderr)
                return 2
            jobs.append((f"fixture_{index}", mapping[index], clone_path))
        if not jobs:
            print("no fixture indices matched", file=sys.stderr)
            return 2
    elif args.original and args.clone:
        jobs.append((args.original.stem, args.original, args.clone))
    else:
        parser.print_help()
        return 2

    frames = []
    failed = False
    for tag, original_path, clone_path in jobs:
        # compare_arrays uses channels through a closure-like default; pass by
        # temporarily rewriting via compare_pair below.
        original = load_frame(original_path, args.original_pitch)
        clone = load_frame(clone_path, args.clone_pitch)
        mask_rects = [(630, 650, 64, 64)] if args.mask_cursor else []
        stats, diff_map = compare_arrays(
            original,
            clone,
            tolerance=args.tolerance,
            channels=channels,
            mask_rects=mask_rects,
            column_tolerances=column_tolerances,
        )
        stats["original"] = str(original_path)
        stats["clone"] = str(clone_path)
        stats["tag"] = tag
        if args.out_dir is not None:
            stats["diff_image"] = str(
                save_diff_image(args.out_dir, tag, original, clone, diff_map)
            )
        frames.append(stats)
        print_frame_line(stats)
        if exceeds(stats, args):
            failed = True

    summary = {
        "frames": len(frames),
        "diff_pixels": sum(f["diff_pixels"] for f in frames),
        "gt1_pixels": sum(f["gt1_pixels"] for f in frames),
        "max_channel_diff": max((f["max_channel_diff"] for f in frames), default=0),
        "tolerance": args.tolerance,
        "column_tolerances": {str(k): v for k, v in column_tolerances.items()},
        "max_diff_pixels": args.max_diff_pixels,
        "max_channel_diff_limit": args.max_channel_diff,
        "results": frames,
    }
    print(
        f"pixel compare: frames={len(frames)} "
        f"diff_pixels={summary['diff_pixels']} gt1={summary['gt1_pixels']} "
        f"max={summary['max_channel_diff']} -> {'OK' if not failed else 'FAIL'}"
    )
    if args.json is not None:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(json.dumps(summary, indent=2), encoding="utf-8")
    if args.csv is not None:
        args.csv.parent.mkdir(parents=True, exist_ok=True)
        with args.csv.open("w", newline="", encoding="utf-8") as handle:
            writer = csv.writer(handle)
            roi_names = [name for name, _ in ROIS]
            writer.writerow(
                ["tag", "diff_pixels", "gt1_pixels", "max_channel_diff",
                 "mean_abs_diff", "bbox", "first_diff"]
                + [f"roi_{name}" for name in roi_names]
            )
            for f in frames:
                writer.writerow(
                    [
                        f["tag"], f["diff_pixels"], f["gt1_pixels"],
                        f["max_channel_diff"], f"{f['mean_abs_diff']:.6f}",
                        f["diff_bbox"], json.dumps(f["first_diff"]),
                    ]
                    + [f["rois"][name]["diff_pixels"] for name in roi_names]
                )
    return 0 if not failed else 1


if __name__ == "__main__":
    raise SystemExit(main())
