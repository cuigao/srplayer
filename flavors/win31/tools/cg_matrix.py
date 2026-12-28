"""Local CG screening matrix: show many 16-color styles per CG image.

Outputs (gitignored, default out/win31/cg-matrix/):
  matrix_<stem>.png   labeled grid of variants for one CG
  index.html          browse all matrices + variant parameters
  variant_params.json parameter sets used

Usage:
  python flavors/win31/tools/cg_matrix.py --song ../data/songs/SR01
"""

from __future__ import annotations

import argparse
import html
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont, ImageOps

TOOLS = Path(__file__).resolve().parents[1] / "tools"
IMPORTER = Path(__file__).resolve().parents[1] / "importer"
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(IMPORTER))
import art_style  # noqa: E402
import win31_cg_style as cg  # noqa: E402

W, H = 320, 150
COLS = 3
CELL_W, CELL_H = 320, 150
LABEL_H = 20
PAD = 8


def _font(size: int = 13):
    for p in (r"C:\Windows\Fonts\arial.ttf", r"C:\Windows\Fonts\segoeui.ttf"):
        if Path(p).is_file():
            try:
                return ImageFont.truetype(p, size)
            except Exception:
                pass
    return ImageFont.load_default()


def _event_images(song_dir: Path, max_seconds: float, all_bg: bool):
    bg_dir = song_dir / "bg"
    if all_bg:
        return sorted(bg_dir.glob("*.png"))
    anime_path = bg_dir / "anime.json"
    events = []
    if anime_path.is_file():
        try:
            anime = json.loads(anime_path.read_text(encoding="utf-8-sig"))
        except Exception:
            anime = {}
        for item in anime.get("events") or []:
            if item.get("type") != "bgpic":
                continue
            rel = (item.get("image") or "").replace("\\", "/").strip()
            if not rel:
                continue
            try:
                sec = float(item.get("time", 0.0))
            except (TypeError, ValueError):
                sec = 0.0
            if max_seconds > 0 and sec > max_seconds:
                continue
            path = song_dir / rel
            if path.is_file() and path not in events:
                events.append(path)
    return events


def _base_variants(overrides: dict | None):
    base = {
        "fit": "cover", "focus_x": 0.5, "focus_y": 0.5, "smooth": 1.0,
        "contrast": 1.05, "brightness": 1.0, "saturation": 1.0, "gamma": 1.0,
        "dither": "selective", "dither_strength": 0.22,
        "edge_protect": True, "edge_threshold": 42,
        "mode": "raster", "posterize": 8, "outline": 1, "outline_color": 0,
    }
    variants = []
    if overrides:
        params = dict(base)
        params.update(overrides)
        variants.append(("tuned", params, False))
    variants += [
        ("orig_ref", None, True),
        ("old_lanczos", {"legacy": True}, False),
        ("raster_sel22", dict(base), False),
        ("raster_sel12", {**base, "dither_strength": 0.12}, False),
        ("raster_none", {**base, "dither": "none"}, False),
        ("contain_sel22", {**base, "fit": "contain"}, False),
        ("raster_sel18", {**base, "dither_strength": 0.18}, False),
        ("raster_sel26", {**base, "dither_strength": 0.26}, False),
        ("vector_p6_o0", {**base, "mode": "vector", "posterize": 6,
                          "outline": 0}, False),
        ("vector_p8_o0", {**base, "mode": "vector", "posterize": 8,
                          "outline": 0}, False),
        ("vector_p12_o0", {**base, "mode": "vector", "posterize": 12,
                           "outline": 0}, False),
        ("vector_p6", {**base, "mode": "vector", "posterize": 6,
                       "outline": 1}, False),
        ("vector_p8", {**base, "mode": "vector", "posterize": 8,
                       "outline": 1}, False),
        ("vector_p12", {**base, "mode": "vector", "posterize": 12,
                        "outline": 1}, False),
    ]
    return variants


