"""Validate DInput event timestamps against the original judge window.

`SRHOOK_DINPUT_TRACE=1` installs 5-byte entry detours on
`IDirectInput8::CreateDevice` and the device's GetDeviceData/GetDeviceState/Poll
and logs `dinput.event` with `dwTimeStamp`. It keeps the real DirectInput
objects intact (replacing their vtable made CreateDevice return E_INVALIDARG).

The grade is still frame-quantized: the original computes the distance to the
`[nowLo, now]` window, not to the DInput event timestamp and not to `now`
alone. This tool reports both:

  * event time vs note time (input timing; should follow the injected send);
  * window distance vs note time (grade; must reproduce the original grade).

Usage:
  python tools/analysis/dinput_event_compare.py <hook.log> [--emit-input <csv>]

`--emit-input` writes `tick,lane,lo` rows (hi/lane/nowLo) for `srreplay`.
"""

from __future__ import annotations

import json
import sys

from out_paths import out_path

PERFECT = 1176
GREAT = 4704
GOOD = 9408

DIK_LANE = {
    0x10: 10, 0x11: 11, 0x12: 12, 0x13: 13, 0x14: 18, 0x15: 19,
    0x16: 14, 0x17: 15, 0x18: 16, 0x19: 17,
    0x1E: 0, 0x1F: 1, 0x20: 2, 0x21: 3, 0x22: 8, 0x23: 9,
    0x24: 4, 0x25: 5, 0x26: 6, 0x27: 7,
    0x2C: 20, 0x2D: 21, 0x2E: 22, 0x2F: 23,
    0x30: 28, 0x31: 29, 0x32: 24,
}

GRADE_NAME = {0: "Miss", 1: "Good", 2: "Great", 3: "Perfect"}


def grade_for(distance: int) -> int:
    if distance <= PERFECT:
        return 3
    if distance <= GREAT:
        return 2
    if distance <= GOOD:
        return 1
    return 0


def window_distance(note: int, lo: int, hi: int) -> int:
    if note < lo:
        return lo - note + 1
    if note > hi:
        return note - hi
    return 0


def load(log_path: str):
    traces = []
    events = []
    hits = []
    with open(log_path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if '"op":"flow.trace"' in line:
                o = json.loads(line)
                if o.get("state") == 3 and o.get("now", 0) > 0:
                    traces.append(o)
            elif '"op":"dinput.event"' in line:
                events.append(json.loads(line))
            elif '"op":"judge.hit"' in line:
                hits.append(json.loads(line))
    return traces, events, hits


def fit_audio_clock(traces):
    n = len(traces)
    sx = sum(t["tms"] for t in traces)
    sy = sum(t["now"] for t in traces)
    sxx = sum(t["tms"] * t["tms"] for t in traces)
    sxy = sum(t["tms"] * t["now"] for t in traces)
    a = (n * sxy - sx * sy) / (n * sxx - sx * sx)
    b = (sy - a * sx) / n
    return a, b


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
    log_path = argv[0] if argv else str(out_path("game-run/dinput_trace2.log"))
    traces, events, hits = load(log_path)

    if emit_path is not None:
        rows = sorted((h["now"], h["lane"], h["nowLo"]) for h in hits)
        with open(emit_path, "w", encoding="utf-8") as handle:
            handle.write("tick,lane,lo\n")
            for hi, lane, lo in rows:
                handle.write(f"{hi},{lane},{lo}\n")
        print("wrote %s rows=%d" % (emit_path, len(rows)))

    if not traces or not events or not hits:
        print("missing trace data: traces=%d events=%d hits=%d" %
              (len(traces), len(events), len(hits)))
        return 0 if emit_path is not None else 1
    a, b = fit_audio_clock(traces)
    print("audio clock fit: %.4f words/ms (%.1f words/s), traces=%d" %
          (a, a * 1000.0, len(traces)))
    print("events=%d hits=%d" % (len(events), len(hits)))

    downs = [e for e in events if e["value"] & 0x80]
    by_lane = {}
    for e in downs:
        lane = DIK_LANE.get(e["ofs"])
        if lane is not None:
            by_lane.setdefault(lane, []).append(a * e["stamp"] + b)
    for lane in by_lane:
        by_lane[lane].sort()

    hits_by_lane = {}
    for h in hits:
        hits_by_lane.setdefault(h["lane"], []).append(h)
    for lane in hits_by_lane:
        hits_by_lane[lane].sort(key=lambda h: h["noteTime"])

    event_deltas = []
    window_ok = 0
    event_ok = 0
    matched = 0
    for lane, lane_hits in sorted(hits_by_lane.items()):
        lane_events = by_lane.get(lane, [])
        if len(lane_events) != len(lane_hits):
            print("lane %d: events=%d hits=%d" % (lane, len(lane_events), len(lane_hits)))
        for h, event_now in zip(lane_hits, lane_events):
            matched += 1
            event_delta = h["noteTime"] - event_now
            event_deltas.append(event_delta)
            if grade_for(abs(event_delta)) == h["grade"]:
                event_ok += 1
            dist = window_distance(h["noteTime"], h["nowLo"], h["now"])
            if grade_for(dist) == h["grade"]:
                window_ok += 1
            else:
                print("window mismatch lane=%d note=%d lo=%d hi=%d dist=%d original=%s" %
                      (lane, h["noteTime"], h["nowLo"], h["now"], dist,
                       GRADE_NAME.get(h["grade"])))

    print("matched=%d" % matched)
    if event_deltas:
        print("event delta words: min=%d max=%d mean=%.1f (input timing)" %
              (min(event_deltas), max(event_deltas),
               sum(event_deltas) / len(event_deltas)))
    print("event-time grade match: %d/%d (diagnostic; grade is not event-based)" %
          (event_ok, matched))
    print("window [nowLo,now] grade match: %d/%d" % (window_ok, matched))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
