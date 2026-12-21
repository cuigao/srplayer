#!/usr/bin/env python3
"""Measure SDL2 vs DirectInput keyboard latency with Interception injection.

Requires:
  * build-input-probe/Release/srinput_probe.exe (tools/win32/input/CMakeLists.txt)
  * local Interception driver + local/tools/Interception/build/interception.dll
  * a foreground-capable desktop session

The probe injects keydown/keyup strokes at the keyboard driver stack and records
QPC timestamps around injection and at SDL_PollEvent / IDirectInput8 GetDeviceData.
Results are written under out/input_latency_probe/ (gitignored).

Skips with exit 0 when the probe/driver is unavailable.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROBE = ROOT / "build-input-probe" / "Release" / "srinput_probe.exe"
INTERCEPTION = ROOT / "local" / "tools" / "Interception" / "build" / "interception.dll"
OUT = ROOT / "out" / "input_latency_probe"


def run_probe(args: list[str], timeout: int = 180) -> list[dict[str, str]]:
    csv_path = OUT / "raw_tmp.csv"
    if csv_path.exists():
        csv_path.unlink()
    result = subprocess.run(
        [str(PROBE), "--dll", str(INTERCEPTION), "--csv", str(csv_path), *args],
        cwd=ROOT, capture_output=True, text=True, encoding="utf-8",
        errors="replace", timeout=timeout)
    if result.returncode != 0:
        raise RuntimeError(
            f"probe failed rc={result.returncode}: {result.stderr[-500:]}")
    if not csv_path.exists():
        raise RuntimeError("probe produced no CSV")
    with csv_path.open(newline="", encoding="utf-8") as handle:
        return list(csv.DictReader(handle))


def stats(rows: list[dict[str, str]]) -> dict[str, object]:
    timeouts = sum(1 for r in rows if r.get("timeout") == "1")
    mismatches = sum(1 for r in rows if r.get("matched") != "1")
    repeats = sum(1 for r in rows if r.get("repeat") == "1")
    latencies = sorted(int(r["latency_us"]) for r in rows
                       if r.get("timeout") != "1" and r.get("latency_us"))
    if not latencies:
        return {"n": len(rows), "timeouts": timeouts, "mismatches": mismatches,
                "repeats": repeats, "missing": True}
    n = len(latencies)
    p95 = latencies[max(0, math.ceil(n * 0.95) - 1)]
    send_calls = sorted(int(r["send_after_us"]) - int(r["send_before_us"])
                        for r in rows if r.get("timeout") != "1")
    return {
        "n": n, "timeouts": timeouts, "mismatches": mismatches,
        "repeats": repeats,
        "min_us": latencies[0],
        "median_us": latencies[n // 2],
        "p95_us": p95,
        "max_us": latencies[-1],
        "mean_us": int(round(sum(latencies) / n)),
        "send_call_median_us": send_calls[len(send_calls) // 2] if send_calls else 0,
    }


def run_condition(mode: str, poll: str, trials: int, keys: list[str] | None) -> list[dict[str, str]]:
    args = ["--mode", mode, "--poll", poll, "--trials", str(trials),
            "--gap-ms", "12", "--hold-ms", "3"]
    if keys:
        args += ["--keys", ",".join(keys)]
    else:
        args += ["--key", "a"]
    rows = run_probe(args)
    tag = f"{mode}_{poll}" + ("_chord" if keys else "")
    with (OUT / f"{tag}.csv").open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)
    return rows


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--trials", type=int, default=300,
                        help="spin single-key trials per mode")
    parser.add_argument("--cadence-trials", type=int, default=200,
                        help="30/60/144Hz single-key trials per mode/poll")
    parser.add_argument("--chord-trials", type=int, default=100,
                        help="A+S chord trials per mode")
    parser.add_argument("--skip-if-unavailable", action="store_true", default=True)
    args = parser.parse_args()

    if not PROBE.exists() or not INTERCEPTION.exists():
        print("input latency probe: skipped (probe exe or interception.dll missing)")
        return 0
    OUT.mkdir(parents=True, exist_ok=True)

    try:
        # Quick availability check (also verifies device 1 is a keyboard).
        run_probe(["--mode", "sdl", "--poll", "spin", "--trials", "1",
                   "--gap-ms", "8", "--hold-ms", "2"])
    except Exception as exc:
        print(f"input latency probe: skipped ({exc})")
        return 0

    summary: dict[str, object] = {}
    single: dict[str, object] = {}
    print("single-key latency (us, key A):")
    print("  mode    poll   n    min  median    p95    max   mean  timeouts mismatch repeats")
    for mode in ("sdl", "dinput"):
        for poll in ("spin", "30", "60", "144"):
            trials = args.trials if poll == "spin" else args.cadence_trials
            rows = run_condition(mode, poll, trials, None)
            s = stats(rows)
            single[f"{mode}_{poll}"] = s
            if s.get("missing"):
                print(f"  {mode:6s} {poll:5s} MISSING {s}")
            else:
                print(f"  {mode:6s} {poll:5s} {s['n']:4d} {s['min_us']:6d} "
                      f"{s['median_us']:7d} {s['p95_us']:6d} {s['max_us']:6d} "
                      f"{s['mean_us']:6d} {s['timeouts']:9d} {s['mismatches']:8d} "
                      f"{s['repeats']:7d}")
    summary["single"] = single

    chord: dict[str, object] = {}
    print("\nA+S simultaneous chord (spin):")
    for mode in ("sdl", "dinput"):
        rows = run_condition(mode, "spin", args.chord_trials, ["a", "s"])
        by_trial: dict[int, list[dict[str, str]]] = {}
        for row in rows:
            by_trial.setdefault(int(row["trial"]), []).append(row)
        deltas = []
        order_match = 0
        complete = 0
        for trial_rows in by_trial.values():
            if (len(trial_rows) == 2 and
                    all(r.get("matched") == "1" and r.get("timeout") != "1"
                        for r in trial_rows)):
                complete += 1
                ordered = sorted(trial_rows, key=lambda r: int(r["recv_us"]))
                deltas.append(int(ordered[1]["recv_us"]) - int(ordered[0]["recv_us"]))
                if ordered[0]["key"] == "a" and ordered[1]["key"] == "s":
                    order_match += 1
        deltas.sort()
        info = {
            "trials": len(by_trial), "complete": complete,
            "order_a_then_s": order_match,
            "arrival_delta_median_us": deltas[len(deltas) // 2] if deltas else None,
            "arrival_delta_p95_us": deltas[max(0, math.ceil(len(deltas) * 0.95) - 1)] if deltas else None,
            "arrival_delta_max_us": deltas[-1] if deltas else None,
            "row_stats": stats(rows),
        }
        chord[mode] = info
        print(f"  {mode}: complete={complete}/{len(by_trial)} "
              f"order_a_then_s={order_match} "
              f"delta_median={info['arrival_delta_median_us']}us "
              f"p95={info['arrival_delta_p95_us']}us "
              f"max={info['arrival_delta_max_us']}us")
    summary["chord"] = chord

    sweep: dict[str, object] = {}
    print("\n30-key scancode sweep (spin):")
    for mode in ("sdl", "dinput"):
        rows = run_probe(["--mode", mode, "--poll", "spin", "--sweep",
                          "--gap-ms", "8", "--hold-ms", "2"])
        with (OUT / f"{mode}_sweep.csv").open("w", newline="", encoding="utf-8") as handle:
            writer = csv.DictWriter(handle, fieldnames=list(rows[0].keys()))
            writer.writeheader()
            writer.writerows(rows)
        s = stats(rows)
        keys_seen = sorted(r["key"] for r in rows if r.get("matched") == "1")
        sweep[mode] = {"stats": s, "keys_matched": len(keys_seen),
                       "keys_expected": len(rows)}
        print(f"  {mode}: rows={len(rows)} matched={len(keys_seen)} "
              f"timeouts={s.get('timeouts')} mismatches={s.get('mismatches')} "
              f"median={s.get('median_us')}us max={s.get('max_us')}us")
    summary["sweep"] = sweep

    (OUT / "summary.json").write_text(
        json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(f"\nwrote {OUT / 'summary.json'}")
    return 1 if any(isinstance(v, dict) and v.get("timeouts") for v in single.values()) else 0


if __name__ == "__main__":
    raise SystemExit(main())
