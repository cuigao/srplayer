"""Compare the clone TimelineClock update window with the original judge.hit.

The retail update (0x451FD7 / 0x451FDD) keeps a two-value window:

    now = current stream position          (every update)
    lo  = now                              (only when delta > 0)

The judge runs before this update, so it uses the window stored at the end of
the previous update. This tool replays `flow.trace` through that model and
compares the window with `judge.hit` `nowLo/now`.

Usage:
  python tools/analysis/clock_window_compare.py <hook.log> [--emit-input <csv>]

`--emit-input` writes `tick,lane,lo` rows from the model window for `srreplay`.
"""

from __future__ import annotations

import json
import sys

from out_paths import out_path

QUANTUM = 882


def main() -> int:
    argv = sys.argv[1:]
    emit_path = None
    if "--emit-input" in argv:
        i = argv.index("--emit-input")
        if i + 1 >= len(argv):
            print("--emit-input needs a path")
            return 1
        emit_path = argv[i + 1]
        del argv[i:i + 2]
    path = argv[0] if argv else str(out_path("game-run/dinput_trace2.log"))
    traces = []
    hits = {}
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if '"op":"flow.trace"' in line:
                o = json.loads(line)
                if o.get("state") == 3:
                    traces.append(o)
            elif '"op":"judge.hit"' in line:
                o = json.loads(line)
                hits.setdefault(o["frame"], []).append(o)

    traces.sort(key=lambda o: o["frame"])
    if not traces or not hits:
        print("missing data: traces=%d hits=%d" %
              (len(traces), sum(len(v) for v in hits.values())))
        return 1

    # Initialize from the first stored window, then advance with the next
    # trace's now (the stream position read by that update).
    now = traces[0]["now"]
    lo = traces[0]["lo"]

    max_dlo = 0
    max_dhi = 0
    worst = None
    total = 0

    # Single pass: record the model window before each update, then compare
    # hits at that frame, then apply the update.
    windows = {}
    now = traces[0]["now"]
    lo = traces[0]["lo"]
    for i, t in enumerate(traces):
        windows[t["frame"]] = (lo, now)
        raw = traces[i + 1]["now"] if i + 1 < len(traces) else t["now"]
        q = (raw // QUANTUM) * QUANTUM
        if raw > 0:
            q += 2
        delta = t.get("delta", 0)
        if delta > 0 or q != now:
            now = q
            if delta > 0:
                lo = now

    if emit_path is not None:
        rows = []
        for frame, lane_hits in sorted(hits.items()):
            if frame not in windows:
                continue
            lo, hi = windows[frame]
            for h in lane_hits:
                rows.append((hi, h["lane"], lo))
        with open(emit_path, "w", encoding="utf-8") as handle:
            handle.write("tick,lane,lo\n")
            for hi, lane, lo in rows:
                handle.write(f"{hi},{lane},{lo}\n")
        print("wrote %s rows=%d" % (emit_path, len(rows)))

    for frame, lane_hits in sorted(hits.items()):
        if frame not in windows:
            continue
        lo, hi = windows[frame]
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
    print("model window vs original: max dlo=%d words, max dhi=%d words" %
          (max_dlo, max_dhi))
    if worst is not None:
        print("worst lo: dlo=%d dhi=%d frame=%d lane=%d orig_lo=%d orig_hi=%d" %
              worst)
    if abs(max_dlo) <= 4 and abs(max_dhi) <= 4:
        print("OK: window model matches within %d words (%.2f ms)" %
              (max(abs(max_dlo), abs(max_dhi)),
               max(abs(max_dlo), abs(max_dhi)) / 88.2))
        return 0
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
