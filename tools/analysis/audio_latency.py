#!/usr/bin/env python3
"""Measure output->loopback latency with a click.

This is a local measurement helper, not an original-game claim. It plays a
short click on an output device and records a loopback/stereo-mix input,
then reports the delay between scheduled click and recorded envelope peak.

Usage:
  python tools/analysis/audio_latency.py --list
  python tools/analysis/audio_latency.py --output 16 --input 19 --runs 5
"""

from __future__ import annotations

import argparse
import statistics
import sys

import numpy as np
import sounddevice as sd


def list_devices() -> None:
    for i, dev in enumerate(sd.query_devices()):
        print(
            f"{i:2d} in={dev['max_input_channels']} out={dev['max_output_channels']} "
            f"{dev['name']} [{dev['hostapi']}]"
        )


def measure(output: int, input_dev: int, rate: int, runs: int) -> list[float]:
    duration = 1.0
    click_at = 0.2
    click_len = 0.01
    t = np.arange(int(duration * rate)) / rate
    click = np.zeros_like(t)
    start = int(click_at * rate)
    end = start + int(click_len * rate)
    click[start:end] = 0.9 * np.sin(2 * np.pi * 1000 * t[start:end])
    click = np.column_stack([click, click]).astype(np.float32)

    delays: list[float] = []
    for _ in range(runs):
        rec = sd.playrec(
            click,
            samplerate=rate,
            channels=2,
            dtype="float32",
            device=(input_dev, output),
            blocking=True,
        )
        mono = np.abs(rec).mean(axis=1)
        # ignore the scheduled click window and find the first strong peak
        env = np.convolve(mono, np.ones(64) / 64, mode="same")
        if float(env.max()) < 0.01:
            raise RuntimeError(
                "no loopback signal captured; route the output to the "
                "selected input or use a host API with loopback")
        threshold = max(0.02, float(env.max()) * 0.3)
        idx = np.argmax(env > threshold)
        delays.append((idx / rate - click_at) * 1000.0)
    return delays


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--output", type=int, default=16)
    ap.add_argument("--input", type=int, default=19)
    ap.add_argument("--rate", type=int, default=48000)
    ap.add_argument("--runs", type=int, default=5)
    args = ap.parse_args()

    if args.list:
        list_devices()
        return 0

    try:
        delays = measure(args.output, args.input, args.rate, args.runs)
    except Exception as exc:  # noqa: BLE001 - local diagnostic
        print(f"measurement failed: {exc}", file=sys.stderr)
        return 1

    print("runs_ms:", ", ".join(f"{d:.2f}" for d in delays))
    print(f"median_ms: {statistics.median(delays):.2f}")
    print(f"min_ms: {min(delays):.2f}")
    print(f"max_ms: {max(delays):.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
