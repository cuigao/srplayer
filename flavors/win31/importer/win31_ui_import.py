"""Import and stylize SR original UI/CG assets for the Win3.1 port.

All outputs are local pack data (never committed): 320x150 CG frames, a
bottom 320x90 score-panel + staff overlay, and small masked note/clef/lamp
sprites.  When original assets are absent, procedural 16-color fallbacks are
generated so demo tests remain self-contained.
"""

from __future__ import annotations

import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageOps

import art_style
import win31_cg_style

BOTTOM_W, BOTTOM_H = 320, 90
PANEL_W = 67
SHEET_W = BOTTOM_W - PANEL_W
CG_W, CG_H = 320, 150
NOTE_W, NOTE_H = 12, 26
CLEF_W, CLEF_H = 22, 58
LAMP_W, LAMP_H = 12, 14

NOTE_SPRITE_BY_COLUMN = [0, 1, 2, 3, 8, 7, 6, 5, 3, 8]
NOTE_Y_BY_COLUMN = [43, 38, 33, 27, 32, 27, 21, 16, 27, 32]


def _quantize_pil(img: Image.Image, w: int, h: int, dither: float = 0.0,
                  contrast: float = 1.0, saturation: float = 1.0) -> list[list[int]]:
    from PIL import ImageEnhance

    img = img.convert("RGB").resize((w, h), Image.Resampling.LANCZOS)
    if contrast != 1.0:
        img = ImageEnhance.Contrast(img).enhance(contrast)
    if saturation != 1.0:
        img = ImageEnhance.Color(img).enhance(saturation)
    px = img.load()
    amp = 255.0 * 0.34 * max(0.0, min(1.0, dither))
    rows = []
    for y in range(h):
        row = []
        brow = art_style.BAYER4[y & 3]
        for x in range(w):
            r, g, b = px[x, y]
            if amp:
                off = ((brow[x & 3] + 0.5) / 16.0 - 0.5) * amp
                r = max(0.0, min(255.0, r + off))
                g = max(0.0, min(255.0, g + off))
                b = max(0.0, min(255.0, b + off))
            row.append(art_style._nearest_index(r, g, b))
        rows.append(row)
    return rows


def _sprite_record(rows: list[list[int]], mask: list[list[bool]],
                   w: int, h: int) -> bytes:
    color = art_style.pack4bpp(rows, bottom_up=False)
    mask_rowbytes = (w + 7) // 8
    mask_bytes = bytearray(mask_rowbytes * h)
    for y in range(h):
        for x in range(w):
            if mask[y][x]:
                mask_bytes[y * mask_rowbytes + (x >> 3)] |= 1 << (7 - (x & 7))
    return bytes(color) + bytes(mask_bytes)


def _texture_rgba_to_sprite(path: Path, w: int, h: int,
                            mask_threshold: int = 64) -> bytes:
    im = Image.open(path).convert("RGBA")
    alpha = im.split()[3].resize((w, h), Image.Resampling.LANCZOS)
    rgb = im.convert("RGB").resize((w, h), Image.Resampling.LANCZOS)
    rows = _quantize_pil(rgb, w, h, dither=0.0, contrast=1.05, saturation=1.05)
    apx = alpha.load()
    mask = [[apx[x, y] > mask_threshold for x in range(w)] for y in range(h)]
    return _sprite_record(rows, mask, w, h)


