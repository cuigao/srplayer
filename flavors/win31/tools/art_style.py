"""Low-color art stylization helpers for the Win3.1 port.

Target format:
  * internal canvas 320x240, 4bpp packed (160 bytes/row, 38,400 bytes total)
  * Windows 3.1 standard 16-color palette (fixed, no custom palette needed)
  * ordered Bayer 4x4 dithering for gradients/shading

Raw .DAT files are stored bottom-up (DIB order): the first byte belongs to
screen row 239 and the high nibble is the left pixel.
"""

from __future__ import annotations

from pathlib import Path
from typing import Iterable

WIDTH = 320
HEIGHT = 240

# Windows 3.1 standard 16-color palette (RGB).
STANDARD_16: list[tuple[int, int, int]] = [
    (0, 0, 0),        # 0  black
    (128, 0, 0),      # 1  maroon
    (0, 128, 0),      # 2  green
    (128, 128, 0),    # 3  olive
    (0, 0, 128),      # 4  navy
    (128, 0, 128),    # 5  purple
    (0, 128, 128),    # 6  teal
    (192, 192, 192),  # 7  silver
    (128, 128, 128),  # 8  gray
    (255, 0, 0),      # 9  red
    (0, 255, 0),      # 10 lime
    (255, 255, 0),    # 11 yellow
    (0, 0, 255),      # 12 blue
    (255, 0, 255),    # 13 fuchsia
    (0, 255, 255),    # 14 aqua
    (255, 255, 255),  # 15 white
]

BAYER4 = [
    [0, 8, 2, 10],
    [12, 4, 14, 6],
    [3, 11, 1, 9],
    [15, 7, 13, 5],
]


def _nearest_index(r: float, g: float, b: float) -> int:
    best = 0
    best_dist = 1 << 30
    for i, (pr, pg, pb) in enumerate(STANDARD_16):
        dr = r - pr
        dg = g - pg
        db = b - pb
        dist = dr * dr + dg * dg + db * db
        if dist < best_dist:
            best_dist = dist
            best = i
    return best


def demo_indexes(width: int = WIDTH, height: int = HEIGHT) -> list[list[int]]:
    """Procedural 16-color demo background (no copyrighted assets)."""
    rows: list[list[int]] = []
    horizon = int(height * 0.58)
    for y in range(height):
        row = []
        for x in range(width):
            order = (BAYER4[y & 3][x & 3] + 0.5) / 16.0
            if y < horizon:
                t = y / float(horizon)
                if t < 0.55:
                    # Night sky: navy -> blue dithered bands.
                    idx = 12 if t * 0.55 + (order - 0.5) * 0.28 > 0.18 else 4
                else:
                    # Blue -> teal near horizon.
                    v = (t - 0.55) / 0.45
                    idx = 6 if v + (order - 0.5) * 0.35 > 0.5 else 12
                # A few rain streaks.
                if ((x + y * 3) % 47 == 0) and ((y + x) % 7 in (0, 1, 2)):
                    idx = 14 if order > 0.45 else 7
                # Low sun/moon block.
                dx = x - 238
                dy = y - 72
                if dx * dx + dy * dy < 28 * 28:
                    idx = 11 if order > 0.35 else 3
            elif y < horizon + 18:
                # Bright horizon strip.
                idx = 7 if order > 0.45 else 6
            else:
                # Ground: olive/green/gray checker dither.
                v = (y - horizon) / float(height - horizon)
                if x < 92:
                    idx = 6 if order > 0.35 else 4
                elif v + (order - 0.5) * 0.4 > 0.55:
                    idx = 3 if order > 0.5 else 2
                else:
                    idx = 8 if order > 0.45 else 0
                if abs((x - 160) + (y - horizon) * 0.5) < 3 and y > horizon + 22:
                    idx = 11 if order > 0.4 else 3
            row.append(idx)
        rows.append(row)
    return rows


def _load_pil_image(path: Path):
    from PIL import Image, ImageEnhance, ImageOps

    img = Image.open(path).convert("RGB")
    img = ImageOps.fit(img, (WIDTH, HEIGHT), method=Image.Resampling.LANCZOS)
    return img, ImageEnhance


