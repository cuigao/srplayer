"""Build a deterministic fixture from a recorded original hook log.

Outputs:
  frames.csv   index,audio,delta
  inputs.csv   index,dik,value

`audio` is the stream position (words) read by the retail update for that
frame. The recorded `flow.trace` is logged before the update, so frame i's
stored now is trace[i].now and the stream position read at i is the next
trace's now. `delta` is the update delta of frame i.

The fixture covers the first contiguous state-3 (Play) segment; retry runs are
excluded.

Usage:
  python tools/analysis/make_fixture.py <hook.log> <out-dir>
      [audio_shift] [input_shift] [retry_offset] [abort_offset] [tail_frames]
      [play_tail_frames]

`play_tail_frames > 0` keeps only the last N state-3 frames before state 4
for fast original FAIL/CLEAR/RETRY fixture validation.

FAIL/CLEAR/ABORT fixtures that end on a state-5 frame get a short deterministic
Fade tail (default 8 frames, delta 1) so the Done/result transition is inside
the fixture window.
"""

from __future__ import annotations

from out_paths import out_path

import json
import os
import sys


def main() -> int:
    log_path = sys.argv[1] if len(sys.argv) > 1 else str(out_path("game-run/dinput_trace2.log"))
    out_dir = sys.argv[2] if len(sys.argv) > 2 else "out/fixture"
    audio_shift = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    input_shift = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    retry_offset = int(sys.argv[5]) if len(sys.argv) > 5 else -1
    abort_offset = int(sys.argv[6]) if len(sys.argv) > 6 else -1
    tail_frames = int(sys.argv[7]) if len(sys.argv) > 7 else 8
    play_tail_frames = int(sys.argv[8]) if len(sys.argv) > 8 else 0
    os.makedirs(out_dir, exist_ok=True)

    traces = []
    events = []
    with open(log_path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if '"op":"flow.trace"' in line:
                o = json.loads(line)
                traces.append(o)
            elif '"op":"dinput.event"' in line:
                events.append(json.loads(line))

    traces.sort(key=lambda o: o["frame"])
    # First contiguous Free Play segment: state 3 (Play), then 4/6/5
    # (Track3/RetryWait/Fade). A retry starts a new state-3 segment, which is
    # excluded.
    segment = []
    started = False
    in_play = True
    for t in traces:
        state = t.get("state")
        if not started:
            if state == 3:
                started = True
                segment.append(t)
            continue
        if state == 3:
            if in_play:
                segment.append(t)
                continue
            break
        if state in (4, 6, 5):
            in_play = False
            segment.append(t)
            continue
        break
    if not segment:
        print("no state 3 segment")
        return 1
    # Older traces may not have now/lo. Reconstruct the audio cursor from the
    # game-time `t` relative to the original first Play frame (88,200 words/s).
    start_t = segment[0]["t"]

    # Optional short Play lead-in for faster original validation: keep only
    # the last N state-3 frames before the first state-4 transition.
    if play_tail_frames > 0:
        first4 = next((i for i, t in enumerate(segment) if t.get("state") == 4),
                      None)
        if first4 is not None and first4 > play_tail_frames:
            segment = segment[first4 - play_tail_frames:]

    def audio_of(t):
        if "now" in t:
            return t["now"]
        return int(round((t["t"] - start_t) * 88200.0))

    # The stream position read at frame i is the stored now of the next
    # recorded update (state 3 or the following state 4).
    all_by_frame = {o["frame"]: o for o in traces}
    ordered = sorted(traces, key=lambda o: o["frame"])
    next_now = {}
    for i, t in enumerate(ordered):
        next_now[t["frame"]] = audio_of(ordered[i + 1]) if i + 1 < len(ordered) else audio_of(t)

    frame_index = {t["frame"]: i for i, t in enumerate(segment)}
    frame_rows = []
    for i, t in enumerate(segment):
        audio = next_now.get(t["frame"], audio_of(t))
        if t.get("state") == 3:
            nxt = segment[i + 1] if i + 1 < len(segment) else None
            if nxt is None or nxt.get("state") != 3:
                # Keep the last Play position instead of the stopped stream's
                # zero so the retail stream-end check still sees the end.
                audio = audio_of(t)
        audio += audio_shift
        frame_rows.append((i, max(0, audio), t.get("delta", 0), t.get("state", 3)))

    # A recorded log can end on the last state-5 frame just before the result
    # transition (FAIL/CLEAR/ABORT). Append a short deterministic Fade tail so
    # the Done/result frame is inside the fixture window for both readers.
    if frame_rows and frame_rows[-1][3] == 5:
        last_audio = frame_rows[-1][1]
        tail_start = len(frame_rows)
        for k in range(max(0, tail_frames)):
            frame_rows.append((tail_start + k, last_audio, 1, 5))

    with open(os.path.join(out_dir, "frames.csv"), "w", encoding="utf-8") as out:
        out.write("index,audio,delta,state\n")
        for i, audio, delta, state in frame_rows:
            out.write(f"{i},{audio},{delta},{state}\n")

    rows = []
    for e in events:
        if e.get("frame") not in frame_index:
            continue
        value = e.get("value", 0)
        if value not in (0, 0x80):
            continue
        if e.get("ofs", 0x1000) >= 0x100:
            continue
        idx = frame_index[e["frame"]]
        rows.append((max(0, idx + input_shift), e["ofs"], value))
    rows.sort()
    if retry_offset >= 0:
        retry_frames = [i for i, t in enumerate(segment) if t.get("state") == 6]
        if retry_frames:
            idx = retry_frames[0] + retry_offset
            # Enter: down for 3 fixture frames, then up.
            rows.append((max(0, idx), 0x1C, 0x80))
            rows.append((max(0, idx + 3), 0x1C, 0x00))
            rows.sort()
    if abort_offset >= 0:
        # Esc held for 70 fixture frames (~1 s at 60 FPS; 30 logic ticks).
        rows.append((max(0, abort_offset), 0x01, 0x80))
        rows.append((max(0, abort_offset + 70), 0x01, 0x00))
        rows.sort()
    with open(os.path.join(out_dir, "inputs.csv"), "w", encoding="utf-8") as out:
        out.write("index,dik,value\n")
        for idx, dik, value in rows:
            out.write(f"{idx},{dik},{value}\n")

    print("state3 frames", len(segment), "tail frames", len(frame_rows) - len(segment),
          "input events", len(rows))
    print("first frame", segment[0]["frame"], "audio", next_now.get(segment[0]["frame"], 0),
          "delta", segment[0].get("delta", 0))
    print("last frame", segment[-1]["frame"], "audio", next_now.get(segment[-1]["frame"], 0),
          "delta", segment[-1].get("delta", 0))
    print("wrote", os.path.join(out_dir, "frames.csv"), "and inputs.csv")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
