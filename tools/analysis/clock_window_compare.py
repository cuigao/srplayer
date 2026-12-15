"""Compare the clone TimelineClock window with the original judge.hit window.

The clone derives the Original-mode scan window as:

    hi = quantize(rawWords)          # floor to 882-word quantum
    lo = previous scan's hi          # 0..3 quanta behind

This tool replays the original `flow.trace` (now, delta) through that formula
and compares `[lo, hi]` with the original `judge.hit` `nowLo/now`.

Usage:
  python tools/analysis/clock_window_compare.py <hook.log>
"""

from __future__ import annotations

import json
import sys

QUANTUM = 882


def main() -> int:
    path = sys.argv[1] if len(sys.argv) > 1 else "out/game-run/dinput_trace2.log"
    traces = []
    hits = {}
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if '"op":"flow.trace"' in line:
                o = json.loads(line)
                if o.get("state") == 3 and o.get("now", 0) > 0:
                    traces.append(o)
            elif '"op":"judge.hit"' in line:
                o = json.loads(line)
                hits.setdefault(o["frame"], []).append(o)

    if not traces or not hits:
        print("missing data: traces=%d hits=%d" % (len(traces), sum(len(v) for v in hits.values())))
        return 1

    last_scan = -1
    window = {}
    for t in traces:
        hi = (t["now"] // QUANTUM) * QUANTUM
        changed = hi != last_scan
        scan = changed or t.get("delta", 0) > 0
        lo = last_scan if last_scan >= 0 else hi
        if scan:
            last_scan = hi
        window[t["frame"]] = (lo, hi)

    frames = sorted(window)
    max_dlo = 0
    max_dhi = 0
    worst = None
    total = 0
    for frame, lane_hits in sorted(hits.items()):
        if frame in window:
            use = frame
        else:
            before = [f for f in frames if f <= frame]
            if not before:
                continue
            use = before[-1]
        lo, hi = window[use]
        for h in lane_hits:
            total += 1
            dlo = lo - h["nowLo"]
            dhi = hi - h["now"]
            if abs(dlo) > abs(max_dlo):
                max_dlo = dlo
            if abs(dhi) > abs(max_dhi):
                max_dhi = dhi
            if worst is None or abs(dlo) > abs(worst[0]):
                worst = (dlo, dhi, frame, h["lane"], h["nowLo"], h["now"])
    print("hits=%d" % total)
    print("clone window vs original: max dlo=%d words, max dhi=%d words" %
          (max_dlo, max_dhi))
    if worst is not None:
        print("worst lo: dlo=%d dhi=%d frame=%d lane=%d orig_lo=%d orig_hi=%d" %
              worst)
    if abs(max_dlo) <= 4 and abs(max_dhi) <= 4:
        print("OK: clone window derivation matches within %d words (%.2f ms)" %
              (max(abs(max_dlo), abs(max_dhi)),
               max(abs(max_dlo), abs(max_dhi)) / 88.2))
        return 0
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
