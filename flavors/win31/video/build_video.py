"""Compose the Win3.1 demo video: game capture (left) + slide rail (right)."""

from __future__ import annotations

import argparse
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
HERE = Path(__file__).resolve().parent


def run(cmd):
    print(" ".join(f'"{c}"' if " " in str(c) else str(c) for c in cmd), flush=True)
    subprocess.run(cmd, check=True)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--record", default=str(ROOT / "out" / "win31" / "video" / "record.json"))
    ap.add_argument("--slides-dir", default=str(ROOT / "out" / "win31" / "video" / "slides"))
    ap.add_argument("--out", default=str(ROOT / "out" / "win31" / "video" / "SR_win31_demo_1080p60.mp4"))
    ap.add_argument("--crf", type=int, default=18)
    args = ap.parse_args()

    record_path = Path(args.record).resolve()
    rec = json.loads(record_path.read_text(encoding="utf-8"))
    slides = json.loads((HERE / "slides" / "slides.json").read_text(encoding="utf-8"))
    slides_dir = Path(args.slides_dir).resolve()
    out_path = Path(args.out).resolve()
    out_path.parent.mkdir(parents=True, exist_ok=True)

    main_cap = max(rec["capture_files"], key=lambda f: f["size"])
    cap_path = Path(main_cap["path"])
    t0 = main_cap["ctime"]
    ev = rec["events"]

    def rel(key: str) -> float:
        return float(ev[key]) - t0

    play = rel("play_enter")
    result = rel("result")
    end = rel("result_end")
    if end <= result:
        end = result + 8.0

    # Slide start times relative to the start of the 640x480 capture segment.
    starts = [
        0.0,
        max(0.8, rel("run_dialog") - 0.25),
        max(2.0, rel("select_enter") - 0.05),
        play + 0.20,
        play + 20.0,
        play + 60.0,
        play + 90.0,
        play + 125.0,
        play + 155.0,
        result - 0.15,
    ]
    if len(starts) != len(slides):
        raise SystemExit(f"slide count mismatch: {len(slides)} slides")

    # Build the 480x1080 rail track from the rendered cards.
    rail_lines = ["ffconcat version 1.0"]
    timeline = []
    for i, slide in enumerate(slides):
        start = starts[i]
        stop = starts[i + 1] if i + 1 < len(starts) else end
        if stop <= start:
            continue
        card = slides_dir / f"{i:02d}_{slide['id']}.png"
        if not card.is_file():
            raise SystemExit(f"missing slide card: {card}")
        rail_lines.append(f"file '{card.as_posix()}'")
        rail_lines.append(f"duration {stop - start:.3f}")
        timeline.append({"index": i, "id": slide["id"], "start": round(start, 3), "end": round(stop, 3)})
    # ffconcat needs the final image repeated so its duration is honored.
    last_card = slides_dir / f"{len(slides) - 1:02d}_{slides[-1]['id']}.png"
    rail_lines.append(f"file '{last_card.as_posix()}'")
    rail_ffconcat = out_path.parent / "rail.ffconcat"
    rail_ffconcat.write_text("\n".join(rail_lines) + "\n", encoding="utf-8")
    timeline_path = out_path.parent / "timeline.json"
    timeline_path.write_text(json.dumps({
        "main_capture": str(cap_path),
        "duration": round(end, 3),
        "play_start": round(play, 3),
        "result": round(result, 3),
        "slides": timeline,
    }, ensure_ascii=False, indent=2), encoding="utf-8")

    rail_mp4 = out_path.parent / "rail.mp4"
    run([
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "warning",
        "-f", "concat", "-safe", "0", "-i", str(rail_ffconcat),
        "-vf", "fps=60,format=rgb24",
        "-c:v", "libx264", "-preset", "veryfast", "-crf", "10",
        "-pix_fmt", "yuv444p", "-t", f"{end:.3f}", str(rail_mp4),
    ])

    # Compose left 1440x1080 game capture + right 480x1080 slide rail.
    fc = (
        f"[0:v]trim=end={end:.3f},setpts=PTS-STARTPTS,"
        f"scale=1440:1080:flags=neighbor,pad=1920:1080:0:0:color=0x0d131c[game];"
        f"[1:v]trim=end={end:.3f},setpts=PTS-STARTPTS[rail];"
        f"[game][rail]overlay=1440:0:shortest=1,fps=60,format=yuv420p,"
        f"fade=t=in:st=0:d=0.35,fade=t=out:st={max(0.0, end - 1.2):.3f}:d=1.2[v];"
        f"[0:a]atrim=end={end:.3f},asetpts=PTS-STARTPTS,aresample=48000,"
        f"afade=t=in:st=0:d=0.3,afade=t=out:st={max(0.0, end - 1.2):.3f}:d=1.2[a]"
    )
    run([
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "warning",
        "-i", str(cap_path), "-i", str(rail_mp4),
        "-filter_complex", fc, "-map", "[v]", "-map", "[a]",
        "-c:v", "libx264", "-preset", "medium", "-crf", str(args.crf),
        "-pix_fmt", "yuv420p", "-r", "60",
        "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart",
        "-t", f"{end:.3f}", str(out_path),
    ])
    print(f"output: {out_path} ({out_path.stat().st_size} bytes) duration={end:.2f}s", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
