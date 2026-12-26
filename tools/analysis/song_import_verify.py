#!/usr/bin/env python3
"""Self-contained song extraction regression for `srimport --song`.

Uses the local retail game when present:
  * imports SR01 into a temporary neutral package and checks every Song.pak
    entry was extracted (images -> bg/, non-images -> source/), every Key.pak
    entry -> samples/, plus audio/song.ogg;
  * verifies song.json menu_art references all extracted select-screen images
    and contains no .pak references;
  * imports the same song by direct directory path (no --game) and checks the
    manifest matches;
  * verifies --list-songs discovers SR01.

Skips successfully when the local game / tools are unavailable.
"""

from __future__ import annotations

import json
import shutil
import subprocess
import sys
from pathlib import Path

from out_paths import game_dir

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build-cmake" / "Release"
SRIMPORT = BUILD / "srimport.exe"
SRCHART = BUILD / "srchart.exe"
GAME = game_dir()
OUT = ROOT / "out" / "song_import_verify"
IMAGE_EXTS = {".png", ".bmp", ".jpg", ".jpeg"}


def run(cmd: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True,
                          encoding="utf-8", errors="replace", timeout=120)


def pak_entries(pak: Path) -> list[str]:
    result = run([str(SRCHART), "list", str(pak)])
    if result.returncode != 0:
        raise RuntimeError(result.stderr[-300:])
    names = []
    for line in result.stdout.splitlines():
        if not line.strip():
            continue
        names.append(line.split("\t", 1)[0])
    return names


def report(name: str, good: bool, detail: str = "") -> bool:
    print(f"song import {name}: {detail + ' -> ' if detail else ''}"
          f"{'OK' if good else 'FAIL'}")
    return good


def has_pak_reference(value) -> bool:
    if isinstance(value, str):
        return ".pak" in value.lower()
    if isinstance(value, dict):
        return any(has_pak_reference(v) for v in value.values())
    if isinstance(value, list):
        return any(has_pak_reference(v) for v in value)
    return False


def main() -> int:
    if not SRIMPORT.exists() or not SRCHART.exists() or not GAME.exists():
        print("song import verify: skipped (local game / import tools unavailable)")
        return 0
    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)
    ok = True

    listed = run([str(SRIMPORT), "--list-songs", "--game", str(GAME)])
    ok = report("list_songs", listed.returncode == 0 and
                "SR01" in listed.stdout.splitlines(),
                f"count={len(listed.stdout.split())}") and ok

    out = OUT / "SR01"
    result = run([str(SRIMPORT), "--game", str(GAME), "--song", "SR01",
                  "--out", str(out), "--language", "zh"])
    if result.returncode != 0:
        report("run", False, result.stderr[-300:])
        return 1

    song_pak = GAME / "Song" / "SR01" / "Song.pak"
    key_pak = GAME / "Song" / "SR01" / "Key.pak"
    entries = pak_entries(song_pak)
    images = [n for n in entries if Path(n).suffix.lower() in IMAGE_EXTS]
    sources = [n for n in entries if Path(n).suffix.lower() not in IMAGE_EXTS]
    missing_images = [n for n in images if not (out / "bg" / n).is_file()]
    missing_sources = [n for n in sources if not (out / "source" / n).is_file()]
    ok = report("song_pak_complete",
                not missing_images and not missing_sources,
                f"images={len(images)} sources={len(sources)}") and ok

    key_entries = pak_entries(key_pak)
    missing_samples = [n for n in key_entries if not (out / "samples" / n).is_file()]
    ok = report("key_pak_complete", not missing_samples,
                f"samples={len(key_entries)}") and ok

    required = [
        out / "audio" / "song.ogg",
        out / "chart" / "hard.csv",
        out / "lyrics" / "cn.csv",
        out / "lyrics" / "en.csv",
        out / "lyrics" / "ja.csv",
        out / "lyrics" / "zh.csv",
        out / "bg" / "anime.json",
        out / "bg" / "songtitle_cn.png",
        out / "bg" / "songdata_cn.png",
        out / "source" / "song.txt",
        out / "source" / "Song.ID",
    ]
    missing_required = [str(p.relative_to(out)) for p in required if not p.is_file()]
    ok = report("required_files", not missing_required,
                "; ".join(missing_required) if missing_required else "") and ok

    manifest = json.loads((out / "song.json").read_text(encoding="utf-8"))
    menu_art = manifest.get("menu_art", {})
    art_ok = isinstance(menu_art, dict)
    art_detail = "menu_art missing"
    if art_ok:
        missing_art: list[str] = []
        for category in ("title", "data", "name", "background"):
            variants = menu_art.get(category)
            if not isinstance(variants, dict) or not variants:
                missing_art.append(f"{category}:empty")
                continue
            for lang in ("cn", "en", "ja", "zh"):
                rel = variants.get(lang)
                if not isinstance(rel, str) or not (out / rel).is_file():
                    missing_art.append(f"{category}/{lang}")
        art_ok = not missing_art
        art_detail = "variants complete" if art_ok else ", ".join(missing_art)
    ok = report("menu_art_extracted", art_ok, art_detail) and ok
    ok = report("manifest_no_pak_reference",
                not has_pak_reference(manifest),
                "manifest values only reference neutral files") and ok

    direct_out = OUT / "SR01_direct"
    direct = run([str(SRIMPORT), "--song", str(GAME / "Song" / "SR01"),
                  "--out", str(direct_out), "--language", "zh"])
    direct_ok = False
    if direct.returncode == 0:
        direct_manifest = json.loads((direct_out / "song.json").read_text(
            encoding="utf-8"))
        direct_ok = direct_manifest == manifest and \
            (direct_out / "source" / "song.txt").is_file()
    ok = report("direct_song_path", direct_ok,
                f"rc={direct.returncode}") and ok

    print("song import verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
