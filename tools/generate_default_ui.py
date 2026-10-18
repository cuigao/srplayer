#!/usr/bin/env python3
"""Generate the project-owned default UI pack.

No original game assets are used. Run from the repository root:

    python tools/generate_default_ui.py
"""

from __future__ import annotations

import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "assets" / "ui" / "default"
TEX = OUT / "textures"

INK = (45, 55, 72, 255)
PAPER = (246, 241, 228, 255)
PAPER_LINE = (118, 128, 145, 255)
PANEL = (28, 36, 54, 255)
PANEL_EDGE = (196, 164, 92, 255)
GOLD = (224, 180, 86, 255)
WHITE = (245, 246, 248, 255)
GREY = (120, 126, 138, 255)


def font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    names = ["arialbd.ttf", "arial.ttf", "DejaVuSans-Bold.ttf", "DejaVuSans.ttf"]
    if not bold:
        names = ["arial.ttf", "DejaVuSans.ttf", "arialbd.ttf"]
    for name in names:
        for base in (Path("C:/Windows/Fonts"), Path("/usr/share/fonts/truetype/dejavu")):
            path = base / name
            if path.exists():
                try:
                    return ImageFont.truetype(str(path), size)
                except OSError:
                    pass
    return ImageFont.load_default()


def save(image: Image.Image, name: str) -> None:
    image.save(TEX / name)


def make_sheet() -> None:
    image = Image.new("RGBA", (1013, 270), PAPER)
    draw = ImageDraw.Draw(image)
    for y in (63, 95, 127, 159, 191):
        draw.line((18, y, 995, y), fill=PAPER_LINE, width=2)
    draw.line((18, 40, 18, 214), fill=(150, 118, 78, 120), width=2)
    save(image, "sheet.png")


