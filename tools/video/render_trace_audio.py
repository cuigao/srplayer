#!/usr/bin/env python3
"""Render an offline audio track that follows a capture trace.

The trace is written by `srplayer --capture-script ... --capture-video ...`
as `<video>.trace.csv`. Each row describes one captured video frame (song
time, playing state, speed). This script decodes the original song, follows
the same per-frame transport trace, applies pitch-preserving tempo changes
with ffmpeg, and writes a 48 kHz stereo WAV whose length equals the video
duration. It does not capture the system audio device.
"""

from __future__ import annotations

import argparse
import csv
import subprocess
import wave
from pathlib import Path

import numpy as np


def decode_song(ffmpeg: str, song: Path, sample_rate: int) -> np.ndarray:
    raw = subprocess.run(
        [ffmpeg, "-v", "error", "-i", str(song), "-f", "f32le", "-ac", "2",
         "-ar", str(sample_rate), "-"],
        check=True, stdout=subprocess.PIPE,
    ).stdout
    return np.frombuffer(raw, dtype=np.float32).reshape(-1, 2).copy()


def atempo_chain(factor: float) -> str:
    remaining = factor
    filters = []
    while remaining > 2.0:
        filters.append("atempo=2.0")
        remaining /= 2.0
    while remaining < 0.5:
        filters.append("atempo=0.5")
        remaining /= 0.5
    filters.append(f"atempo={remaining:.6f}")
    return ",".join(filters)


def render_chunk(song: np.ndarray, src0: float, src1: float, out_samples: int,
                 sample_rate: int, ffmpeg: str) -> np.ndarray:
    i0 = max(0, int(round(src0 * sample_rate)))
    i1 = min(len(song), int(round(src1 * sample_rate)))
    seg = song[i0:i1]
    if len(seg) == 0:
        return np.zeros((out_samples, 2), dtype=np.float32)
    src_dur = max(1e-9, (i1 - i0) / sample_rate)
    out_dur = out_samples / sample_rate
    factor = src_dur / out_dur
    proc = subprocess.run(
        [ffmpeg, "-v", "error", "-f", "f32le", "-ar", str(sample_rate), "-ac", "2",
         "-i", "-", "-af", atempo_chain(factor), "-f", "f32le",
         "-ar", str(sample_rate), "-ac", "2", "-"],
        input=seg.astype("<f4").tobytes(), check=True, stdout=subprocess.PIPE,
    )
    stretched = np.frombuffer(proc.stdout, dtype=np.float32).reshape(-1, 2).astype(np.float32)
    if len(stretched) >= out_samples:
        stretched = stretched[:out_samples]
    else:
        pad = np.zeros((out_samples - len(stretched), 2), dtype=np.float32)
        stretched = np.vstack([stretched, pad])
    fade = min(len(stretched) // 2, max(1, int(0.002 * sample_rate)))
    if fade > 0 and len(stretched) > 2 * fade:
        ramp = np.linspace(0.0, 1.0, fade, dtype=np.float32)[:, None]
        stretched[:fade] *= ramp
        stretched[-fade:] *= ramp[::-1]
    return stretched


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--trace", required=True, help="capture trace CSV")
    ap.add_argument("--song", required=True, help="original song audio file")
    ap.add_argument("--out", required=True, help="output WAV path")
    ap.add_argument("--fps", type=int, default=60)
    ap.add_argument("--sample-rate", type=int, default=48000)
    ap.add_argument("--ffmpeg", default="ffmpeg")
    args = ap.parse_args()

    trace = Path(args.trace)
    with trace.open(encoding="utf-8-sig", newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise SystemExit("empty capture trace")
    fps = args.fps
    sr = args.sample_rate
    if sr % fps != 0:
        raise SystemExit("sample rate must be divisible by fps")
    spf = sr // fps
    n = len(rows)

    song = decode_song(args.ffmpeg, Path(args.song), sr)
    song_s = [float(r["song_s"]) for r in rows]
    playing = [int(r["playing"]) for r in rows]
    speed = [float(r["speed"]) for r in rows]

    # Per-frame valid continuous source segments. Jumps (seek/loop) and
    # pauses become silence in the audio timeline.
    valid = [False] * n
    seg_start = [0.0] * n
    seg_end = [0.0] * n
    for k in range(n):
        if not playing[k]:
            continue
        s0 = song_s[k]
        if k + 1 < n:
            s1 = song_s[k + 1]
            delta = s1 - s0
            expect = speed[k] / fps
            if (s1 <= s0 or delta > 0.08 or
                    abs(delta - expect) > 0.015 + 0.06 * max(speed[k], 1.0)):
                continue
        else:
            s1 = s0 + speed[k] / fps
        valid[k] = True
        seg_start[k] = s0
        seg_end[k] = s1

    chunks: list[tuple[int, int]] = []
    k = 0
    while k < n:
        if not valid[k]:
            k += 1
            continue
        start = k
        k += 1
        while k < n and valid[k]:
            step_prev = (speed[k - 1] - speed[k - 2]
                         if k - 2 >= start and valid[k - 2] else 0.0)
            step_cur = speed[k] - speed[k - 1]
            if abs(step_cur - step_prev) > 0.003:
                break
            k += 1
        chunks.append((start, k))

    out = np.zeros((n * spf, 2), dtype=np.float32)
    for a, b in chunks:
        start_sample = a * spf
        out_samples = (b - a) * spf
        out[start_sample:start_sample + out_samples] = render_chunk(
            song, seg_start[a], seg_end[b - 1], out_samples, sr, args.ffmpeg
        )

    peak = float(np.max(np.abs(out))) if out.size else 0.0
    if peak > 0.98:
        out *= 0.98 / peak
    pcm = np.clip(out * 32767.0, -32768, 32767).astype("<i2")
    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(out_path), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(pcm.tobytes())
    print(f"wrote {out_path} duration={len(out) / sr:.3f}s chunks={len(chunks)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
