"""Validate a built Win3.1 multi-song library (LIBRARY.INI + SONGS/<ID>)."""

from __future__ import annotations

import argparse
import re
import struct
import sys
import wave
from pathlib import Path

EIGHT_THREE = re.compile(r"^[A-Z0-9_~!#$%^&(){}\-]{1,8}(\.[A-Z0-9_~!#$%^&(){}\-]{1,3})?$")


def parse_ini(path: Path):
    data = {}
    for line in path.read_text(encoding="ascii", errors="replace").splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            data[k.strip()] = v.strip()
    return data


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("library")
    args = parser.parse_args()
    root = Path(args.library)
    ini = parse_ini(root / "LIBRARY.INI")
    count = int(ini.get("COUNT", "0"))
    errors = []
    total_bytes = 0
    for i in range(count):
        sid = ini.get(f"SONG{i}", "")
        if not sid:
            errors.append(f"missing SONG{i}")
            continue
        d = root / "SONGS" / sid
        if not d.is_dir():
            errors.append(f"{sid}: missing dir {d}")
            continue
        if not EIGHT_THREE.match(sid):
            errors.append(f"{sid}: not 8.3 name")
        for name in ("PACK.INI", "CHART.TXT", "BOTTOM.DAT", "NOTE.DAT",
                     "CLEF.DAT", "LAMP.DAT", "CARD.DAT", "CG.SCR"):
            p = d / name
            if not p.is_file():
                errors.append(f"{sid}: missing {name}")
            elif not EIGHT_THREE.match(name):
                errors.append(f"{sid}: bad 8.3 file {name}")
        pack = parse_ini(d / "PACK.INI")
        notes = int(pack.get("NOTES", "0"))
        chart_lines = [l for l in (d / "CHART.TXT").read_text(encoding="ascii").splitlines() if l.strip()] if (d / "CHART.TXT").is_file() else []
        if notes != len(chart_lines):
            errors.append(f"{sid}: PACK NOTES {notes} != CHART lines {len(chart_lines)}")
        if notes > 512:
            errors.append(f"{sid}: notes {notes} > MAX_NOTES 512")
        for name, size in (("BOTTOM.DAT", 14400), ("NOTE.DAT", 2080),
                           ("CLEF.DAT", 812), ("LAMP.DAT", 224),
                           ("CARD.DAT", 6336)):
            p = d / name
            if p.is_file() and p.stat().st_size != size:
                errors.append(f"{sid}: {name} size {p.stat().st_size} != {size}")
        cg_lines = [l for l in (d / "CG.SCR").read_text(encoding="ascii").splitlines() if l.strip()] if (d / "CG.SCR").is_file() else []
        if len(cg_lines) > 64:
            errors.append(f"{sid}: CG events {len(cg_lines)} > 64")
        for line in cg_lines:
            parts = line.split(",")
            if len(parts) != 3:
                errors.append(f"{sid}: bad CG.SCR line {line!r}")
                continue
            cg = d / parts[1]
            if not cg.is_file() or cg.stat().st_size != 24000:
                errors.append(f"{sid}: bad CG file {parts[1]}")
            elif not EIGHT_THREE.match(parts[1]):
                errors.append(f"{sid}: bad 8.3 CG name {parts[1]}")
        audio = d / pack.get("AUDIO", "")
        if pack.get("AUDIO"):
            if not audio.is_file():
                errors.append(f"{sid}: missing audio")
            else:
                with wave.open(str(audio), "rb") as w:
                    if (w.getnchannels(), w.getsampwidth(), w.getframerate()) != (1, 1, 11025):
                        errors.append(f"{sid}: audio is not 8-bit mono 11025")
                if audio.stat().st_size > 3_000_000:
                    errors.append(f"{sid}: audio unexpectedly large")
        total_bytes += sum(p.stat().st_size for p in d.rglob("*") if p.is_file())
        print(f"OK {sid:4s} notes={notes:3d} cg={len(cg_lines):2d} "
              f"dur={pack.get('DURATIONMS','?'):>7s}ms title={pack.get('TITLE','')}")
    print(f"songs={count} total={total_bytes / 1048576:.1f} MB errors={len(errors)}")
    for e in errors:
        print("ERROR", e)
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
