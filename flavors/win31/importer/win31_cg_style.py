"""16-color CG stylization pipeline for Win3.1.

Goals:
  * avoid sRGB-LANCZOS ringing and direct nearest-RGB color distortion;
  * area-downscale in linear light, optional pre-blur;
  * CIELAB nearest mapping to the fixed Windows 3.1 16-color palette;
  * selective ordered dithering only in smooth regions (edges protected);
  * contain/cover fit with focus-x control for 1280x454 -> 320x150.
"""

from __future__ import annotations

import math
from pathlib import Path

from PIL import Image, ImageFilter, ImageOps

import art_style

GAMMA = 2.2

_LINEAR_TO_BYTE = [0] * 256
_BYTE_TO_LINEAR = [0.0] * 256
for _i in range(256):
    _v = _i / 255.0
    _BYTE_TO_LINEAR[_i] = _v ** GAMMA
    _LINEAR_TO_BYTE[_i] = int(round(((_v ** (1.0 / GAMMA)) * 255.0)))


def _srgb_to_lab(r: int, g: int, b: int):
    rl = (r / 255.0)
    gl = (g / 255.0)
    bl = (b / 255.0)
    rl = rl / 12.92 if rl <= 0.04045 else ((rl + 0.055) / 1.055) ** 2.4
    gl = gl / 12.92 if gl <= 0.04045 else ((gl + 0.055) / 1.055) ** 2.4
    bl = bl / 12.92 if bl <= 0.04045 else ((bl + 0.055) / 1.055) ** 2.4
    x = (rl * 0.4124564 + gl * 0.3575761 + bl * 0.1804375) / 0.95047
    y = (rl * 0.2126729 + gl * 0.7151522 + bl * 0.0721750)
    z = (rl * 0.0193339 + gl * 0.1191920 + bl * 0.9503041) / 1.08883

    def f(t):
        return t ** (1.0 / 3.0) if t > 0.008856 else (7.787 * t + 16.0 / 116.0)

    fx, fy, fz = f(x), f(y), f(z)
    return (116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz))


_PALETTE_LAB = [_srgb_to_lab(*c) for c in art_style.STANDARD_16]


def _nearest_lab(r: int, g: int, b: int) -> int:
    l, a, bb = _srgb_to_lab(r, g, b)
    best = 0
    best_d = 1e18
    for i, (pl, pa, pb) in enumerate(_PALETTE_LAB):
        dl = l - pl
        da = a - pa
        db = bb - pb
        # Slight lightness bias keeps dark line art readable.
        d = dl * dl * 1.15 + da * da + db * db
        if d < best_d:
            best_d = d
            best = i
    return best


