#!/usr/bin/env python3
"""Compare candidate upscaling filters on an original 1280x720 frame.

The retail fullscreen path switches the display to 1280x720 (D3D9 Reset
Windowed=0), so the final 720p -> panel scaling is done by the GPU/display
scaler and is not observable through software screen capture. This script
quantifies the algorithmic candidates on a real original framebuffer instead:

  * nearest  (old clone fullscreen / point sampling)
  * bilinear (current clone fullscreen scaling)
  * bicubic / lanczos (sharper alternatives)

Usage:
  python tools/analysis/upscale_algorithm_compare.py \
      --source out/game-run/fb_lyric_001261.raw \
      --out out/fullscreen_compare

Source may be a PNG or a 1280x720 BGRA raw framebuffer (3686400 bytes,
alpha ignored).
"""

from __future__ import annotations

import argparse
import pathlib

import numpy as np
from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parents[2]
WIDTH, HEIGHT = 1920, 1080
FILTERS = {
    "nearest": Image.NEAREST,
    "bilinear": Image.BILINEAR,
    "bicubic": Image.BICUBIC,
    "lanczos": Image.LANCZOS,
}


def load_source(path: pathlib.Path) -> Image.Image:
    if path.suffix.lower() == ".raw":
        raw = np.fromfile(path, dtype=np.uint8)
        if raw.size != 1280 * 720 * 4:
            raise SystemExit(f"unexpected raw size: {raw.size}")
        bgra = raw.reshape(720, 1280, 4)
        return Image.fromarray(bgra[:, :, [2, 1, 0]], "RGB")
    return Image.open(path).convert("RGB")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", required=True, type=pathlib.Path)
    parser.add_argument("--out", type=pathlib.Path,
                        default=ROOT / "out" / "fullscreen_compare")
    args = parser.parse_args()

    args.out.mkdir(parents=True, exist_ok=True)
    source = load_source(args.source)
    if source.size != (1280, 720):
        raise SystemExit(f"source must be 1280x720, got {source.size}")
    print(f"source: {args.source} {source.size}")

    arrays: dict[str, np.ndarray] = {}
    for name, filt in FILTERS.items():
        image = source.resize((WIDTH, HEIGHT), filt)
        image.save(args.out / f"upscale_{name}_{WIDTH}x{HEIGHT}.png")
        arr = np.asarray(image).astype(np.float32)
        arrays[name] = arr
        gx = np.abs(arr[:, 1:, :] - arr[:, :-1, :]).mean()
        gy = np.abs(arr[1:, :, :] - arr[:-1, :, :]).mean()
        eqh = (arr[:, 1:, :] == arr[:, :-1, :]).all(axis=2).mean()
        eqv = (arr[1:, :, :] == arr[:-1, :, :]).all(axis=2).mean()
        uniq = len(np.unique(arr.reshape(-1, 3).astype(np.uint8), axis=0))
        print(f"{name:8s} grad={gx:.3f}/{gy:.3f} eqh={eqh:.4f} "
              f"eqv={eqv:.4f} unique={uniq}")

    bilinear = arrays["bilinear"]
    for name, arr in arrays.items():
        delta = np.abs(arr - bilinear)
        print(f"{name:8s} vs bilinear mean={delta.mean():.3f} "
              f"max={delta.max():.0f} "
              f"gt8={int((delta.max(axis=2) > 8).sum())}")

    # 2x2 crop sheet around the lyric text / clef for quick visual review.
    crop = (480, 140, 800, 440)
    box = tuple(int(v * 1.5) for v in crop)
    panel_w = box[2] - box[0]
    panel_h = box[3] - box[1]
    pad = 24
    sheet = Image.new("RGB", (panel_w * 2 + pad * 3,
                              panel_h * 2 + pad * 3 + 30), (30, 30, 30))
    draw = ImageDraw.Draw(sheet)
    for i, name in enumerate(("nearest", "bilinear", "bicubic", "lanczos")):
        im = Image.open(args.out / f"upscale_{name}_{WIDTH}x{HEIGHT}.png")
        x = pad + (i % 2) * (panel_w + pad)
        y = pad + (i // 2) * (panel_h + pad + 30)
        draw.text((x, y), name, fill=(255, 255, 255))
        sheet.paste(im.crop(box), (x, y + 18))
    sheet.save(args.out / "upscale_compare_crop.png")
    print(f"wrote crop sheet: {args.out / 'upscale_compare_crop.png'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