def _focus_variants(overrides: dict | None):
    base = {
        "fit": "cover", "focus_x": 0.5, "focus_y": 0.5, "smooth": 1.0,
        "contrast": 1.05, "brightness": 1.0, "saturation": 1.0, "gamma": 1.0,
        "dither": "selective", "dither_strength": 0.22,
        "edge_protect": True, "edge_threshold": 42,
        "mode": "raster", "posterize": 8, "outline": 1, "outline_color": 0,
    }
    variants = []
    if overrides:
        p = dict(base)
        p.update(overrides)
        variants.append(("tuned", p, False))
    variants += [
        ("orig_ref", None, True),
        ("raster_sel22", dict(base), False),
        ("raster_none", {**base, "dither": "none"}, False),
        ("raster_fs45", {**base, "dither": "fs", "dither_strength": 0.45}, False),
        ("raster_fs65", {**base, "dither": "fs", "dither_strength": 0.65}, False),
        ("raster_fs80", {**base, "dither": "fs", "dither_strength": 0.80}, False),
        ("raster_unsharp", {**base, "unsharp": 0.8, "smooth": 0.5,
                            "contrast": 1.15, "saturation": 1.1}, False),
        ("raster_unsharp_ol", {**base, "unsharp": 0.8, "smooth": 0.5,
                               "contrast": 1.15, "saturation": 1.1,
                               "edge_mode": "adaptive", "edge_percentile": 0.82,
                               "min_edge": 5, "raster_outline": 1}, False),
        ("raster_lowcontrast", {**base, "unsharp": 1.2, "smooth": 0.3,
                                "contrast": 1.35, "gamma": 0.88,
                                "saturation": 1.2, "edge_threshold": 18,
                                "edge_mode": "adaptive", "edge_percentile": 0.80,
                                "min_edge": 4, "raster_outline": 1}, False),
        ("raster_adaptive_ol", {**base, "smooth": 0.5,
                                "edge_mode": "adaptive", "edge_percentile": 0.85,
                                "min_edge": 6, "raster_outline": 1}, False),
        ("raster_sel22_ol", {**base, "edge_mode": "adaptive",
                             "edge_percentile": 0.88, "min_edge": 12,
                             "raster_outline": 1}, False),
        ("raster_soft_ol", {**base, "smooth": 0.7, "contrast": 1.12,
                            "saturation": 1.08, "edge_mode": "adaptive",
                            "edge_percentile": 0.88, "min_edge": 10,
                            "raster_outline": 1}, False),
        ("raster_unsharp_soft_ol", {**base, "unsharp": 0.5, "smooth": 0.6,
                                    "contrast": 1.15, "saturation": 1.05,
                                    "edge_mode": "adaptive", "edge_percentile": 0.88,
                                    "min_edge": 8, "raster_outline": 1}, False),
        ("raster_fs65_ol", {**base, "dither": "fs", "dither_strength": 0.65,
                            "edge_mode": "adaptive", "edge_percentile": 0.86,
                            "min_edge": 8, "raster_outline": 1}, False),
        ("raster_nored", {**base, "forbid_palette": [9],
                          "saturation": 0.9, "contrast": 1.05}, False),
        ("raster_nored_sel12", {**base, "forbid_palette": [9],
                                "saturation": 0.9, "dither_strength": 0.12}, False),
        ("raster_nored_fs45", {**base, "forbid_palette": [9],
                               "saturation": 0.9, "dither": "fs",
                               "dither_strength": 0.45}, False),
        ("contain_sel22", {**base, "fit": "contain"}, False),
        ("contain_fs55", {**base, "fit": "contain", "dither": "fs",
                          "dither_strength": 0.55}, False),
        ("vector_p8_o0", {**base, "mode": "vector", "posterize": 8,
                          "outline": 0}, False),
        ("vector_p8", {**base, "mode": "vector", "posterize": 8,
                       "outline": 1}, False),
        ("vector_p12", {**base, "mode": "vector", "posterize": 12,
                        "outline": 1}, False),
        ("vector_adapt_p8", {**base, "mode": "vector", "posterize": 8,
                             "outline": 1, "edge_mode": "adaptive",
                             "edge_percentile": 0.84, "min_edge": 5}, False),
        ("vector_adapt_p12", {**base, "mode": "vector", "posterize": 12,
                              "outline": 1, "edge_mode": "adaptive",
                              "edge_percentile": 0.84, "min_edge": 5}, False),
        ("vector_adapt_u", {**base, "mode": "vector", "posterize": 10,
                            "outline": 1, "edge_mode": "adaptive",
                            "edge_percentile": 0.82, "min_edge": 4,
                            "unsharp": 0.7, "smooth": 0.5}, False),
    ]
    return variants


