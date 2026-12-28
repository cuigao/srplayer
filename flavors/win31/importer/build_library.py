r"""Build a complete Win3.1 multi-song library from local sr-song/1 packages.

Usage:
  python flavors/win31/importer/build_library.py `
      --songs-dir ..\..\..\data\songs --out out\win31\library `
      --ui-dir ..\..\..\assets\ui\original [--max-seconds 0]

Output:
  <out>/LIBRARY.INI
  <out>/SONGS/<ID>/PACK.INI CHART.TXT BOTTOM.DAT NOTE.DAT CLEF.DAT
                 LAMP.DAT CARD.DAT CG.SCR CGnn.DAT AUDIO.WAV
"""

from __future__ import annotations

import argparse
import json
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import win31_import  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]


def _id_key(item):
    sid = item[0]
    m = re.match(r"^SR(\d+)$", sid)
    if m:
        return (0, int(m.group(1)), sid)
    if sid == "DEMO":
        return (2, 0, sid)
    return (1, 0, sid)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--songs-dir", default="data/songs")
    parser.add_argument("--out", default="out/win31/library")
    parser.add_argument("--ui-dir", default="")
    parser.add_argument("--max-seconds", type=float, default=0.0)
    parser.add_argument("--only", default="")
    parser.add_argument("--no-presets", action="store_true")
    args = parser.parse_args()

    songs_dir = Path(args.songs_dir)
    if not songs_dir.is_dir():
        alt = ROOT.parents[2] / args.songs_dir
        if alt.is_dir():
            songs_dir = alt
    if not songs_dir.is_dir():
        raise SystemExit(f"songs dir not found: {songs_dir}")
    ui_dir = Path(args.ui_dir) if args.ui_dir else None
    if ui_dir is not None and not ui_dir.is_dir():
        alt_ui = ROOT.parents[2] / args.ui_dir
        if alt_ui.is_dir():
            ui_dir = alt_ui
        else:
            ui_dir = None
    only = {v.strip().upper() for v in args.only.split(",") if v.strip()}

    entries = []
    for d in sorted(songs_dir.iterdir()):
        sj = d / "song.json"
        if not d.is_dir() or not sj.is_file():
            continue
        try:
            meta = json.loads(sj.read_text(encoding="utf-8-sig"))
        except Exception:
            continue
        if meta.get("format") != "sr-song/1":
            continue
        sid = re.sub(r"[^A-Z0-9_]", "", str(meta.get("id", d.name)).upper())[:8] or "SONG"
        if only and sid not in only:
            continue
        entries.append((sid, d, meta))
    entries.sort(key=lambda item: _id_key(item))
    if not entries:
        raise SystemExit("no song packages found")

    out = Path(args.out)
    songs_out = out / "SONGS"
    out.mkdir(parents=True, exist_ok=True)
    if songs_out.exists():
        shutil.rmtree(songs_out)
    songs_out.mkdir(parents=True)

    manifest = ["COUNT=%d" % len(entries)]
    results = []
    preset_dir = Path(__file__).resolve().parent / "presets"
    for i, (sid, song_dir, meta) in enumerate(entries):
        dest = songs_out / sid
        overrides = None
        if not args.no_presets:
            p = preset_dir / f"{sid}.json"
            if p.is_file():
                overrides = json.loads(p.read_text(encoding="utf-8-sig"))
        print(f"[{i + 1}/{len(entries)}] import {sid} <- {song_dir}", flush=True)
        result = win31_import.build_pack(
            song_dir, dest, args.max_seconds, False, "auto", 0.0, 1.05,
            ui_dir, None, overrides)
        title = result.get("title", sid)
        subtitle = result.get("subtitle", "")
        manifest += [
            f"SONG{i}={sid}",
            f"TITLE{i}={title}",
            f"SUBTITLE{i}={subtitle}",
            f"NOTES{i}={result['notes']}",
            f"DURATION{i}={result['duration_ms']}",
            f"CG{i}={result.get('cg_images', 0)}",
            f"AUDIO{i}={1 if result.get('audio_seconds', 0) > 0 else 0}",
        ]
        results.append(result)
        print(f"    notes={result['notes']} lanes={result['lanes']} "
              f"dur={result['duration_ms']}ms cg={result['cg_images']} "
              f"audio={result['audio_seconds']}s", flush=True)
    (out / "LIBRARY.INI").write_text("\n".join(manifest) + "\n", encoding="ascii")
    print("wrote", out / "LIBRARY.INI", "songs", len(entries))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
