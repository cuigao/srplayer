#!/usr/bin/env python3
"""Self-test: import LinOuyang song-editor exports (directory + zip), random bg.

Builds a minimal editor-export song under out/editor_import_verify/, imports it
with `srimport --editor-song`, checks the resulting sr-song package, validates
it with srvalidate, and renders deterministic screenshots to exercise the
random-background draw path.
"""

from __future__ import annotations

import json
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build-cmake" / "Release"
SRIMPORT = BUILD / "srimport.exe"
SRVALIDATE = BUILD / "srvalidate.exe"
SRPLAYER = BUILD / "srplayer.exe"
OUT = ROOT / "out" / "editor_import_verify"
SR01 = ROOT / "data" / "songs" / "SR01"


def run(cmd: list[str]) -> subprocess.CompletedProcess:
    result = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True,
                            encoding="utf-8", errors="replace")
    if result.returncode != 0:
        raise RuntimeError(f"command failed ({result.returncode}): {' '.join(cmd)}\n"
                           f"{result.stdout}\n{result.stderr}")
    return result


def make_png(path: Path, color: tuple[int, int, int], size=(160, 90)) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    image = Image.new("RGB", size, color)
    image.save(path)


def make_editor_song(base: Path, *, with_bg: bool = True) -> None:
    base.mkdir(parents=True, exist_ok=True)
    (base / "song.txt").write_text(
        "#music_maker_ver.1.0/作曲編曲：/作詞：/唄：\n"
        "88200,1.000000,bell1001,o,\n"
        "176400,2.000000,bell1001,<,\n"
        "176400,2.000000,@JA,テスト,\n"
        "176400,2.000000,@CN,测试,\n",
        encoding="utf-8-sig",
    )
    (base / "Song.ID").write_text(
        "Ver3.00\nSR99\nCLASS=KOGADO:COMPATIBLE=ON:FREEPLAY=FLAG\n"
        "[ZH]\n编辑器曲目\n[JA]\nエディタ曲\n",
        encoding="utf-8-sig",
    )
    (base / "song.ogg").parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(SR01 / "audio" / "song.ogg", base / "song.ogg")
    key_dir = base / "Key"
    key_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(SR01 / "samples" / "bell1001.ogg", key_dir / "bell1001.ogg")
    song_dir = base / "Song"
    song_dir.mkdir(parents=True, exist_ok=True)
    make_png(song_dir / "songbg_cn.png", (40, 80, 120))
    (song_dir / "Anime_cn.txt").write_text(
        "[Load]\n"
        "\tBGPIC,   0, random, 5\n"
        "[Init]\n"
        "\tT0, BGPIC, 0, 0\n"
        "[Perform]\n"
        "\tT00.000, BGPIC, 0, 0\n",
        encoding="utf-8",
    )
    if with_bg:
        bg_dir = base / "Bg"
        make_png(bg_dir / "01.png", (200, 40, 40))
        make_png(bg_dir / "02.png", (40, 200, 40))
        make_png(bg_dir / "03.png", (40, 40, 200))


def check_package(pkg: Path, *, expect_bg_images: int) -> None:
    manifest = json.loads((pkg / "song.json").read_text(encoding="utf-8"))
    assert manifest["format"] == "sr-song/1"
    assert manifest["id"] == "SR99"
    assert manifest["title"].get("zh") == "编辑器曲目"
    assert manifest["title"].get("ja") == "エディタ曲"
    chart = (pkg / "chart" / "hard.csv").read_text(encoding="utf-8-sig")
    assert chart.count("bell1001") == 2, chart
    assert "@" not in chart, chart
    assert (pkg / "lyrics" / "ja.csv").exists()
    assert (pkg / "lyrics" / "cn.csv").exists()
    assert (pkg / "samples" / "bell1001.ogg").exists()
    assert (pkg / "audio" / "song.ogg").exists()
    anime = json.loads((pkg / "bg" / "anime.json").read_text(encoding="utf-8"))
    rb = anime.get("random_background")
    assert rb is not None, anime
    assert rb["interval_seconds"] == 5.0, rb
    assert rb["fade_seconds"] == 0.7 and rb["alpha"] == 0.8 and rb["blur"] is True
    assert len(rb["images"]) == expect_bg_images, rb
    for name in rb["images"]:
        assert (pkg / "bg" / name).exists(), name
    assert not any(ev.get("image") == "bg/random" for ev in anime.get("events", []))
    run([str(SRVALIDATE), str(pkg)])


def main() -> int:
    if OUT.exists():
        shutil.rmtree(OUT)
    export_dir = OUT / "export" / "SR99"
    make_editor_song(export_dir)
    zip_path = OUT / "export" / "SR99.zip"
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
        for file in sorted(export_dir.rglob("*")):
            if file.is_file():
                zf.write(file, Path("SR99") / file.relative_to(export_dir))

    out_dir = OUT / "imported_dir"
    run([str(SRIMPORT), "--editor-song", str(export_dir),
         "--out", str(out_dir), "--id", "SR99", "--language", "zh"])
    check_package(out_dir, expect_bg_images=3)

    out_zip = OUT / "imported_zip"
    run([str(SRIMPORT), "--editor-song", str(zip_path),
         "--out", str(out_zip), "--language", "zh"])
    check_package(out_zip, expect_bg_images=3)

    # Fallback pool when Bg/ is absent (use Song/ images).
    no_bg_dir = OUT / "export_nobg" / "SR98"
    make_editor_song(no_bg_dir, with_bg=False)
    out_nobg = OUT / "imported_nobg"
    run([str(SRIMPORT), "--editor-song", str(no_bg_dir),
         "--out", str(out_nobg), "--id", "SR98", "--language", "zh"])
    anime = json.loads((out_nobg / "bg" / "anime.json").read_text(encoding="utf-8"))
    assert anime["random_background"]["images"] == ["songbg_cn.png"]

    # Runtime draw path (deterministic screenshot mode).
    shot0 = OUT / "shot_t0.bmp"
    shot1 = OUT / "shot_t6.bmp"
    for time_s, shot in ((0.0, shot0), (6.0, shot1)):
        run([str(SRPLAYER), "--song", str(out_dir), "--ui",
             str(ROOT / "assets" / "ui" / "default"), "--difficulty", "hard",
             "--language", "zh", "--no-audio", "--time", str(time_s),
             "--screenshot", str(shot)])
    assert shot0.exists() and shot1.exists()
    assert shot0.read_bytes() != shot1.read_bytes()

    print("editor import verify: OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