def _focus28_variants(overrides: dict | None):
    base = {
        "fit": "cover", "focus_x": 0.5, "focus_y": 0.5, "smooth": 1.0,
        "contrast": 1.05, "brightness": 1.0, "saturation": 1.0, "gamma": 1.0,
        "dither": "selective", "dither_strength": 0.22,
        "edge_protect": True, "edge_threshold": 42,
        "mode": "raster", "posterize": 8, "outline": 1, "outline_color": 0,
    }
    fs = {**base, "dither": "fs", "dither_strength": 0.65}
    return [
        ("orig_ref", None, True),
        ("raster_fs65", fs, False),
        ("raster_fs65_ol", {**fs, "edge_mode": "adaptive",
                            "edge_percentile": 0.86, "min_edge": 8,
                            "raster_outline": 1, "outline_color": 0}, False),
        ("raster_fs65_ol_thin", {**fs, "edge_mode": "adaptive",
                                 "edge_percentile": 0.92, "min_edge": 14,
                                 "raster_outline": 1, "outline_color": 0}, False),
        ("raster_fs65_ol_gray", {**fs, "edge_mode": "adaptive",
                                 "edge_percentile": 0.90, "min_edge": 10,
                                 "raster_outline": 1, "outline_color": 8}, False),
        ("raster_fs65_ol_thin_gray", {**fs, "edge_mode": "adaptive",
                                      "edge_percentile": 0.93, "min_edge": 16,
                                      "raster_outline": 1, "outline_color": 8}, False),
        ("raster_fs65_no1", {**fs, "forbid_palette": [1]}, False),
        ("raster_fs65_no19", {**fs, "forbid_palette": [1, 9]}, False),
        ("raster_fs65_no19_ol", {**fs, "forbid_palette": [1, 9],
                                 "edge_mode": "adaptive", "edge_percentile": 0.92,
                                 "min_edge": 14, "raster_outline": 1,
                                 "outline_color": 8}, False),
        ("raster_fs55_no19", {**fs, "dither_strength": 0.55,
                              "forbid_palette": [1, 9]}, False),
        ("raster_fs80_no19", {**fs, "dither_strength": 0.80,
                              "forbid_palette": [1, 9]}, False),
        ("raster_sel12_no19", {**base, "dither_strength": 0.12,
                               "forbid_palette": [1, 9]}, False),
        ("raster_sel22_no19", {**base, "forbid_palette": [1, 9]}, False),
        ("raster_fs65_bright", {**fs, "brightness": 1.08, "gamma": 1.08,
                                "contrast": 1.0}, False),
        ("raster_fs65_soft", {**fs, "contrast": 1.0, "gamma": 1.1,
                              "saturation": 0.92}, False),
        ("raster_fs65_chroma05", {**fs, "chroma_weight": 0.5}, False),
        ("raster_fs65_no1_bright", {**fs, "forbid_palette": [1],
                                     "brightness": 1.08, "gamma": 1.08}, False),
        ("raster_fs65_no19_bright", {**fs, "forbid_palette": [1, 9],
                                      "brightness": 1.08, "gamma": 1.08}, False),
    ]


