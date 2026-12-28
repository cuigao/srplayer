"""Convert an sr-song/1 package into a Win3.1 Player resource pack.

Inputs are canonical `sr-song/1` packages (e.g. data/songs/demo or output of
the mainline `srimport` command).  This importer is host-side only; it does not
parse retail or editor formats directly.

Usage:
  python flavors/win31/importer/win31_import.py `
      --song data/songs/demo --out out/win31/pack [--max-seconds 60]

Output (8.3 uppercase names):
  PACK.INI   key=value manifest
  CHART.TXT  time_ms,vk,lane  (one note per line, sorted)
  BG.DAT     320x240 4bpp bottom-up raw, fixed 16-color palette
  AUDIO.WAV  optional PCM 8-bit mono 11025 Hz (or omitted if silent)
"""

from __future__ import annotations

import argparse
import json
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unicodedata
import wave
from array import array
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import art_style  # noqa: E402
import win31_ui_import  # noqa: E402

TICKS_PER_SECOND = 88200
WORDS_PER_MS = 88.2
AUDIO_RATE = 11025


def lane_for_key(key: str) -> int:
    """Same playable keyboard mapping as the mainline hard chart."""
    table = {
        "a": 0, "s": 1, "d": 2, "f": 3, "g": 8, "h": 9, "j": 4, "k": 5,
        "l": 6, ";": 7, "q": 10, "w": 11, "e": 12, "r": 13, "t": 18,
        "y": 19, "u": 14, "i": 15, "o": 16, "p": 17, "z": 20, "x": 21,
        "c": 22, "v": 23, "b": 28, "n": 29, "m": 24, ",": 25, ".": 26,
        "/": 27,
    }
    return table.get(key.lower(), 0)


def vk_for_key(key: str) -> int:
    """Windows 3.1 virtual-key code sent by WM_KEYDOWN for a chart key."""
    c = key.upper()
    if "A" <= c <= "Z" or "0" <= c <= "9":
        return ord(c)
    return {";": 0xBA, ",": 0xBC, ".": 0xBE, "/": 0xBF}.get(key, ord("A"))


def ascii_text(value: str, fallback: str, upper: bool = True) -> str:
    text = value if value.strip() else fallback
    # Fold accents (Lycéenne -> Lyceenne) before ASCII replacement.
    text = unicodedata.normalize("NFKD", text)
    text = "".join(ch for ch in text if not unicodedata.combining(ch))
    if upper:
        text = text.upper()
    text = "".join(ch if 32 <= ord(ch) < 127 else "?" for ch in text)
    text = text.replace("\n", " ").replace("\r", " ").strip()
    return text[:40] or fallback


def parse_chart(path: Path, max_seconds: float) -> tuple[list[tuple[int, int, int]], int]:
    import csv

    max_tick = int(max_seconds * TICKS_PER_SECOND) if max_seconds > 0 else None
    notes: list[tuple[int, int, int]] = []
    with path.open("r", encoding="utf-8-sig", newline="") as handle:
        for row in csv.DictReader(handle):
            key = (row.get("key") or "").strip().lower()
            if not key:
                continue
            tick = int(row["tick"])
            if max_tick is not None and tick > max_tick:
                continue
            time_ms = int(round(tick / WORDS_PER_MS))
            notes.append((time_ms, vk_for_key(key), lane_for_key(key)))
    notes.sort(key=lambda item: (item[0], item[2]))
    lanes = max((n[2] for n in notes), default=7) + 1
    return notes, lanes


def write_wav_pcm_u8_mono(path: Path, samples: bytes, rate: int = AUDIO_RATE) -> None:
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(1)
        out.setframerate(rate)
        out.writeframes(samples)


