#!/usr/bin/env python3
"""Generate the project-owned default UI pack.

No original game assets are used. Run from the repository root:

    python tools/generate_default_ui.py
    python tools/generate_default_ui.py --out out/default_ui
"""

from __future__ import annotations

import argparse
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
    # Two 256x72 frames: frame 0 is the caption, frame 1 is blank (blink).
    image = Image.new("RGBA", (256, 144), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    d.rounded_rectangle((4, 4, 251, 67), radius=12, fill=(20, 26, 40, 225), outline=PANEL_EDGE, width=3)
    f = font(34, bold=True)
    bbox = d.textbbox((0, 0), text, font=f)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    d.text(((256 - tw) / 2, (72 - th) / 2 - 4), text, font=f, fill=WHITE)
    save(image, name)


def make_continue_count() -> None:
    texts = ["CONTINUE"] + [str(d) for d in range(9, -1, -1)] + ["GAME OVER"]
    frame_w, frame_h = 800, 227
    image = Image.new("RGBA", (frame_w, frame_h * len(texts)), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    for index, text in enumerate(texts):
        top = index * frame_h
        size = 150 if index in range(1, 11) else 72
        f = font(size, bold=True)
        bbox = d.textbbox((0, 0), text, font=f)
        tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
        x = (frame_w - tw) / 2
        y = top + (frame_h - th) / 2 - 8
        for ox, oy in ((-4, 0), (4, 0), (0, -4), (0, 4)):
            d.text((x + ox, y + oy), text, font=f, fill=(12, 16, 26, 210))
        d.text((x, y), text, font=f, fill=WHITE)
    save(image, "continue_count.png")


def make_continue_info() -> None:
    image = Image.new("RGBA", (816, 426), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    f = font(150, bold=True)
    text = "(Y/N)"
    bbox = d.textbbox((0, 0), text, font=f)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    x = (816 - tw) / 2
    y = (426 - th) / 2 - 10
    for ox, oy in ((-5, 0), (5, 0), (0, -5), (0, 5)):
        d.text((x + ox, y + oy), text, font=f, fill=(12, 16, 26, 210))
    d.text((x, y), text, font=f, fill=WHITE)
    save(image, "continue_info.png")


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


TITLE_ITEMS = [
    ("title_start", "Game Start"),
    ("title_load", "Data Load"),
    ("title_album", "Album"),
    ("title_music", "Music"),
    ("title_free", "Free Play"),
    ("title_score", "Score"),
    ("title_option", "Option"),
    ("title_quit", "Quit"),
]

TITLE_YS = [46, 93, 169, 216, 295, 371, 447, 523]


def make_title_back() -> None:
    image = Image.new("RGBA", (1280, 720), (0, 0, 0, 255))
    d = ImageDraw.Draw(image)
    for y in range(720):
        t = y / 719
        d.line((0, y, 1279, y), fill=(int(8 + 16 * t), int(16 + 26 * t), int(36 + 62 * t), 255))
    for x in range(-180, 1280, 9):
        offset = (x * 53) % 900
        d.line((x, offset - 120, x - 26, offset + 70), fill=(120, 150, 185, 26), width=1)
    for k in range(5):
        y = 556 + k * 13
        d.line((70, y, 640, y), fill=(150, 172, 205, 30), width=1)
    title = font(58, bold=True)
    d.text((72, 578), "SYMPHONIC RAIN", font=title, fill=(238, 241, 247, 240))
    sub = font(18)
    d.text((74, 652), "PROJECT DEFAULT UI PACK", font=sub, fill=(150, 168, 196, 210))
    save(image, "title_back.png")


def make_title_items() -> None:
    f = font(34)
    frames = [
        (WHITE, None),
        ((96, 214, 244, 255), (36, 132, 180, 190)),
        ((126, 236, 156, 255), (40, 140, 80, 190)),
    ]
    for name, label in TITLE_ITEMS:
        bbox = f.getbbox(label)
        tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
        width = tw + 48
        image = Image.new("RGBA", (width, 141), (0, 0, 0, 0))
        d = ImageDraw.Draw(image)
        for i, (color, stroke) in enumerate(frames):
            y0 = i * 47
            tx = (width - tw) / 2 - bbox[0]
            ty = y0 + (47 - th) / 2 - bbox[1]
            d.text((tx, ty), label, font=f, fill=color,
                   stroke_width=2 if stroke else 0, stroke_fill=stroke)
        save(image, name + ".png")


def make_ssel_bg() -> None:
    image = Image.new("RGBA", (1280, 720), (0, 0, 0, 255))
    d = ImageDraw.Draw(image)
    for y in range(720):
        t = y / 719
        d.line((0, y, 1279, y), fill=(int(14 + 16 * t), int(12 + 12 * t), int(20 + 16 * t), 255))
    for x in range(0, 320, 32):
        shade = 46 + (x // 32) % 4 * 10
        d.rectangle((x, 0, x + 31, 720), fill=(shade, 22, 30, 255))
    for x in range(960, 1280, 32):
        shade = 46 + (x // 32) % 4 * 10
        d.rectangle((x, 0, x + 31, 720), fill=(shade, 22, 30, 255))
    for x in (360, 640, 920):
        d.ellipse((x - 70, -70, x + 70, 10), fill=(60, 90, 120, 90))
    d.rectangle((0, 650, 1279, 719), fill=(150, 112, 66, 255))
    d.line((0, 650, 1279, 650), fill=(206, 168, 108, 255), width=3)
    f = font(42, bold=True)
    text = "FREE PLAY"
    bb = d.textbbox((0, 0), text, font=f)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    d.text(((1280 - tw) / 2 - bb[0], 24 - bb[1]), text, font=f, fill=(226, 232, 244, 240))
    d.rounded_rectangle((368, 80, 910, 308), radius=6, fill=(96, 70, 54, 255))
    d.rectangle((392, 102, 894, 292), fill=(214, 214, 214, 255))
    d.rounded_rectangle((439, 332, 838, 630), radius=8, fill=PAPER,
                        outline=(120, 100, 70, 255), width=2)
    pf = font(26)
    ptext = "program"
    bb = d.textbbox((0, 0), ptext, font=pf)
    d.text((640 - (bb[2] - bb[0]) / 2 - bb[0], 340 - bb[1]), ptext, font=pf,
           fill=(60, 60, 70, 255))
    d.line((462, 410, 816, 410), fill=(96, 120, 170, 255), width=2)
    d.line((462, 530, 816, 530), fill=(96, 120, 170, 255), width=2)
    save(image, "ssel_bg.png")


def make_ssel_frame() -> None:
    image = Image.new("RGBA", (543, 229), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    d.rounded_rectangle((0, 0, 542, 228), radius=10, outline=(112, 80, 52, 255), width=14)
    d.rounded_rectangle((14, 14, 528, 214), radius=6, outline=(196, 158, 92, 255), width=3)
    for cx, cy in ((22, 22), (521, 22), (22, 207), (521, 207)):
        d.ellipse((cx - 7, cy - 7, cx + 7, cy + 7), outline=(214, 176, 104, 255), width=2)
    save(image, "ssel_frame.png")


def make_select_button(name: str, text: str, w: int, h: int, size: int = 22) -> None:
    image = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    d.rounded_rectangle((1, 1, w - 2, h - 2), radius=max(4, h // 3), fill=(122, 66, 44, 255),
                        outline=(214, 176, 104, 255), width=2)
    f = font(size, bold=True)
    bb = d.textbbox((0, 0), text, font=f)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    d.text(((w - tw) / 2 - bb[0], (h - th) / 2 - bb[1]), text, font=f, fill=(248, 238, 210, 255))
    save(image, name + ".png")


def make_cursor() -> None:
    image = Image.new("RGBA", (64, 32), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    for frame in range(2):
        ox = frame * 32
        d.ellipse((ox + 5, 18, ox + 19, 30), fill=(245, 246, 248, 255), outline=(30, 30, 40, 255))
        d.line((ox + 19, 6, ox + 19, 27), fill=(245, 246, 248, 255), width=3)
        if frame == 0:
            d.line((ox + 19, 6, ox + 27, 11), fill=(245, 246, 248, 255), width=3)
        else:
            d.line((ox + 19, 6, ox + 27, 14), fill=(245, 246, 248, 255), width=3)
    save(image, "cursor.png")


OPTION_FONT = font(17, bold=True)
OPTION_DIGIT_FONT = font(15, bold=True)


def draw_option_button(d: ImageDraw.ImageDraw, x: int, y: int, label: str,
                       base: tuple[int, int, int], edge: tuple[int, int, int]) -> None:
    d.rounded_rectangle((x + 2, y + 3, x + 93, y + 36), radius=17,
                        fill=tuple(max(0, c - 28) for c in base))
    d.rounded_rectangle((x + 3, y + 1, x + 92, y + 34), radius=16,
                        fill=base, outline=edge, width=2)
    d.rounded_rectangle((x + 10, y + 4, x + 85, y + 19), radius=9,
                        fill=tuple(min(255, c + 26) for c in base))
    bb = d.textbbox((0, 0), label, font=OPTION_FONT)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    d.text((x + 48 - tw / 2 - bb[0], y + 19 - th / 2 - bb[1]), label,
           font=OPTION_FONT, fill=WHITE)


def make_cfg_parts() -> None:
    image = Image.new("RGBA", (576, 340), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    top_labels = ["Full", "Window", "Normal", "Simple", "ON", "OFF"]
    bottom_labels = ["Easy", "Hard", "Hi-Quality", "Reset", "Back"]
    states = [
        ((42, 93, 164), (170, 200, 238)),   # blue (normal)
        ((78, 142, 214), (210, 232, 255)),  # blue (hover/focus)
        ((214, 132, 30), (255, 220, 150)),  # orange (selected)
        ((132, 136, 142), (210, 212, 216)), # grey (disabled)
    ]
    for row in range(8):
        base, edge = states[row % 4]
        labels = top_labels if row < 4 else bottom_labels
        for col, label in enumerate(labels):
            draw_option_button(d, col * 96, row * 40, label, base, edge)

    # Decimal digits 0..9 (13x15 cells at x=480, y=160+18*d).
    for digit in range(10):
        cell = Image.new("RGBA", (13, 15), (0, 0, 0, 0))
        cd = ImageDraw.Draw(cell)
        bb = cd.textbbox((0, 0), str(digit), font=OPTION_DIGIT_FONT)
        tw, th = bb[2] - bb[0], bb[3] - bb[1]
        cd.text(((13 - tw) / 2 - bb[0], (15 - th) / 2 - bb[1]), str(digit),
                font=OPTION_DIGIT_FONT, fill=(87, 66, 17, 255))
        image.alpha_composite(cell, (480, 160 + 18 * digit))

    # Slider knobs (16x24 cells at x=497, y=160+24*k).
    knob_colors = [(222, 180, 131), (255, 232, 37), (216, 94, 28), (189, 189, 189)]
    for index, color in enumerate(knob_colors):
        top = 160 + 24 * index
        d.rounded_rectangle((498, top + 1, 511, top + 22), radius=7, fill=color,
                            outline=(92, 74, 52, 255), width=1)
        d.rounded_rectangle((501, top + 5, 508, top + 17), radius=4,
                            fill=tuple(min(255, c + 28) for c in color))

    # Arrow pairs (14x15 cells: left x=517, right x=533, y=160+16*k).
    arrow_colors = [(0, 82, 160), (158, 20, 0), (158, 142, 0), (120, 120, 120)]
    for index, color in enumerate(arrow_colors):
        top = 160 + 16 * index
        left = [(12, top + 2), (3, top + 7), (12, top + 12)]
        right = [(2, top + 2), (11, top + 7), (2, top + 12)]
        d.polygon(left, fill=(250, 252, 255, 255))
        d.polygon(right, fill=(250, 252, 255, 255))
        d.polygon([(10, top + 3), (4, top + 7), (10, top + 11)], fill=color)
        d.polygon([(4, top + 3), (10, top + 7), (4, top + 11)], fill=color)
    save(image, "cfg_parts.png")


def make_cfg_back() -> None:
    image = Image.new("RGBA", (1280, 720), (246, 246, 244, 255))
    d = ImageDraw.Draw(image)
    for y in range(0, 28):
        t = y / 27
        c = (int(22 + 18 * t), int(40 + 26 * t), int(66 + 34 * t), 255)
        d.line((0, y, 1279, y), fill=c)
    for y in range(692, 720):
        t = (y - 692) / 27
        c = (int(40 - 18 * t), int(66 - 26 * t), int(100 - 34 * t), 255)
        d.line((0, y, 1279, y), fill=c)
    # subtle paper grain
    for i in range(0, 1280, 7):
        for j in range(32, 690, 11):
            v = 243 + ((i * 13 + j * 7) % 7)
            d.point((i, j), fill=(v, v, v, 255))

    head_font = font(38, bold=True)
    sub_font = font(22, bold=True)
    label_font = font(22)
    italic_font = font(38, bold=True)
    for x, y, title in ((250, 25, "System"), (760, 25, "Music Action"),
                        (250, 300, "Adventure")):
        d.line((x - 40, y + 30, x + 320, y + 30), fill=(132, 142, 154, 255), width=1)
        d.line((x - 40, y + 43, x + 320, y + 43), fill=(132, 142, 154, 255), width=1)
        d.text((x + 60, y), title, font=italic_font, fill=INK)

    def label(x: int, y: int, text: str, right: bool = False) -> None:
        bb = d.textbbox((0, 0), text, font=label_font)
        tw = bb[2] - bb[0]
        d.text((x - tw if right else x, y), text, font=label_font, fill=(38, 60, 92, 255))

    # Left column labels.
    label(138, 92, "Volume")
    label(304, 131, "BGM", right=True)
    label(304, 156, "VOICE", right=True)
    label(304, 182, "SE", right=True)
    label(304, 207, "REAR", right=True)
    label(138, 250, "Display Size")
    label(138, 367, "Message Speed")
    label(292, 400, "Slow")
    label(543, 400, "Fast")
    label(138, 443, "Window Alpha")
    label(138, 523, "Auto Play")
    label(138, 569, "Visual Effect")
    label(138, 617, "Place Name")
    # Right column labels.
    label(698, 92, "Volume")
    label(884, 143, "Main Sound", right=True)
    label(884, 168, "KeyBoard", right=True)
    label(698, 220, "Auto Adv")
    label(698, 266, "Auto Free")
    label(698, 358, "Difficulty")
    label(698, 443, "Lyrics Sync")
    label(698, 530, "Animation")

    # Slider tracks (baked; knobs/arrows/values are drawn at runtime).
    track_color = (48, 72, 108, 255)
    for y in (138, 164, 190, 215, 408, 493, 539):
        d.rectangle((335, y, 512, y + 2), fill=track_color)
    for y in (151, 176):
        d.rectangle((895, y, 1072, y + 2), fill=track_color)

    # Header rules and deco lines from the original paper layout.
    for x0, x1, y in ((160, 560, 40), (160, 560, 330), (720, 1110, 40)):
        d.line((x0, y, x1, y), fill=(142, 150, 160, 255), width=1)
    save(image, "cfg_back.png")


def make_cfg_mesbox() -> None:
    image = Image.new("RGBA", (139, 30), (0, 0, 0, 255))
    d = ImageDraw.Draw(image)
    for y in range(30):
        for x in range(139):
            n = ((x * 37 + y * 61 + (x ^ y) * 13) % 17) - 8
            d.point((x, y), fill=(max(0, 27 + n), max(0, 63 + n), max(0, 107 + n), 255))
    save(image, "cfg_mesbox.png")


def make_fade_masks() -> None:
    """Project-owned grayscale reveal masks for the Free Play transitions.

    Original semantics (see specs/20-render-layers.md): a 1280x720 luminance
    mask controls which pixels of the new screen become visible per 30Hz tick:

        threshold = progress * 8
        new visible where mask > 255 - threshold

    * swirl: two-arm spiral centred on the screen, bright at the centre and
      darkening/twisting outward (entry FadeMask07 equivalent);
    * windmill: eight radial blades around the centre with a bright horizontal
      seam line (exit FadeMask14 equivalent).

    Geometry follows the measured retail behaviour, but every byte is
    generated here from the formulas below - no original bitmap is embedded.
    """
    from math import atan2, cos, pi, sqrt
    width, height = 1280, 720
    cx, cy = 640.0, 360.0

    swirl = bytearray(width * height)
    windmill = bytearray(width * height)
    two_pi = 2.0 * pi
    for y in range(height):
        dy = y - cy
        row = y * width
        for x in range(width):
            dx = x - cx
            radius = sqrt(dx * dx + dy * dy)
            angle = atan2(dy, dx)
            # Entry: bright core (255), mean falls ~0.22/px, two spiral arms
            # growing with radius and winding ~0.07 rad/px. Clamp the same
            # 54..255 luminance span as the retail mask so the reveal ends at
            # the same tick.
            swirl_value = round(
                255.0 - 0.22 * radius
                + 0.15 * radius * cos(2.0 * angle + 0.07 * radius - 1.8))
            swirl[row + x] = max(54, min(255, swirl_value))
            # Exit: 8 sawtooth blades: atan2(0/pi) ensures both sides of the
            # horizontal midline evaluate to 255.
            frac = (angle / two_pi * 8.0) % 1.0
            windmill[row + x] = max(0, min(255, int(255.0 * (1.0 - frac))))
    Image.frombytes("L", (width, height), bytes(swirl)).save(
        TEX / "fade_swirl.png")
    Image.frombytes("L", (width, height), bytes(windmill)).save(
        TEX / "fade_windmill.png")


def make_now_loading() -> None:
    """Project-owned bottom-right loading card (240x72, black target bg).

    Semantics mirror the retail Wait.bmp top card: white 'Now Loading' label,
    small mascot at right and a thin underline on an opaque black background.
    All pixels are drawn here from primitives - no retail bitmap data.
    """
    image = Image.new("RGB", (240, 72), (0, 0, 0))
    draw = ImageDraw.Draw(image)
    label = "Now Loading"
    label_font = font(30, bold=True)
    x = 2
    while draw.textbbox((0, 0), label, font=label_font)[2] > 192 and x > 0:
        x -= 1
        break
    draw.text((2, 5), label, font=label_font, fill=(238, 241, 246))
    # Own mascot glyph: a small singing note sprite at the right edge.
    white = (232, 238, 246)
    accent = (156, 78, 92)
    draw.ellipse((209, 14, 229, 34), fill=(55, 44, 48), outline=white, width=2)
    draw.ellipse((215, 21, 218, 25), fill=white)
    draw.ellipse((222, 21, 225, 25), fill=white)
    draw.arc((215, 24, 224, 30), 20, 160, fill=white, width=1)
    draw.polygon([(217, 34), (211, 56), (231, 56)], fill=accent)
    draw.rectangle((215, 46, 228, 49), fill=(28, 30, 36))
    draw.line((0, 61, 239, 61), fill=(224, 228, 236), width=1)
    save(image, "now_loading.png")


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
            "continue_count": {"x": 240, "y": 60, "w": 800, "h": 227},
            "continue_info": {"x": 232, "y": 240, "w": 816, "h": 426},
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
            "caption_auto": {"file": "textures/caption_auto.png", "cell": [256, 72], "grid": [1, 2]},
            "caption_demo": {"file": "textures/caption_demo.png", "cell": [256, 72], "grid": [1, 2]},
            "continue_count": {"file": "textures/continue_count.png", "cell": [800, 227], "grid": [1, 12]},
            "continue_info": {"file": "textures/continue_info.png"},
            "alphabet": {"file": "textures/alphabet.png", "cell": [41, 35], "grid": [10, 3]},
            "title_back": {"file": "textures/title_back.png"},
            "title_start": {"file": "textures/title_start.png"},
            "title_load": {"file": "textures/title_load.png"},
            "title_album": {"file": "textures/title_album.png"},
            "title_music": {"file": "textures/title_music.png"},
            "title_free": {"file": "textures/title_free.png"},
            "title_score": {"file": "textures/title_score.png"},
            "title_option": {"file": "textures/title_option.png"},
            "title_quit": {"file": "textures/title_quit.png"},
            "ssel_bg": {"file": "textures/ssel_bg.png"},
            "ssel_frame": {"file": "textures/ssel_frame.png"},
            "ssel_btn_back": {"file": "textures/ssel_btn_back.png"},
            "ssel_btn_next": {"file": "textures/ssel_btn_next.png"},
            "ssel_btn_play": {"file": "textures/ssel_btn_play.png"},
            "ssel_btn_exit": {"file": "textures/ssel_btn_exit.png"},
            "cursor": {"file": "textures/cursor.png"},
            "cfg_back": {"file": "textures/cfg_back.png"},
            "cfg_parts": {"file": "textures/cfg_parts.png"},
            "cfg_mesbox": {"file": "textures/cfg_mesbox.png"},
            "fade_swirl": {"file": "textures/fade_swirl.png"},
            "fade_windmill": {"file": "textures/fade_windmill.png"},
            "now_loading": {"file": "textures/now_loading.png"},
        },
        "screens": {
            "title": {
                "background": "title_back",
                "menu_x": 105,
                "frame_height": 47,
                "selected_frame": 1,
                "unselected_mod": 255,
                "items": [
                    {"sprite": name, "y": y}
                    for (name, _), y in zip(TITLE_ITEMS, TITLE_YS)
                ],
            },
            "select": {
                "background": "ssel_bg",
                "frame": {"sprite": "ssel_frame", "x": 368, "y": 80, "w": 543, "h": 229},
                "song_card": {"x": 376, "y": 87, "w": 528, "h": 216},
                "song_data": {"x": 439, "y": 332, "w": 400, "h": 294},
                "buttons": {
                    "back": {"sprite": "ssel_btn_back", "x": 248, "y": 588, "frame_height": 46},
                    "next": {"sprite": "ssel_btn_next", "x": 863, "y": 588, "frame_height": 46},
                    "play": {"sprite": "ssel_btn_play", "x": 550, "y": 647, "frame_height": 50},
                    "exit": {"sprite": "ssel_btn_exit", "x": 1065, "y": 680, "frame_height": 26},
                },
            },
            "option": {
                "background": "cfg_back",
                "parts": "cfg_parts",
                "mesbox": "cfg_mesbox",
            },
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
            "auto_tint": "#808080",
            "active_tint": "#FFFFFF",
        },
    }
    (OUT / "ui.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def main() -> None:
    global OUT, TEX
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, default=OUT,
                        help="output UI pack directory (default: assets/ui/default)")
    args = parser.parse_args()
    OUT = args.out.resolve()
    TEX = OUT / "textures"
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
    make_continue_count()
    make_continue_info()
    make_alphabet()
    make_title_back()
    make_title_items()
    make_ssel_bg()
    make_ssel_frame()
    make_select_button("ssel_btn_back", "BEFORE", 168, 46)
    make_select_button("ssel_btn_next", "NEXT", 168, 46)
    make_select_button("ssel_btn_play", "PLAY", 180, 50, size=26)
    make_select_button("ssel_btn_exit", "EXIT", 106, 26, size=15)
    make_cursor()
    make_cfg_back()
    make_cfg_parts()
    make_cfg_mesbox()
    make_fade_masks()
    make_now_loading()
    make_manifest()
    print(f"default UI written to {OUT}")


if __name__ == "__main__":
    main()