def make_note() -> None:
    image = Image.new("RGBA", (205, 198), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    for row in range(2):
        for col in range(5):
            x = col * 41
            y = row * 99
            accent = (52, 98, 160, 255) if row == 0 else (154, 74, 92, 255)
            stem_x = x + 27 - (col % 3)
            draw.line((stem_x, y + 18, stem_x, y + 82), fill=accent, width=3)
            box = (x + 5, y + 62, x + 35, y + 86)
            draw.ellipse(box, fill=accent, outline=INK, width=1)
            if col in (1, 4) or row == 1:
                draw.line((x + 10, y + 90, x + 31, y + 90), fill=INK, width=2)
    save(image, "note.png")


def make_hit_lamp() -> None:
    image = Image.new("RGBA", (39, 45), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    for i, radius in enumerate((18, 14, 10, 6)):
        alpha = 35 + i * 45
        draw.ellipse((19 - radius, 22 - radius, 19 + radius, 22 + radius),
                     fill=(255, 224, 130, alpha))
    draw.ellipse((13, 16, 25, 28), fill=(255, 244, 196, 220), outline=(255, 255, 255, 255))
    save(image, "hit_lamp.png")


def make_score_frame() -> None:
    image = Image.new("RGBA", (267, 270), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((2, 2, 264, 267), radius=10, fill=PANEL, outline=PANEL_EDGE, width=2)
    draw.line((16, 84, 251, 84), fill=(70, 82, 104, 255), width=1)
    draw.line((16, 148, 251, 148), fill=(70, 82, 104, 255), width=1)
    draw.line((16, 204, 251, 204), fill=(70, 82, 104, 255), width=1)
    save(image, "score_frame.png")


def seven_segment(draw: ImageDraw.ImageDraw, x: int, y: int, digit: int) -> None:
    segments = {
        0: "abcdef", 1: "bc", 2: "abged", 3: "abgcd", 4: "fgbc",
        5: "afgcd", 6: "afgecd", 7: "abc", 8: "abcdefg", 9: "abfgcd",
    }[digit]
    w, h, t = 18, 29, 2
    p = [
        (x + 2, y + 1, x + w - 3, y + 1),
        (x + w - 2, y + 2, x + w - 2, y + h // 2 - 1),
        (x + w - 2, y + h // 2 + 1, x + w - 2, y + h - 2),
        (x + 2, y + h - 2, x + w - 3, y + h - 2),
        (x + 1, y + h // 2 + 1, x + 1, y + h - 2),
        (x + 1, y + 2, x + 1, y + h // 2 - 1),
        (x + 2, y + h // 2, x + w - 3, y + h // 2),
    ]
    for letter, line in zip("abcdefg", p):
        if letter in segments:
            draw.line(line, fill=WHITE, width=t)


def make_score_digits() -> None:
    image = Image.new("RGBA", (18, 290), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    for digit in range(10):
        seven_segment(draw, 0, digit * 29, digit)
    save(image, "score_digits.png")


def make_gauge_big() -> None:
    image = Image.new("RGBA", (34, 266), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    for frame in range(7):
        cx, cy = 17, frame * 38 + 19
        radius = 5 + frame * 2
        alpha = 60 + frame * 25
        draw.ellipse((cx - radius, cy - radius, cx + radius, cy + radius),
                     fill=(GOLD[0], GOLD[1], GOLD[2], min(alpha, 230)))
        draw.ellipse((cx - 4, cy - 4, cx + 4, cy + 4), fill=(255, 245, 210, 240))
    save(image, "gauge_big.png")


def make_gauge_small() -> None:
    image = Image.new("RGBA", (15, 34), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.ellipse((3, 3, 12, 12), fill=(82, 88, 100, 180))
    draw.ellipse((2, 19, 13, 30), fill=(255, 224, 130, 230), outline=(255, 250, 225, 255))
    save(image, "gauge_small.png")


def make_frames() -> None:
    top = Image.new("RGBA", (1185, 59), (0, 0, 0, 0))
    d = ImageDraw.Draw(top)
    d.rectangle((0, 0, 1184, 58), fill=(24, 30, 44, 230), outline=PANEL_EDGE, width=2)
    d.line((10, 48, 1174, 48), fill=(80, 92, 116, 255), width=2)
    save(top, "frame_top.png")

    bottom = Image.new("RGBA", (1185, 16), (0, 0, 0, 0))
    d = ImageDraw.Draw(bottom)
    d.rectangle((0, 0, 1184, 15), fill=(24, 30, 44, 230), outline=PANEL_EDGE, width=2)
    save(bottom, "frame_bottom.png")

    left = Image.new("RGBA", (46, 459), (0, 0, 0, 0))
    d = ImageDraw.Draw(left)
    d.rectangle((0, 0, 45, 458), fill=(24, 30, 44, 230), outline=PANEL_EDGE, width=2)
    save(left, "frame_left.png")

    right = Image.new("RGBA", (49, 459), (0, 0, 0, 0))
    d = ImageDraw.Draw(right)
    d.rectangle((0, 0, 48, 458), fill=(24, 30, 44, 230), outline=PANEL_EDGE, width=2)
    save(right, "frame_right.png")


def make_clef() -> None:
    image = Image.new("RGBA", (84, 232), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    d.arc((18, 20, 70, 150), start=200, end=520, fill=GOLD, width=5)
    d.arc((10, 90, 70, 190), start=30, end=320, fill=GOLD, width=5)
    d.ellipse((18, 150, 50, 190), outline=GOLD, width=5)
    d.line((44, 15, 44, 210), fill=GOLD, width=4)
    save(image, "clef.png")


def make_curtain() -> None:
    image = Image.new("RGBA", (1280, 72), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    for frame in range(3):
        y = frame * 24
        for x in range(0, 1280, 40):
            shade = 70 + (x // 40 + frame) % 3 * 18
            d.rectangle((x, y, x + 39, y + 23), fill=(shade, 32, 48, 235))
        d.line((0, y + 22, 1279, y + 22), fill=(215, 170, 100, 220), width=1)
    save(image, "curtain.png")


def make_caption(text: str, name: str) -> None:
    image = Image.new("RGBA", (256, 144), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    d.rounded_rectangle((4, 4, 251, 139), radius=16, fill=(20, 26, 40, 225), outline=PANEL_EDGE, width=3)
    f = font(38, bold=True)
    bbox = d.textbbox((0, 0), text, font=f)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    d.text(((256 - tw) / 2, (144 - th) / 2 - 6), text, font=f, fill=WHITE)
    save(image, name)


def make_alphabet() -> None:
    image = Image.new("RGBA", (410, 105), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    rows = ["ASDFJKL:GH", "QWERUIOPTY", "ZXCVM<>?BN"]
    f = font(20, bold=True)
    for row, letters in enumerate(rows):
        for col, letter in enumerate(letters):
            x, y = col * 41, row * 35
            d.rounded_rectangle((x + 2, y + 2, x + 38, y + 33), radius=6,
                                fill=(36, 44, 62, 220), outline=(110, 120, 140, 200), width=1)
            bbox = d.textbbox((0, 0), letter, font=f)
            tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
            d.text((x + (41 - tw) / 2, y + (35 - th) / 2 - 2), letter, font=f, fill=WHITE)
    save(image, "alphabet.png")


def make_manifest() -> None:
    manifest = {
        "format": "sr-ui/1",
        "name": "default",
        "canvas": {"width": 1280, "height": 720},
        "layout": {
            "sheet": {"x": 267, "y": 450, "w": 1013, "h": 270},
            "hit_line_x": 124,
            "score_frame": {"x": 0, "y": 450, "w": 267, "h": 270},
            "hit_lamp": {"x": 392, "y": 450, "w": 39, "h": 45},
            "clef": {"x": 261, "y": 412, "w": 126, "h": 348},
            "word_panel": {"x": 64, "y": 375, "w": 1152, "h": 38},
            "title_panel": {"x": 361, "y": 137, "w": 562, "h": 220},
            "caption_panel": {"x": 512, "y": 60, "w": 256, "h": 72},
            "frame_top": {"x": 46, "y": 0, "w": 1185, "h": 59},
            "frame_bottom": {"x": 46, "y": 434, "w": 1185, "h": 16},
            "frame_left": {"x": 0, "y": 0, "w": 46, "h": 459},
            "frame_right": {"x": 1231, "y": 0, "w": 49, "h": 459},
        },
        "sprites": {
            "sheet": {"file": "textures/sheet.png"},
            "note": {"file": "textures/note.png", "cell": [41, 99], "grid": [5, 2]},
            "hit_lamp": {"file": "textures/hit_lamp.png"},
            "score_frame": {"file": "textures/score_frame.png"},
            "score_digits": {"file": "textures/score_digits.png", "cell": [18, 29], "grid": [1, 10]},
            "gauge_big": {"file": "textures/gauge_big.png", "cell": [34, 38], "grid": [1, 7]},
            "gauge_small": {"file": "textures/gauge_small.png", "cell": [15, 17], "grid": [1, 2]},
            "frame_top": {"file": "textures/frame_top.png"},
            "frame_bottom": {"file": "textures/frame_bottom.png"},
            "frame_left": {"file": "textures/frame_left.png"},
            "frame_right": {"file": "textures/frame_right.png"},
            "clef": {"file": "textures/clef.png"},
            "curtain": {"file": "textures/curtain.png", "cell": [1280, 24], "grid": [1, 3]},
            "caption_auto": {"file": "textures/caption_auto.png"},
            "caption_demo": {"file": "textures/caption_demo.png"},
            "alphabet": {"file": "textures/alphabet.png", "cell": [41, 35], "grid": [10, 3]},
        },
        "note_geometry": {
            "y_by_column": [130, 114, 98, 82, 96, 80, 64, 48, 82, 96],
            "sprite_by_column": [0, 1, 2, 3, 8, 7, 6, 5, 3, 8],
        },
        "score_layout": {
            "digits": [
                {"x": 213, "y": 95}, {"x": 191, "y": 95}, {"x": 169, "y": 95},
                {"x": 147, "y": 95}, {"x": 125, "y": 95}, {"x": 103, "y": 95},
                {"x": 81, "y": 95}, {"x": 59, "y": 95}, {"x": 37, "y": 95},
            ],
            "gauge_big": [
                {"x": 40, "y": 165}, {"x": 78, "y": 165}, {"x": 116, "y": 165},
                {"x": 154, "y": 165}, {"x": 192, "y": 165},
            ],
            "gauge_small": [
                {"x": 39, "y": 216}, {"x": 58, "y": 216}, {"x": 77, "y": 216},
                {"x": 96, "y": 216}, {"x": 115, "y": 216}, {"x": 134, "y": 216},
                {"x": 153, "y": 216}, {"x": 172, "y": 216}, {"x": 191, "y": 216},
                {"x": 210, "y": 216},
            ],
        },
        "animations": {
            "hit_lamp_frames": 3,
            "gauge_big_frames": 7,
            "gauge_small_frames": 2,
            "curtain_frames": 3,
        },
        "fonts": {
            "lyrics": {"family": "DejaVu Sans", "size": 18, "color": "#FFFFFF"}
        },
        "colors": {
            "auto_tint": "#8A8A8A",
            "active_tint": "#FFFFFF",
        },
    }
    (OUT / "ui.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def main() -> None:
    TEX.mkdir(parents=True, exist_ok=True)
    make_sheet()
    make_note()
    make_hit_lamp()
    make_score_frame()
    make_score_digits()
    make_gauge_big()
    make_gauge_small()
    make_frames()
    make_clef()
    make_curtain()
    make_caption("AUTO", "caption_auto.png")
    make_caption("DEMO", "caption_demo.png")
    make_alphabet()
    make_manifest()
    print(f"default UI written to {OUT}")


if __name__ == "__main__":
    main()
