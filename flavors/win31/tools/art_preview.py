"""Preview low-color 320x240 Win3.1 art styling.

Usage:
  # procedural demo (no copyrighted input needed)
  python flavors/win31/tools/art_preview.py --demo

  # stylize a local image (preview only; source assets stay local)
  python flavors/win31/tools/art_preview.py --input path/to/image.png `
      --dither 0.55 --contrast 1.05 --brightness 1.0 --saturation 0.9

Outputs (default out/win31/art-preview/):
  <stem>_320x240.png, <stem>_640x480_2x.png, <stem>.DAT, params.json
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import art_style  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", default="")
    parser.add_argument("--demo", action="store_true")
    parser.add_argument("--out-dir", default="out/win31/art-preview")
    parser.add_argument("--dither", type=float, default=0.55)
    parser.add_argument("--contrast", type=float, default=1.05)
    parser.add_argument("--brightness", type=float, default=1.0)
    parser.add_argument("--saturation", type=float, default=0.9)
    args = parser.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    if args.demo:
        rows = art_style.demo_indexes()
        stem = "demo_style"
        params = {
            "mode": "procedural_demo",
            "width": art_style.WIDTH,
            "height": art_style.HEIGHT,
            "palette": "windows_3.1_standard_16",
        }
    elif args.input:
        src = Path(args.input)
        if not src.is_file():
            print(f"input not found: {src}")
            return 1
        rows = art_style.stylize_image(
            src, dither=args.dither, contrast=args.contrast,
            brightness=args.brightness, saturation=args.saturation)
        stem = src.stem
        params = {
            "mode": "stylized_image",
            "input": str(src),
            "width": art_style.WIDTH,
            "height": art_style.HEIGHT,
            "palette": "windows_3.1_standard_16",
            "dither": "bayer4",
            "dither_strength": args.dither,
            "contrast": args.contrast,
            "brightness": args.brightness,
            "saturation": args.saturation,
        }
    else:
        parser.error("pass --demo or --input")

    art_style.save_preview_png(rows, out_dir / f"{stem}_320x240.png", scale=1)
    art_style.save_preview_png(rows, out_dir / f"{stem}_640x480_2x.png", scale=2)
    art_style.write_raw4(out_dir / f"{stem}.DAT", rows)
    (out_dir / "params.json").write_text(
        json.dumps(params, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {out_dir / (stem + '_320x240.png')}")
    print(f"wrote {out_dir / (stem + '_640x480_2x.png')}")
    print(f"wrote {out_dir / (stem + '.DAT')} ({art_style.WIDTH * art_style.HEIGHT // 2} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
