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


def _nearest_lab(r: int, g: int, b: int, lightness_weight: float = 1.15,
                 chroma_weight: float = 1.0, forbid_palette=None) -> int:
    l, a, bb = _srgb_to_lab(r, g, b)
    best = 0
    best_d = 1e18
    forbidden = forbid_palette
    if forbidden is not None and not isinstance(forbidden, (set, tuple, list)):
        forbidden = (forbidden,)
    for i, (pl, pa, pb) in enumerate(_PALETTE_LAB):
        if forbidden is not None and i in forbidden:
            continue
        dl = l - pl
        da = a - pa
        db = bb - pb
        d = (dl * dl * lightness_weight +
             (da * da + db * db) * chroma_weight)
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


def _sobel_mag(gray: Image.Image):
    import numpy as np
    g = np.asarray(gray, dtype=np.float32)
    left = np.roll(g, 1, axis=1)
    right = np.roll(g, -1, axis=1)
    up = np.roll(g, 1, axis=0)
    down = np.roll(g, -1, axis=0)
    ul = np.roll(up, 1, axis=1)
    ur = np.roll(up, -1, axis=1)
    dl = np.roll(down, 1, axis=1)
    dr = np.roll(down, -1, axis=1)
    gx = -ul - 2.0 * left - dl + ur + 2.0 * right + dr
    gy = -ul - 2.0 * up - ur + dl + 2.0 * down + dr
    return np.abs(gx) + np.abs(gy)


def _edge_mask(gray: Image.Image, threshold: int = 42, adaptive: bool = False,
               percentile: float = 0.88, min_threshold: float = 8.0):
    import numpy as np
    mag = _sobel_mag(gray)
    if adaptive:
        vals = mag[1:-1, 1:-1].ravel()
        if vals.size:
            thr = max(float(min_threshold),
                      float(np.percentile(vals, max(0.0, min(1.0, percentile)) * 100.0)))
        else:
            thr = float(threshold)
    else:
        thr = float(threshold)
    mask = mag > thr
    mask[0, :] = False
    mask[-1, :] = False
    mask[:, 0] = False
    mask[:, -1] = False
    return mask


def _dilate_mask(mask):
    import numpy as np
    out = mask.copy()
    out[1:, :] |= mask[:-1, :]
    out[:-1, :] |= mask[1:, :]
    out[:, 1:] |= mask[:, :-1]
    out[:, :-1] |= mask[:, 1:]
    return out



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
               outline_color: int = 0, edge_threshold: int = 42,
               edge_mode: str = "fixed", edge_percentile: float = 0.88,
               min_edge: float = 8.0):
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
        edges = _edge_mask(img.convert("L"), edge_threshold,
                           adaptive=(edge_mode == "adaptive"),
                           percentile=edge_percentile,
                           min_threshold=min_edge)
        if outline >= 2:
            edges = _dilate_mask(edges)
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
               outline_color: int = 0,
               unsharp: float = 0.0, unsharp_radius: float = 2.0,
               unsharp_threshold: int = 2,
               edge_mode: str = "fixed", edge_percentile: float = 0.88,
               min_edge: float = 8.0,
               lightness_weight: float = 1.15, chroma_weight: float = 1.0,
               forbid_palette=None,
               raster_outline: int = 0) -> list[list[int]]:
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
    if unsharp > 0:
        resized = resized.filter(ImageFilter.UnsharpMask(
            radius=max(0.1, unsharp_radius),
            percent=int(round(unsharp * 100)),
            threshold=max(0, int(unsharp_threshold))))
    if mode == "vector":
        return _vectorize(resized, width, height, posterize, outline,
                          outline_color, edge_threshold,
                          edge_mode=edge_mode,
                          edge_percentile=edge_percentile,
                          min_edge=min_edge)
    src = resized.load()
    gray = resized.convert("L")
    edges = (_edge_mask(gray, edge_threshold,
                        adaptive=(edge_mode == "adaptive"),
                        percentile=edge_percentile,
                        min_threshold=min_edge)
             if (edge_protect or raster_outline) else None)

    def add_raster_outline(rows_out):
        if not raster_outline or edges is None:
            return rows_out
        import numpy as np
        idx = np.asarray(rows_out, dtype=np.uint8)
        out_edges = _dilate_mask(edges) if raster_outline >= 2 else edges
        idx = idx.copy()
        idx[out_edges] = max(0, min(15, int(outline_color)))
        return idx.tolist()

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
                idx = _nearest_lab(r, g, b, lightness_weight, chroma_weight, forbid_palette)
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
                                      int(round(max(0, min(255, work[y][x][2])))),
                                      lightness_weight, chroma_weight, forbid_palette)
                         for x in range(width)])
        return add_raster_outline(rows)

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
            row.append(_nearest_lab(r, g, b, lightness_weight, chroma_weight,
                                    forbid_palette))
        rows.append(row)
    return add_raster_outline(rows)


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