def _fallback_bottom() -> list[list[int]]:
    rows = [[0] * BOTTOM_W for _ in range(BOTTOM_H)]
    for y in range(BOTTOM_H):
        for x in range(BOTTOM_W):
            order = art_style.BAYER4[y & 3][x & 3]
            if x < PANEL_W:
                # Wood/gold border, burgundy labels, dark digits box, stone gauge box.
                gold = (x + y) % 4
                border_col = 11 if gold == 0 else (3 if gold in (1, 2) else 1)
                if x < 3 or x >= PANEL_W - 3 or y < 3 or y >= BOTTOM_H - 3:
                    idx = border_col
                elif x == 3 or x == PANEL_W - 4:
                    idx = 0
                elif y < 4:
                    idx = border_col
                elif y < 17:
                    # decorative top medallion / wood band
                    if 5 <= y <= 15 and 11 <= x <= 55:
                        dx = (x - 33) / 22.0
                        dy = (y - 10) / 5.0
                        if dx * dx + dy * dy <= 1.0:
                            idx = 11 if order > 5 else 3
                            if y == 6 and 22 <= x <= 44:
                                idx = 15
                        else:
                            idx = 1
                    else:
                        idx = border_col
                elif y < 30:
                    idx = 1
                    if y == 17 or y == 29:
                        idx = 5
                elif y < 42:
                    if x <= 5 or x >= 61 or y == 30 or y == 41:
                        idx = 8
                    else:
                        idx = 4 if order > 4 else 0
                elif y < 53:
                    idx = 1
                    if y == 42 or y == 52:
                        idx = 5
                elif y < 83:
                    if x <= 5 or x >= 61 or y == 53 or y == 82:
                        idx = 7 if (x + y) % 2 == 0 else 8
                    else:
                        if order < 2:
                            idx = 0
                        elif order < 5:
                            idx = 8
                        else:
                            idx = 7
                else:
                    idx = border_col
            else:
                sx = x - PANEL_W
                if y < 3:
                    idx = 11 if order > 5 else 3
                elif y >= 87:
                    idx = 11 if order > 5 else 3
                else:
                    # Clean parchment with subtle 16-color texture.
                    if order < 1:
                        idx = 8
                    elif order > 14:
                        idx = 15
                    else:
                        idx = 7
                    # Five staff lines (original 63/95/127/159/191 -> /3).
                    if y in (21, 22, 32, 33, 42, 43, 53, 54, 64, 65):
                        if sx >= 1:
                            idx = 3 if y in (21, 32, 42, 53, 64) else 1
                    # Two vertical bar lines + red pin near the left staff start.
                    if sx in (24, 25) and 17 <= y <= 86:
                        idx = 3 if sx == 24 else 1
                    if 22 <= sx <= 27 and 1 <= y <= 6:
                        dx = (sx - 24.5) / 2.6
                        dy = (y - 3.5) / 2.6
                        if dx * dx + dy * dy <= 1.0:
                            idx = 9 if not (sx == 23 and y == 2) else 15
            rows[y][x] = idx
    return rows


def _write_bottom(out_dir: Path, ui_dir: Path | None) -> str:
    # Directly downscaling the ornate original textures to 67x90/253x90 at 16
    # colors produced noisy neon speckle in the VM; keep the original layout
    # and palette language but redraw crisp pixel art.
    art_style.write_raw4(out_dir / "BOTTOM.DAT", _fallback_bottom())
    return "stylized" if ui_dir is not None else "fallback"