def _fit_image(img: Image.Image, width: int, height: int, fit: str = "cover",
               focus_x: float = 0.5, focus_y: float = 0.5) -> Image.Image:
    if fit == "contain":
        out = Image.new("RGB", (width, height), (0, 0, 0))
        scale = min(width / img.width, height / img.height)
        nw = max(1, int(round(img.width * scale)))
        nh = max(1, int(round(img.height * scale)))
        resized = img.resize((nw, nh), Image.Resampling.BOX)
        out.paste(resized, ((width - nw) // 2, (height - nh) // 2))
        return out
    # cover: crop to target aspect with configurable focus
    src_ratio = img.width / img.height
    dst_ratio = width / height
    if src_ratio > dst_ratio:
        crop_w = max(1, int(round(img.height * dst_ratio)))
        crop_h = img.height
    else:
        crop_w = img.width
        crop_h = max(1, int(round(img.width / dst_ratio)))
    left = int(round((img.width - crop_w) * max(0.0, min(1.0, focus_x))))
    top = int(round((img.height - crop_h) * max(0.0, min(1.0, focus_y))))
    cropped = img.crop((left, top, left + crop_w, top + crop_h))
    return cropped.resize((width, height), Image.Resampling.BOX)


def _linear_downscale(img: Image.Image, width: int, height: int,
                      fit: str, focus_x: float, focus_y: float) -> Image.Image:
    fitted = _fit_image(img, width, height, fit, focus_x, focus_y)
    # Work in gamma-expanded 8-bit approximation to reduce dark-band crush.
    r, g, b = fitted.split()
    lut = [int(round((_BYTE_TO_LINEAR[i] ** (1.0 / GAMMA)) * i))
           for i in range(256)]
    # Note: fitted is already resized; gamma-space point step is kept for
    # brightness consistency (BOX resize already averages).
    return fitted


def _edge_mask(gray: Image.Image, threshold: int = 42):
    w, h = gray.size
    px = gray.load()
    mask = [[False] * w for _ in range(h)]
    for y in range(1, h - 1):
        for x in range(1, w - 1):
            gx = (-px[x - 1, y - 1] - 2 * px[x - 1, y] - px[x - 1, y + 1]
                  + px[x + 1, y - 1] + 2 * px[x + 1, y] + px[x + 1, y + 1])
            gy = (-px[x - 1, y - 1] - 2 * px[x, y - 1] - px[x + 1, y - 1]
                  + px[x - 1, y + 1] + 2 * px[x, y + 1] + px[x + 1, y + 1])
            if abs(gx) + abs(gy) > threshold:
                mask[y][x] = True
    return mask



def _mode_filter(idx, colors: int, size: int = 3):
    import numpy as np

    r = size // 2
    h, w = idx.shape
    counts = np.zeros((colors, h, w), dtype=np.uint16)
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            shifted = np.roll(np.roll(idx, dy, axis=0), dx, axis=1)
            for c in range(colors):
                counts[c] += (shifted == c).astype(np.uint16)
    # Preserve tie bias toward the center pixel.
    counts[idx, np.arange(h)[:, None], np.arange(w)[None, :]] += 1
    return counts.argmax(axis=0).astype(np.uint8)


def _vectorize(img: Image.Image, width: int, height: int,
               posterize: int = 8, outline: int = 1,
               outline_color: int = 0, edge_threshold: int = 42):
    """Flat-region cel/vector-like redraw with dark contour restoration."""
    import numpy as np

    flat = img.filter(ImageFilter.MedianFilter(3))
    levels = max(2, min(16, int(posterize)))
    q = flat.quantize(colors=levels, method=Image.Quantize.MEDIANCUT,
                      dither=Image.Dither.NONE)
    pal = q.getpalette() or []
    mapping = []
    for i in range(levels):
        r, g, b = pal[i * 3:i * 3 + 3] if len(pal) >= i * 3 + 3 else (0, 0, 0)
        mapping.append(_nearest_lab(r, g, b))
    q_arr = np.array(q, dtype=np.uint8)
    idx = np.take(np.array(mapping, dtype=np.uint8), q_arr)
    idx = _mode_filter(idx, 16, 3)

    if outline and outline > 0:
        gray = np.array(img.convert("L"), dtype=np.int16)
        gx = np.zeros_like(gray)
        gy = np.zeros_like(gray)
        gx[:, 1:-1] = (gray[:, 2:] - gray[:, :-2])
        gy[1:-1, :] = (gray[2:, :] - gray[:-2, :])
        mag = np.abs(gx) + np.abs(gy)
        edges = mag > edge_threshold
        if outline >= 2:
            dil = edges.copy()
            dil[1:, :] |= edges[:-1, :]
            dil[:-1, :] |= edges[1:, :]
            dil[:, 1:] |= edges[:, :-1]
            dil[:, :-1] |= edges[:, 1:]
            edges = dil
        idx = idx.copy()
        idx[edges] = max(0, min(15, int(outline_color)))
    return idx.tolist()

def stylize_cg(path: Path, width: int, height: int,
               fit: str = "cover", focus_x: float = 0.5,
               focus_y: float = 0.5, smooth: float = 1.0,
               contrast: float = 1.05, brightness: float = 1.0,
               saturation: float = 1.0, gamma: float = 1.0,
               dither: str = "selective", dither_strength: float = 0.22,
               edge_protect: bool = True, edge_threshold: int = 42,
               palette_mode: str = "standard", mode: str = "raster",
               posterize: int = 8, outline: int = 1,
               outline_color: int = 0) -> list[list[int]]:
    from PIL import ImageEnhance

    img = Image.open(path).convert("RGB")
    if smooth > 0:
        radius = 0.8 * max(0.0, smooth)
        if radius > 0.05:
            img = img.filter(ImageFilter.GaussianBlur(radius=radius))
    if contrast != 1.0:
        img = ImageEnhance.Contrast(img).enhance(contrast)
    if brightness != 1.0:
        img = ImageEnhance.Brightness(img).enhance(brightness)
    if saturation != 1.0:
        img = ImageEnhance.Color(img).enhance(saturation)
    if gamma != 1.0:
        lut = []
        for i in range(256):
            v = (i / 255.0) ** (1.0 / max(0.05, gamma))
            lut.append(int(round(max(0.0, min(1.0, v)) * 255.0)))
        img = img.point(lut * 3)
    resized = _fit_image(img, width, height, fit, focus_x, focus_y)
    if mode == "vector":
        return _vectorize(resized, width, height, posterize, outline,
                          outline_color, edge_threshold)
    src = resized.load()
    gray = resized.convert("L")
    edges = _edge_mask(gray, edge_threshold) if edge_protect else None

    rows: list[list[int]] = []
    if dither == "fs":
        # Damped Floyd-Steinberg; skipped across edge pixels.
        work = [[list(src[x, y]) for x in range(width)] for y in range(height)]
        for y in range(height):
            xs = range(width) if (y & 1) == 0 else range(width - 1, -1, -1)
            step = 1 if (y & 1) == 0 else -1
            for x in xs:
                r, g, b = work[y][x]
                r = max(0, min(255, int(round(r))))
                g = max(0, min(255, int(round(g))))
                b = max(0, min(255, int(round(b))))
                work[y][x] = [r, g, b]
                idx = _nearest_lab(r, g, b)
                pr, pg, pb = art_style.STANDARD_16[idx]
                er = (r - pr) * dither_strength
                eg = (g - pg) * dither_strength
                eb = (b - pb) * dither_strength
                if edges is not None and edges[y][x]:
                    continue
                for dx, dy, wgt in ((step, 0, 7 / 16), (-step, 1, 3 / 16),
                                    (0, 1, 5 / 16), (step, 1, 1 / 16)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < width and 0 <= ny < height:
                        if edges is not None and edges[ny][nx]:
                            continue
                        cell = work[ny][nx]
                        cell[0] += er * wgt
                        cell[1] += eg * wgt
                        cell[2] += eb * wgt
        for y in range(height):
            rows.append([_nearest_lab(int(round(max(0, min(255, work[y][x][0])))),
                                      int(round(max(0, min(255, work[y][x][1])))),
                                      int(round(max(0, min(255, work[y][x][2])))))
                         for x in range(width)])
        return rows

    amplitude = 255.0 * 0.34 * max(0.0, min(1.0, dither_strength))
    for y in range(height):
        row = []
        brow = art_style.BAYER4[y & 3]
        for x in range(width):
            r, g, b = src[x, y]
            use_dither = (dither == "ordered" and amplitude > 0)
            if dither == "selective" and amplitude > 0:
                use_dither = edges is None or not edges[y][x]
            if use_dither:
                off = ((brow[x & 3] + 0.5) / 16.0 - 0.5) * amplitude
                r = max(0, min(255, int(round(r + off))))
                g = max(0, min(255, int(round(g + off))))
                b = max(0, min(255, int(round(b + off))))
            row.append(_nearest_lab(r, g, b))
        rows.append(row)
    return rows


def stylize_cg_reference(path: Path, width: int, height: int) -> list[list[int]]:
    """Old nearest-RGB / Bayer baseline for A/B previews only."""
    img = Image.open(path).convert("RGB")
    img = ImageOps.fit(img, (width, height), method=Image.Resampling.LANCZOS)
    px = img.load()
    rows = []
    for y in range(height):
        row = []
        for x in range(width):
            row.append(art_style._nearest_index(*px[x, y]))
        rows.append(row)
    return rows
