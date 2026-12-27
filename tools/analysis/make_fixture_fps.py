"""Generate render-rate fixtures from a recorded 60 Hz Play trace.

The original audio/input wall timeline is resampled at fps = 30/60/144. The
audio cursor uses the recorded `now` at the sampled wall time; delta is the
accumulated 30 Hz logic ticks. Input events are placed on the first sampled
frame at or after the recorded DInput event.

Usage:
  python tools/analysis/make_fixture_fps.py <hook.log> <out-dir> <fps> [seconds]
"""

from __future__ import annotations

from out_paths import out_path

import bisect
import json
import os
import sys


def main() -> int:
    log_path = sys.argv[1] if len(sys.argv) > 1 else str(out_path("game-run/dinput_trace2.log"))
    out_dir = sys.argv[2] if len(sys.argv) > 2 else "out/fixture_fps60"
    fps = int(sys.argv[3]) if len(sys.argv) > 3 else 60
    seconds = float(sys.argv[4]) if len(sys.argv) > 4 else 60.0
    audio_shift = int(sys.argv[5]) if len(sys.argv) > 5 else 0
    input_shift = int(sys.argv[6]) if len(sys.argv) > 6 else 0
    os.makedirs(out_dir, exist_ok=True)

    traces = []
    events = []
    with open(log_path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if '"op":"flow.trace"' in line:
                o = json.loads(line)
                if o.get("state") == 3 and "now" in o:
                    traces.append(o)
            elif '"op":"dinput.event"' in line:
                events.append(json.loads(line))
    traces.sort(key=lambda o: o["tms"])
    if not traces:
        print("no state 3 traces with now")
        return 1

    start_ms = traces[0]["tms"]
    end_ms = start_ms + seconds * 1000.0
    times = [t["tms"] for t in traces]
    nows = [t["now"] for t in traces]

    def now_at(ms: float) -> int:
        i = bisect.bisect_right(times, ms) - 1
        if i < 0:
            return 0
        return nows[i]

    frames = []
    prev_tick = 0
    count = int(round(seconds * fps))
    for i in range(count + 1):
        t_ms = start_ms + i * 1000.0 / fps
        audio = now_at(t_ms) + audio_shift
        # Exact wall-time 30 Hz tick index: avoids epoch-ms float drift that
        # turns repeated deltas (e.g. 2) into 1/3/2 cycles.
        tick = (i * 30) // fps
        delta = tick - prev_tick
        prev_tick = tick
        frames.append((i, max(0, audio), max(0, delta), 3, t_ms))

    frame_by_time = {f[4]: f[0] for f in frames}
    frame_times = [f[4] for f in frames]
    rows = []
    for e in events:
        if e.get("ofs", 0x1000) >= 0x100:
            continue
        value = e.get("value", 0)
        if value not in (0, 0x80):
            continue
        # The DInput event's frame maps to the recorded trace's tms.
        frame = e.get("frame")
        src = next((t for t in traces if t.get("frame") == frame), None)
        if src is None:
            continue
        t_ms = src["tms"]
        if t_ms < start_ms or t_ms > end_ms:
            continue
        idx = bisect.bisect_left(frame_times, t_ms)
        if idx >= len(frames):
            idx = len(frames) - 1
        idx = max(0, min(len(frames) - 1, frames[idx][0] + input_shift))
        rows.append((idx, e["ofs"], value))
    rows.sort()

    with open(os.path.join(out_dir, "frames.csv"), "w", encoding="utf-8") as out:
        out.write("index,audio,delta,state\n")
        for i, audio, delta, state, _ in frames:
            out.write(f"{i},{audio},{delta},{state}\n")
    with open(os.path.join(out_dir, "inputs.csv"), "w", encoding="utf-8") as out:
        out.write("index,dik,value\n")
        for idx, dik, value in rows:
            out.write(f"{idx},{dik},{value}\n")
    print("fps", fps, "seconds", seconds, "frames", len(frames), "inputs", len(rows))
    print("audio", frames[0][1], "->", frames[-1][1])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