def _render_cell(path: Path, label: str, params: dict | None, orig: bool):
    if orig:
        img = Image.open(path).convert("RGB")
        img = ImageOps.fit(img, (CELL_W, CELL_H),
                           method=Image.Resampling.LANCZOS).resize(
                               (CELL_W, CELL_H), Image.Resampling.NEAREST)
    elif params and params.get("legacy"):
        rows = cg.stylize_cg_reference(path, W, H)
        img = art_style.indexes_to_pil(rows, 1)
    else:
        rows = cg.stylize_cg(path, W, H, **(params or {}))
        img = art_style.indexes_to_pil(rows, 1)
    return img


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--song", default="data/songs/SR01")
    parser.add_argument("--out", default="out/win31/cg-matrix")
    parser.add_argument("--max-seconds", type=float, default=45.0)
    parser.add_argument("--all-bg", action="store_true")
    parser.add_argument("--only", default="", help="comma-separated stems/names/rel paths")
    parser.add_argument("--variants", choices=("full", "focus", "focus28"), default="full")
    args = parser.parse_args()
    song = Path(args.song).resolve()
    if not song.is_dir():
        # Allow running from the worktree with the main repo's local songs.
        alt = Path(__file__).resolve().parents[4] / "data" / "songs" / args.song
        if alt.is_dir():
            song = alt
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    meta = json.loads((song / "song.json").read_text(encoding="utf-8-sig"))
    sid = str(meta.get("id", "")).upper()
    preset_path = IMPORTER / "presets" / f"{sid}.json"
    preset = json.loads(preset_path.read_text(encoding="utf-8-sig")) \
        if preset_path.is_file() else {}
    images = _event_images(song, args.max_seconds, args.all_bg)
    if not images:
        # Fallback: all pngs under bg
        images = sorted((song / "bg").glob("*.png"))
    only = {x.strip().lower() for x in args.only.split(",") if x.strip()}
    if only:
        filtered = []
        for path in images:
            rel = path.relative_to(song).as_posix()
            names = {path.stem.lower(), path.name.lower(), rel.lower(),
                     ("bg/" + path.name).lower()}
            if names & only:
                filtered.append(path)
        images = filtered
    if not images:
        print("no CG images found")
        return 1
    font = _font(13)
    used_params = {}
    cards = []

    for path in images:
        rel = path.relative_to(song).as_posix()
        ov = preset.get(rel) or preset.get(path.name)
        if args.variants == "focus":
            variant_fn = _focus_variants
        elif args.variants == "focus28":
            variant_fn = _focus28_variants
        else:
            variant_fn = _base_variants
        variants = variant_fn(ov if isinstance(ov, dict) else None)
        rows_n = (len(variants) + COLS - 1) // COLS
        sheet = Image.new("RGB", (PAD + COLS * (CELL_W + PAD),
                                  PAD + rows_n * (CELL_H + LABEL_H + PAD)),
                          (16, 16, 24))
        draw = ImageDraw.Draw(sheet)
        used_params[rel] = {}
        for idx, (name, params, is_orig) in enumerate(variants):
            col = idx % COLS
            row = idx // COLS
            x = PAD + col * (CELL_W + PAD)
            y = PAD + row * (CELL_H + LABEL_H + PAD)
            draw.text((x + 2, y + 2), f"{path.name}  [{name}]",
                      fill=(255, 255, 255), font=font)
            img = _render_cell(path, name, params, is_orig)
            sheet.paste(img, (x, y + LABEL_H))
            if params is not None:
                used_params[rel][name] = params
        out_name = f"matrix_{path.stem}.png"
        sheet.save(out / out_name)
        cards.append({
            "title": f"{path.name} ({rel})",
            "file": out_name,
            "variants": list(used_params[rel].keys()) + (["orig_ref"] if True else []),
        })
        print("wrote", out / out_name, "variants", len(variants))

    (out / "variant_params.json").write_text(
        json.dumps(used_params, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8")

    # Simple local HTML index.
    h = ["<html><head><meta charset='utf-8'><title>SR Win31 CG Matrix</title>",
         "<style>body{background:#111;color:#ddd;font-family:sans-serif;margin:20px}"
         "img{display:block;max-width:100%;margin:8px 0 28px}h2{color:#ffd54f}</style>",
         "</head><body><h1>SR Win31 CG Style Matrix</h1>",
         f"<p>song={html.escape(sid)} preset={'yes' if preset else 'no'} "
         f"images={len(images)}</p>"]
    for card in cards:
        h.append(f"<h2>{html.escape(card['title'])}</h2>")
        h.append(f"<img src='{html.escape(card['file'])}'>")
    h.append("</body></html>")
    (out / "index.html").write_text("\n".join(h), encoding="utf-8")
    print("wrote", out / "index.html")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