def stylize_image_to_size(path: Path, width: int, height: int,
                          dither: float = 0.55, contrast: float = 1.05,
                          brightness: float = 1.0,
                          saturation: float = 0.9) -> list[list[int]]:
    """Load an image, center-cover crop to width x height, map to 16 colors."""
    from PIL import Image, ImageEnhance, ImageOps

    img = Image.open(path).convert("RGB")
    img = ImageOps.fit(img, (width, height), method=Image.Resampling.LANCZOS)
    if contrast != 1.0:
        img = ImageEnhance.Contrast(img).enhance(contrast)
    if brightness != 1.0:
        img = ImageEnhance.Brightness(img).enhance(brightness)
    if saturation != 1.0:
        img = ImageEnhance.Color(img).enhance(saturation)

    src = img.load()
    rows: list[list[int]] = []
    amplitude = 255.0 * 0.34 * max(0.0, min(1.0, dither))
    for y in range(height):
        row = []
        brow = BAYER4[y & 3]
        for x in range(width):
            r, g, b = src[x, y]
            if amplitude:
                offset = ((brow[x & 3] + 0.5) / 16.0 - 0.5) * amplitude
                r = max(0.0, min(255.0, r + offset))
                g = max(0.0, min(255.0, g + offset))
                b = max(0.0, min(255.0, b + offset))
            row.append(_nearest_index(r, g, b))
        rows.append(row)
    return rows


def stylize_image(path: Path, dither: float = 0.55, contrast: float = 1.05,
                  brightness: float = 1.0, saturation: float = 0.9) -> list[list[int]]:
    """Load an image, resize/crop to 320x240, map to the fixed 16 colors."""
    return stylize_image_to_size(path, WIDTH, HEIGHT, dither, contrast,
                                 brightness, saturation)


def pack4bpp(rows: Iterable[Iterable[int]], bottom_up: bool = False) -> bytes:
    """Pack any even-width palette-index rows into 4bpp raw."""
    row_list = [list(r) for r in rows]
    if not row_list:
        raise ValueError("empty index rows")
    width = len(row_list[0])
    if width <= 0 or width % 2 != 0:
        raise ValueError("4bpp rows need a positive even width")
    if any(len(r) != width for r in row_list):
        raise ValueError("ragged index rows")
    if bottom_up:
        row_list = list(reversed(row_list))
    out = bytearray()
    for row in row_list:
        for x in range(0, width, 2):
            hi = row[x] & 0x0F
            lo = row[x + 1] & 0x0F
            out.append((hi << 4) | lo)
    return bytes(out)


def unpack4bpp(data: bytes, bottom_up: bool = False,
               width: int = WIDTH, height: int = HEIGHT) -> list[list[int]]:
    expected = width * height // 2
    if len(data) != expected:
        raise ValueError(f"expected {expected} bytes, got {len(data)}")
    rows = []
    for y in range(height):
        base = y * (width // 2)
        row = []
        for x in range(width // 2):
            byte = data[base + x]
            row.append((byte >> 4) & 0x0F)
            row.append(byte & 0x0F)
        rows.append(row)
    if bottom_up:
        rows.reverse()
    return rows


def indexes_to_pil(rows: list[list[int]], scale: int = 1):
    from PIL import Image

    height = len(rows)
    width = len(rows[0]) if height else 0
    img = Image.new("RGB", (width, height))
    px = img.load()
    for y, row in enumerate(rows):
        for x, idx in enumerate(row):
            px[x, y] = STANDARD_16[idx & 0x0F]
    if scale != 1:
        img = img.resize((width * scale, height * scale),
                         Image.Resampling.NEAREST)
    return img


def save_preview_png(rows: list[list[int]], path: Path, scale: int = 2) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    indexes_to_pil(rows, scale).save(path)


def write_raw4(path: Path, rows: list[list[int]], bottom_up: bool = True) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(pack4bpp(rows, bottom_up=bottom_up))


def save_dither_sheet(base_rows: list[list[int]], path: Path) -> None:
    """Save a 1x source + 2x nearest preview for style review."""
    from PIL import Image

    src = indexes_to_pil(base_rows, 1)
    big = indexes_to_pil(base_rows, 2)
    sheet = Image.new("RGB", (src.width + big.width + 8, max(src.height, big.height)),
                      (0, 0, 0))
    sheet.paste(src, (0, 8))
    sheet.paste(big, (src.width + 8, 0))
    path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(path)
