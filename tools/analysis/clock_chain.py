#!/usr/bin/env python3
"""Summarise an srhook JSONL trace for the SR clock chain.

Usage:
    python tools/analysis/clock_chain.py out/game-run/trace.log

The trace is produced by tools/win32/srhook.dll.  This script only reads the
JSONL file; it needs no game data.  Relevant ops:

    judge.hit       key-down judgement (now / lo / noteTime / tms)
    judge.trace     per-Present judgement state (now / lo / noteTime)
    winmm.timegettime   wall clock reads (caller = SR.exe+RVA)
    winmm.timer     timeSetEvent period
    dsound.buffer   DirectSound buffer create (bytes / rate / channels)
    clock.sample    per-Present play/write cursor + cached now
"""

from __future__ import annotations

import json
import math
import sys


def load(path):
    rows = []
    with open(path, encoding="utf-8", errors="ignore") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                rows.append(json.loads(line))
            except json.JSONDecodeError:
                pass
    return rows


def fit(rows, xk, yk):
    pts = [(r[xk], r[yk]) for r in rows if xk in r and yk in r]
    if len(pts) < 3:
        return None
    n = len(pts)
    sx = sum(x for x, _ in pts)
    sy = sum(y for _, y in pts)
    sxx = sum(x * x for x, _ in pts)
    sxy = sum(x * y for x, y in pts)
    denom = n * sxx - sx * sx
    if denom == 0:
        return None
    slope = (n * sxy - sx * sy) / denom
    intercept = (sy - slope * sx) / n
    residuals = [y - (slope * x + intercept) for x, y in pts]
    rms = math.sqrt(sum(r * r for r in residuals) / n)
    return slope, intercept, rms, n


def gcd_of(values):
    result = 0
    for value in values:
        result = math.gcd(result, abs(int(value)))
    return result


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 1
    rows = load(argv[1])
    ops = {}
    for row in rows:
        op = row.get("op", "?")
        ops[op] = ops.get(op, 0) + 1

    print("ops:", ", ".join(f"{k}={v}" for k, v in sorted(ops.items()))[:2000])

    hits = [r for r in rows if r.get("op") == "judge.hit"]
    traces = [r for r in rows if r.get("op") == "judge.trace"]

    print("\n== judgement clock (`now`) ==")
    for name, group, xk in (("judge.hit", hits, "tms"),
                            ("judge.trace", traces, None)):
        if not group:
            print(f"{name}: none")
            continue
        if xk is None:
            # judge.trace has t (seconds) rather than tms.
            for row in group:
                if "t" in row:
                    row["tms"] = row["t"] * 1000.0
            xk = "tms"
        result = fit(group, xk, "now")
        if result:
            slope, intercept, rms, n = result
            print(f"{name}: n={n} d(now)/d(ms)={slope:.3f} "
                  f"(expect ~88.2) rms={rms:.1f} words")
        ordered = sorted(group, key=lambda r: r.get(xk, 0))
        deltas = [b["now"] - a["now"] for a, b in zip(ordered, ordered[1:])
                  if b.get("now", 0) > a.get("now", 0)]
        if deltas:
            step = gcd_of(deltas)
            print(f"  smallest quantum = {step} words "
                  f"({step / 88.2:.2f} ms at 88200 words/s)")
            print(f"  top deltas: {sorted(set(deltas), key=deltas.count, reverse=True)[:6]}")

    print("\n== wall clock reads ==")
    tgt = [r for r in rows if r.get("op") == "winmm.timegettime"]
    if tgt:
        callers = {}
        for row in tgt:
            callers[row.get("caller", "?")] = callers.get(row.get("caller", "?"), 0) + 1
        print(f"timeGetTime calls={len(tgt)} callers={callers}")
        ts = [r["t"] for r in tgt if "t" in r]
        if len(ts) > 2:
            dts = sorted(b - a for a, b in zip(ts, ts[1:]) if b > a)
            median = dts[len(dts) // 2]
            print(f"  call interval median={median * 1000:.1f} ms")
    for row in rows:
        if row.get("op") == "winmm.timer":
            print(f"  timeSetEvent: delay={row.get('delay')} "
                  f"resolution={row.get('resolution')}")
            break

    print("\n== DirectSound buffers ==")
    seen = {}
    for row in rows:
        if row.get("op") == "dsound.buffer":
            seen[row.get("id")] = row
    for bid, row in sorted(seen.items()):
        if row.get("primary"):
            continue
        print(f"  id={bid} bytes={row.get('bytes')} "
              f"rate={row.get('rate')} channels={row.get('channels')}")

    print("\n== clock.sample (if SRHOOK_CLOCK_WATCH=1) ==")
    samples = [r for r in rows if r.get("op") == "clock.sample"]
    if not samples:
        print("  none (either not enabled or GetCurrentPosition failed)")
    else:
        by_id = {}
        for row in samples:
            by_id.setdefault(row.get("id"), []).append(row)
        for bid, group in sorted(by_id.items()):
            group.sort(key=lambda r: r["t"])
            print(f"  id={bid} n={len(group)} "
                  f"play[{group[0].get('play')}..{group[-1].get('play')}] "
                  f"now[{group[0].get('now')}..{group[-1].get('now')}]")

    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