def _redraw_note(index: int) -> bytes:
    # 5 bright color families x 2 stem orientations, hand redrawn at 12x26.
    colors = [
        (9, 1, 15),   # red / maroon / white
        (11, 3, 15),  # yellow / olive / white
        (10, 2, 15),  # lime / green / white
        (12, 4, 15),  # blue / navy / white
        (13, 5, 15),  # fuchsia / purple / white
    ]
    body, shadow, hi = colors[index % 5]
    head_bottom = index < 5
    w, h = NOTE_W, NOTE_H
    img = [[-1] * w for _ in range(h)]  # -1 transparent
    # oval head: center (5, 19) bottom or (5, 6) top
    cy = 19 if head_bottom else 6
    cx = 5
    for y in range(h):
        for x in range(w):
            dx = (x - cx) / 5.2
            dy = (y - cy) / 5.2
            if dx * dx + dy * dy <= 1.0:
                img[y][x] = body
    # 2px colored stem with dark side
    sx0 = 8 if head_bottom else 9
    sy0, sy1 = (1, 20) if head_bottom else (5, 24)
    for y in range(sy0, sy1 + 1):
        img[y][sx0] = body
        if sx0 + 1 < w:
            img[y][sx0 + 1] = shadow
    # head shading: highlight top-left, shadow bottom-right
    for y in range(h):
        for x in range(w):
            if img[y][x] == body:
                if abs(x - cx) <= 5 and abs(y - cy) <= 5:
                    if x <= cx - 2 and y <= cy - 2:
                        img[y][x] = hi
                    elif x >= cx + 2 or y >= cy + 2:
                        img[y][x] = shadow
    # restore outline / bright rim on stem top
    img[sy0][sx0] = hi
    # 1px black outline around all opaque pixels (4-neighbour + corners)
    out = [[-1] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            if img[y][x] >= 0:
                out[y][x] = img[y][x]
                continue
            near = False
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h and img[ny][nx] >= 0:
                        near = True
            if near:
                out[y][x] = 0
    rows = [[0 if v < 0 else v for v in row] for row in out]
    mask = [[v >= 0 for v in row] for row in out]
    return _sprite_record(rows, mask, w, h)


def _write_notes(out_dir: Path, ui_dir: Path | None) -> str:
    data = bytearray()
    for idx in range(10):
        data.extend(_redraw_note(idx))
    (out_dir / "NOTE.DAT").write_bytes(bytes(data))
    return "redrawn"


def _fallback_clef() -> bytes:
    rows = [[0] * CLEF_W for _ in range(CLEF_H)]
    mask = [[False] * CLEF_W for _ in range(CLEF_H)]
    # Simple stylized treble-ish spiral + stem.
    im = Image.new("L", (CLEF_W, CLEF_H), 0)
    dr = ImageDraw.Draw(im)
    dr.line((10, 4, 10, 54), fill=255, width=2)
    dr.arc((2, 4, 18, 20), 20, 330, fill=255, width=2)
    dr.arc((1, 18, 19, 38), 250, 140, fill=255, width=2)
    dr.arc((2, 34, 18, 52), 200, 100, fill=255, width=2)
    px = im.load()
    for y in range(CLEF_H):
        for x in range(CLEF_W):
            if px[x, y] > 128:
                mask[y][x] = True
                rows[y][x] = 0
    return _sprite_record(rows, mask, CLEF_W, CLEF_H)


def _write_clef(out_dir: Path, ui_dir: Path | None) -> str:
    if ui_dir is not None:
        path = ui_dir / "textures" / "clef.png"
        if path.is_file():
            (out_dir / "CLEF.DAT").write_bytes(
                _texture_rgba_to_sprite(path, CLEF_W, CLEF_H, 64))
            return "original"
    (out_dir / "CLEF.DAT").write_bytes(_fallback_clef())
    return "fallback"


def _redraw_lamp_frame(bright: bool) -> bytes:
    w, h = LAMP_W, LAMP_H
    img = [[-1] * w for _ in range(h)]
    cx, cy = 5.5, 6.5
    for y in range(h):
        for x in range(w):
            dx = (x - cx) / 5.3
            dy = (y - cy) / 6.2
            d = dx * dx + dy * dy
            if d <= 1.0:
                if d > 0.62:
                    img[y][x] = 11 if bright else 3   # gold bezel
                elif d > 0.38:
                    img[y][x] = 1 if bright else 0   # bezel shadow
                else:
                    img[y][x] = 9 if bright else 1   # red body
            if bright and d <= 0.36:
                if x <= 5 and y <= 6:
                    img[y][x] = 11
                if x <= 4 and y <= 5:
                    img[y][x] = 15
    # black outline
    out = [[-1] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            if img[y][x] >= 0:
                out[y][x] = img[y][x]
                continue
            near = False
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h and img[ny][nx] >= 0:
                        near = True
            if near:
                out[y][x] = 0
    rows = [[0 if v < 0 else v for v in row] for row in out]
    mask = [[v >= 0 for v in row] for row in out]
    return _sprite_record(rows, mask, w, h)


def _write_lamp(out_dir: Path, ui_dir: Path | None) -> str:
    data = _redraw_lamp_frame(False) + _redraw_lamp_frame(True)
    (out_dir / "LAMP.DAT").write_bytes(data)
    return "redrawn"


def _fallback_cg() -> list[list[int]]:
    rows = []
    horizon = 100
    for y in range(CG_H):
        row = []
        for x in range(CG_W):
            order = (art_style.BAYER4[y & 3][x & 3] + 0.5) / 16.0
            if y < horizon:
                t = y / float(horizon)
                idx = 12 if t * 0.55 + (order - 0.5) * 0.28 < 0.28 else 4
                if y > 50 and (order > 0.62):
                    idx = 6
                if ((x + y * 3) % 47 == 0) and ((y + x) % 7 in (0, 1, 2)):
                    idx = 14 if order > 0.45 else 7
                dx, dy = x - 238, y - 48
                if dx * dx + dy * dy < 22 * 22:
                    idx = 11 if order > 0.35 else 3
            elif y < horizon + 12:
                idx = 7 if order > 0.45 else 6
            else:
                v = (y - horizon) / float(CG_H - horizon)
                if x < 92:
                    idx = 6 if order > 0.35 else 4
                elif v + (order - 0.5) * 0.35 > 0.5:
                    idx = 3 if order > 0.5 else 2
                else:
                    idx = 8 if order > 0.45 else 0
            row.append(idx)
        rows.append(row)
    return rows


def build_ui(out_dir: Path, ui_dir: Path | None) -> dict:
    out_dir.mkdir(parents=True, exist_ok=True)
    bottom = _write_bottom(out_dir, ui_dir)
    notes = _write_notes(out_dir, ui_dir)
    clef = _write_clef(out_dir, ui_dir)
    lamp = _write_lamp(out_dir, ui_dir)
    return {
        "bottom_source": bottom,
        "note_source": notes,
        "clef_source": clef,
        "lamp_source": lamp,
    }


def build_cgs(out_dir: Path, song_dir: Path, meta: dict,
              max_seconds: float, dither: float, contrast: float,
              cg_options: dict | None = None,
              cg_overrides: dict | None = None) -> dict:
    bg = meta.get("background") or {}
    anime_rel = (bg.get("anime") or "").strip()
    anime_path = song_dir / anime_rel if anime_rel else song_dir / "bg" / "anime.json"
    events = []
    if anime_path.is_file():
        try:
            anime = json.loads(anime_path.read_text(encoding="utf-8-sig"))
        except Exception:
            anime = {}
        for item in anime.get("events") or []:
            if item.get("type") != "bgpic":
                continue
            image = (item.get("image") or "").replace("\\", "/").strip()
            if not image:
                continue
            try:
                sec = float(item.get("time", 0.0))
            except (TypeError, ValueError):
                sec = 0.0
            if max_seconds > 0 and sec > max_seconds:
                continue
            path = song_dir / image
            if not path.is_file():
                continue
            events.append((max(0, int(round(sec * 1000.0))), image,
                           int(item.get("transition", 0) or 0), path))
    events.sort(key=lambda e: e[0])
    # Remove consecutive exact duplicates (same time/image/transition).
    filtered = []
    for ev in events:
        if filtered and ev[0] == filtered[-1][0] and ev[1] == filtered[-1][1]:
            continue
        filtered.append(ev)
    events = filtered

    images: dict[str, int] = {}
    image_order: list[Path] = []
    script_lines = []
    if events:
        for idx, (time_ms, _image, transition, path) in enumerate(events):
            key = str(path)
            if key not in images:
                images[key] = len(image_order)
                image_order.append(path)
            cg_index = images[key]
            name = f"CG{cg_index:02d}.DAT"
            if idx == 0 and time_ms > 0:
                script_lines.append((0, name, transition))
            script_lines.append((time_ms, name, transition))
        base_params = {
            "fit": "cover", "focus_x": 0.5, "focus_y": 0.5,
            "smooth": 1.0, "contrast": contrast, "brightness": 1.0,
            "saturation": 1.0, "gamma": 1.0,
            "dither": "selective", "dither_strength": 0.22,
            "edge_protect": True, "edge_threshold": 42,
            "mode": "raster", "posterize": 8, "outline": 1,
            "outline_color": 0,
        }
        if cg_options:
            base_params.update(cg_options)
        # Keep the selected image path -> relative path mapping for overrides.
        path_to_rel = {}
        for _t, rel, _tr, pth in events:
            path_to_rel.setdefault(str(pth), rel)
        for cg_index, path in enumerate(image_order):
            params = dict(base_params)
            rel = path_to_rel.get(str(path), path.name)
            if cg_overrides:
                ov = cg_overrides.get(rel) or cg_overrides.get(path.name)
                if isinstance(ov, dict):
                    params.update(ov)
            rows = win31_cg_style.stylize_cg(path, CG_W, CG_H, **params)
            art_style.write_raw4(out_dir / f"CG{cg_index:02d}.DAT", rows)
    if not image_order:
        art_style.write_raw4(out_dir / "CG00.DAT", _fallback_cg())
        image_order = [Path("procedural")]
        script_lines = [(0, "CG00.DAT", 0)]

    with (out_dir / "CG.SCR").open("w", encoding="ascii", newline="\n") as handle:
        for time_ms, name, transition in script_lines:
            handle.write(f"{time_ms},{name},{transition}\n")
    return {
        "cg_images": len(image_order),
        "cg_events": len(script_lines),
        "cg_source": "anime" if events else "fallback",
    }

CARD_W, CARD_H = 176, 72


def _fallback_card() -> list[list[int]]:
    rows = []
    for y in range(CARD_H):
        row = []
        for x in range(CARD_W):
            order = art_style.BAYER4[y & 3][x & 3]
            idx = 4 if order > 5 else 0
            if y < 3 or y >= CARD_H - 3 or x < 3 or x >= CARD_W - 3:
                idx = 11 if (x + y) % 4 == 0 else (3 if (x + y) % 4 == 1 else 1)
            elif 20 <= y <= 52 and 30 <= x <= CARD_W - 31:
                idx = 4 if order > 6 else 0
            row.append(idx)
        rows.append(row)
    return rows


def build_card(out_dir: Path, song_dir: Path, meta: dict) -> dict:
    bg = meta.get("background") or {}
    candidates = []
    for lang in ("en", "zh", "ja"):
        for pattern in (f"bg/songtitle_{lang}.png", f"bg/songname_{lang}.png",
                        f"bg/songbg_{lang}.png"):
            candidates.append(song_dir / pattern)
    base = (bg.get("base") or "").strip()
    if base:
        candidates.append(song_dir / base)
    for path in candidates:
        if path.is_file():
            rows = win31_cg_style.stylize_cg(
                path, CARD_W, CARD_H, fit="cover", smooth=0.5,
                contrast=1.05, saturation=1.1, dither="selective",
                dither_strength=0.15, edge_threshold=42)
            art_style.write_raw4(out_dir / "CARD.DAT", rows)
            return {"card_source": "original"}
    art_style.write_raw4(out_dir / "CARD.DAT", _fallback_card())
    return {"card_source": "fallback"}

