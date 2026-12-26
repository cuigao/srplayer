#!/usr/bin/env python3
"""Build the showcase soundtrack from the continuous SR01 game audio.

Timeline (video seconds):
  0.0 - 17.0   opening + menu: SR01 source from trace0.song_s - 17.0 to trace0.song_s
  17.0 - 70.5  existing trace-rendered gameplay audio (preview audio)
  70.5 - 169.5 continue SR01 from the paused source position at the end of gameplay;
               fade in briefly, play at 0.80 gain, fade out last 4.5s before the end.

No synthetic pad is used.
"""

from __future__ import annotations

import argparse
import csv
import os
import subprocess
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SR = 48000
TOTAL = 169.5


def decode_audio(path: Path) -> np.ndarray:
    raw = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", str(path), "-f", "f32le", "-ac", "2",
         "-ar", str(SR), "-"],
        check=True, stdout=subprocess.PIPE,
    ).stdout
    return np.frombuffer(raw, dtype=np.float32).reshape(-1, 2).copy()


def read_wav_float(path: Path) -> np.ndarray:
    with wave.open(str(path), "rb") as w:
        assert w.getframerate() == SR and w.getnchannels() == 2 and w.getsampwidth() == 2
        data = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").reshape(-1, 2)
    return data.astype(np.float32) / 32768.0


def fit_to_length(src: np.ndarray, n: int) -> np.ndarray:
    if len(src) >= n:
        return src[:n].copy()
    out = np.zeros((n, 2), dtype=np.float32)
    out[:len(src)] = src
    return out


def fade_in(sig: np.ndarray, seconds: float, gain: float = 1.0) -> None:
    n = min(len(sig), int(seconds * SR))
    if n > 0:
        sig[:n] *= (np.linspace(0.0, 1.0, n, dtype=np.float32)[:, None] * gain)


def fade_out(sig: np.ndarray, start_s: float, end_s: float) -> None:
    a = int(start_s * SR)
    b = min(len(sig), int(end_s * SR))
    if b > a:
        k = np.linspace(1.0, 0.0, b - a, dtype=np.float32)[:, None]
        sig[a:b] *= k
    if b < len(sig):
        sig[b:] = 0.0


def resolve_input(rel: str) -> Path:
    """Prefer out/<rel> (live working dir), fall back to the archive snapshot."""
    live = ROOT / "out" / rel
    if live.exists():
        return live
    archive = os.environ.get("SR_OUT_ARCHIVE")
    snapshot_root = Path(archive).resolve() if archive else ROOT / "archive" / "out-archive"
    snapshot = snapshot_root / rel
    if snapshot.exists():
        return snapshot
    return live


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--song", default=str(ROOT / "data/songs/SR01/audio/song.ogg"))
    ap.add_argument("--preview-wav", default="",
                    help="default: out/video/preview/sr01_preview_audio.wav, then archive snapshot")
    ap.add_argument("--trace", default="",
                    help="default: out/video/preview/sr01_preview_video.mp4.trace.csv, then archive snapshot")
    ap.add_argument("--out", default=str(ROOT / "out/video/build/final_audio_v2.wav"))
    ap.add_argument("--archive", default="",
                    help="fallback snapshot root (default archive/out-archive, or SR_OUT_ARCHIVE)")
    ap.add_argument("--outro-gain", type=float, default=0.80)
    ap.add_argument("--intro-gain", type=float, default=0.85)
    args = ap.parse_args()
    if args.archive:
        os.environ["SR_OUT_ARCHIVE"] = str(Path(args.archive).resolve())
    preview_wav = Path(args.preview_wav) if args.preview_wav else resolve_input(
        "video/preview/sr01_preview_audio.wav")
    trace_path = Path(args.trace) if args.trace else resolve_input(
        "video/preview/sr01_preview_video.mp4.trace.csv")

    with trace_path.open(encoding="utf-8-sig", newline="") as f:
        rows = list(csv.DictReader(f))
    trace0_song = float(rows[0]["song_s"])
    last_song = float(rows[-1]["song_s"])

    song = decode_audio(Path(args.song))
    preview = read_wav_float(preview_wav)

    total_n = int(round(TOTAL * SR))
    out = np.zeros((total_n, 2), dtype=np.float32)

    # 1) 0 - 17s intro lead-in, ending exactly at the first gameplay song time.
    intro_start = trace0_song - 17.0
    i0 = int(round(max(0.0, intro_start) * SR))
    intro = fit_to_length(song[i0:i0 + int(17.0 * SR)], int(17.0 * SR))
    fade_in(intro, 0.2, args.intro_gain)
    out[:int(17.0 * SR)] = intro

    # 2) 17 - 70.5s trace-rendered gameplay audio.
    g0 = int(17.0 * SR)
    g1 = int(70.5 * SR)
    game = fit_to_length(preview, g1 - g0)
    out[g0:g1] = game

    # 3) 70.5 - TOTAL continue the song from the paused source position.
    out_start = last_song
    n_rest = total_n - g1
    s0 = int(round(out_start * SR))
    tail = fit_to_length(song[s0:s0 + n_rest], n_rest)
    tail *= args.outro_gain
    fade_in(tail, 0.3, 1.0)
    fade_out(tail, (TOTAL - 5.0) - 70.5, (TOTAL - 0.5) - 70.5)
    out[g1:] = tail

    peak = float(np.max(np.abs(out)))
    if peak > 0.99:
        out *= 0.99 / peak
    pcm = np.clip(out * 32768.0, -32768, 32767).astype("<i2")
    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(out_path), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())

    def rms(a: float, b: float) -> float:
        seg = out[int(a * SR):int(b * SR)]
        return float(np.sqrt(np.mean(seg.astype(np.float64) ** 2)))

    print(f"wrote {out_path} duration={len(out)/SR:.3f}s peak={np.max(np.abs(out)):.3f}")
    print(f"  intro start_song={intro_start:.3f} rms={rms(0,17):.4f}")
    print(f"  gameplay rms={rms(17,70.5):.4f}")
    print(f"  tail start_song={last_song:.3f} rms={rms(70.5, TOTAL - 5.0):.4f} end_rms={rms(TOTAL - 2.5, TOTAL):.4f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