def resample_wav_to_u8(src: Path, dst: Path, rate: int = AUDIO_RATE,
                       max_seconds: float = 0.0) -> float:
    with wave.open(str(src), "rb") as w:
        channels = w.getnchannels()
        width = w.getsampwidth()
        src_rate = w.getframerate()
        frames = w.getnframes()
        raw = w.readframes(frames)
    if width == 1:
        vals = array("B", raw)
        vals = [int((v - 128) * 256) for v in vals]
    elif width == 2:
        vals = array("h")
        vals.frombytes(raw)
        if sys.byteorder != "little":
            vals.byteswap()
    elif width == 3:
        vals = []
        for i in range(0, len(raw), 3):
            v = int.from_bytes(raw[i:i + 3], "little", signed=True)
            vals.append(v >> 8)
    elif width == 4:
        vals = array("i")
        vals.frombytes(raw)
        if sys.byteorder != "little":
            vals.byteswap()
        vals = [v >> 16 for v in vals]
    else:
        raise ValueError(f"unsupported WAV sample width: {width}")

    if channels > 1:
        mono = []
        for i in range(0, len(vals), channels):
            chunk = vals[i:i + channels]
            mono.append(sum(chunk) // len(chunk))
        vals = mono

    limit = int(max_seconds * src_rate) if max_seconds > 0 else len(vals)
    limit = min(limit, len(vals))
    out_count = int(limit * rate / src_rate)
    out = bytearray(out_count)
    # Nearest-neighbour downsampling is enough for a 1990s 8-bit mono BGM.
    for i in range(out_count):
        si = int(i * src_rate / rate)
        if si >= limit:
            si = limit - 1
        sample = vals[si] if si >= 0 else 0
        out[i] = max(0, min(255, (sample >> 8) + 128))
    write_wav_pcm_u8_mono(dst, bytes(out), rate)
    return out_count / float(rate)


def convert_audio(src: Path, dst: Path, max_seconds: float) -> float:
    if not src.is_file():
        return 0.0
    if src.suffix.lower() == ".wav":
        return resample_wav_to_u8(src, dst, max_seconds=max_seconds)
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise RuntimeError(f"ffmpeg is required to convert {src}")
    with tempfile.TemporaryDirectory() as tmp:
        tmp_wav = Path(tmp) / "src.wav"
        cmd = [ffmpeg, "-y", "-loglevel", "error", "-i", str(src),
               "-ac", "1", "-ar", str(AUDIO_RATE), "-acodec", "pcm_u8", str(tmp_wav)]
        subprocess.run(cmd, check=True)
        return resample_wav_to_u8(tmp_wav, dst, max_seconds=max_seconds)


def build_pack(song_dir: Path, out_dir: Path, max_seconds: float,
               no_audio: bool, bg_mode: str, dither: float,
               contrast: float, ui_dir: Path | None = None,
               cg_options: dict | None = None,
               cg_overrides: dict | None = None) -> dict:
    song_json = song_dir / "song.json"
    if not song_json.is_file():
        raise FileNotFoundError(f"missing {song_json}")
    meta = json.loads(song_json.read_text(encoding="utf-8-sig"))
    if meta.get("format") != "sr-song/1":
        raise ValueError("expected sr-song/1 package")

    charts = meta.get("charts") or {}
    chart_rel = charts.get("hard") or charts.get("normal") or charts.get("easy")
    if not chart_rel:
        raise ValueError("song has no chart")
    notes, lanes = parse_chart(song_dir / chart_rel, max_seconds)

    title_obj = meta.get("title") or {}
    sub_obj = meta.get("subtitle") or {}
    title = title_obj.get("en") or title_obj.get("zh") or title_obj.get("ja") or meta.get("id", "SONG")
    subtitle = sub_obj.get("en") or sub_obj.get("zh") or sub_obj.get("ja") or ""

    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "BG.DAT").unlink(missing_ok=True)
    with (out_dir / "CHART.TXT").open("w", encoding="ascii", newline="\n") as handle:
        for time_ms, vk, lane in notes:
            handle.write(f"{time_ms},{vk},{lane}\n")

    # Stylized SR UI sprites + bottom overlay + CG timeline.
    if bg_mode == "none":
        ui_info = win31_ui_import.build_ui(out_dir, ui_dir)
        cg_info = win31_ui_import.build_cgs(out_dir, song_dir, meta, 0.0,
                                            dither, contrast, cg_options,
                                            cg_overrides)
    else:
        ui_info = win31_ui_import.build_ui(out_dir, ui_dir)
        cg_info = win31_ui_import.build_cgs(out_dir, song_dir, meta,
                                            max_seconds, dither, contrast,
                                            cg_options, cg_overrides)

    # Audio: always 8-bit mono 11025 Hz PCM, capped to max_seconds.
    audio_out = out_dir / "AUDIO.WAV"
    audio_duration = 0.0
    audio_file = (meta.get("audio") or {}).get("file") or ""
    if not no_audio and audio_file and (song_dir / audio_file).is_file():
        audio_duration = convert_audio(song_dir / audio_file, audio_out, max_seconds)
    else:
        audio_out.unlink(missing_ok=True)

    card_info = win31_ui_import.build_card(out_dir, song_dir, meta)

    last_note_ms = notes[-1][0] if notes else 0
    duration_ms = int(round(max(audio_duration * 1000.0,
                                last_note_ms + 2000.0 if notes else 0.0,
                                10000.0)))
    if max_seconds > 0:
        duration_ms = min(duration_ms, int(max_seconds * 1000))

    pack_lines = [
        f"ID={ascii_text(str(meta.get('id', 'SONG')), 'SONG')}",
        f"TITLE={ascii_text(str(title), 'SONG')}",
        f"SUBTITLE={ascii_text(str(subtitle), '')}",
        f"NOTES={len(notes)}",
        f"LANES={max(1, lanes)}",
        f"DURATIONMS={duration_ms}",
        "CG=CG.SCR",
        "UI=BOTTOM.DAT",
        "CARD=CARD.DAT",
        f"AUDIO={'AUDIO.WAV' if audio_out.is_file() else ''}",
        "FORMAT=WIN31PACK1",
    ]
    (out_dir / "PACK.INI").write_text("\n".join(pack_lines) + "\n", encoding="ascii")
    return {
        "song": str(song_dir),
        "out": str(out_dir),
        "notes": len(notes),
        "lanes": max(1, lanes),
        "duration_ms": duration_ms,
        "audio_seconds": round(audio_duration, 3),
        **ui_info,
        **cg_info,
        **card_info,
        "title": ascii_text(str(title), "SONG"),
        "subtitle": ascii_text(str(subtitle), ""),
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--song", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--max-seconds", type=float, default=60.0,
                        help="0 = full song; default caps BGM/chart to 60s")
    parser.add_argument("--no-audio", action="store_true")
    parser.add_argument("--bg-mode", choices=("auto", "procedural", "none"),
                        default="auto")
    parser.add_argument("--dither", type=float, default=0.0)
    parser.add_argument("--contrast", type=float, default=1.05)
    parser.add_argument("--ui-dir", default="",
                        help="original UI pack dir (e.g. assets/ui/original); "
                             "falls back to procedural 16-color UI")
    parser.add_argument("--cg-fit", choices=("cover", "contain"), default="cover")
    parser.add_argument("--cg-focus-x", type=float, default=0.5)
    parser.add_argument("--cg-focus-y", type=float, default=0.5)
    parser.add_argument("--cg-smooth", type=float, default=1.0)
    parser.add_argument("--cg-dither", choices=("selective", "ordered", "fs", "none"),
                        default="selective")
    parser.add_argument("--cg-dither-strength", type=float, default=0.22)
    parser.add_argument("--cg-edge-threshold", type=int, default=42)
    parser.add_argument("--cg-saturation", type=float, default=1.0)
    parser.add_argument("--cg-gamma", type=float, default=1.0)
    parser.add_argument("--cg-mode", choices=("raster", "vector"),
                        default="raster")
    parser.add_argument("--cg-posterize", type=int, default=8)
    parser.add_argument("--cg-outline", type=int, default=1)
    parser.add_argument("--cg-outline-color", type=int, default=0)
    parser.add_argument("--cg-overrides", default="",
                        help="JSON file with per-image CG style overrides")
    parser.add_argument("--no-cg-preset", action="store_true",
                        help="do not auto-load importer/presets/<ID>.json")
    args = parser.parse_args()
    ui_dir = Path(args.ui_dir) if args.ui_dir else None
    if ui_dir is not None and not ui_dir.is_dir():
        ui_dir = None
    if ui_dir is None:
        env_ui = os.environ.get("SR_WIN31_UI_DIR", "").strip()
        if env_ui and Path(env_ui).is_dir():
            ui_dir = Path(env_ui)
    cg_options = {
        "fit": args.cg_fit, "focus_x": args.cg_focus_x,
        "focus_y": args.cg_focus_y, "smooth": args.cg_smooth,
        "dither": args.cg_dither, "dither_strength": args.cg_dither_strength,
        "edge_threshold": args.cg_edge_threshold,
        "saturation": args.cg_saturation, "gamma": args.cg_gamma,
        "contrast": args.contrast, "mode": args.cg_mode,
        "posterize": args.cg_posterize, "outline": args.cg_outline,
        "outline_color": args.cg_outline_color,
    }
    cg_overrides = {}
    # Per-image preset by song id, then explicit overrides win.
    if not args.no_cg_preset:
        try:
            song_meta = json.loads((Path(args.song) / "song.json").read_text(encoding="utf-8-sig"))
            sid = str(song_meta.get("id", "")).upper()
            preset = Path(__file__).resolve().parent / "presets" / f"{sid}.json"
            if sid and preset.is_file():
                cg_overrides.update(json.loads(preset.read_text(encoding="utf-8-sig")))
        except Exception:
            pass
    if args.cg_overrides and Path(args.cg_overrides).is_file():
        cg_overrides.update(json.loads(Path(args.cg_overrides).read_text(encoding="utf-8-sig")))
    if not cg_overrides:
        cg_overrides = None
    result = build_pack(Path(args.song), Path(args.out), args.max_seconds,
                        args.no_audio, args.bg_mode, args.dither, args.contrast,
                        ui_dir, cg_options, cg_overrides)
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
