#!/usr/bin/env python3
"""UI pack semantic parity and self-contained import verification.

Checks:
  * tools/generate_default_ui.py reproduces the committed assets/ui/default
    pack exactly (ui.json + textures);
  * srvalidate accepts the generated default pack;
  * if a local retail game dir is present, `srimport --ui` produces a
    complete original pack (textures + ui.json + layout.json) and its
    semantic contract matches the generated default pack:
      - layout/screens/canvas/note_geometry/score_layout/animations/colors
        are identical;
      - every original sprite exists in default with identical cell/grid
        metadata (file name/extension and font family may differ);
      - default may only add the optional frame_bottom sprite; both packs
        include fade_swirl/fade_windmill/now_loading (default uses
        project-owned generated PNGs, original uses local FadeMask07/14 BMPs
        and Wait.BMP).
"""

from __future__ import annotations

import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

from out_paths import game_dir

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools" / "analysis"
PY = sys.executable
SRIMPORT = ROOT / "build-cmake" / "Release" / "srimport.exe"
SRVALIDATE = ROOT / "build-cmake" / "Release" / "srvalidate.exe"
DEFAULT_COMMITTED = ROOT / "assets" / "ui" / "default"
ORIGINAL_COMMITTED = ROOT / "assets" / "ui" / "original"
GAME_DIR = game_dir()
OUT = ROOT / "out" / "ui_pack_verify"


def digest_dir(directory: Path) -> dict[str, str]:
    result: dict[str, str] = {}
    if not directory.exists():
        return result
    for path in sorted(directory.rglob("*")):
        if path.is_file():
            result[path.relative_to(directory).as_posix()] = hashlib.sha256(
                path.read_bytes()).hexdigest()
    return result


def run(cmd: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True,
                          encoding="utf-8", errors="replace", timeout=120)


def report(name: str, good: bool, detail: str = "") -> bool:
    print(f"ui pack {name}: {detail + ' -> ' if detail else ''}"
          f"{'OK' if good else 'FAIL'}")
    return good


def compare_semantics(original: dict, default: dict) -> tuple[bool, str]:
    problems: list[str] = []
    for key in ("format", "canvas", "layout", "note_geometry", "score_layout",
                "animations", "colors"):
        if original.get(key) != default.get(key):
            problems.append(f"{key} differs")
    if original.get("screens") != default.get("screens"):
        problems.append("screens differ")
    original_fonts = original.get("fonts", {})
    default_fonts = default.get("fonts", {})
    if set(original_fonts) != set(default_fonts):
        problems.append("font keys differ")
    else:
        for name in original_fonts:
            of = original_fonts[name]
            df = default_fonts.get(name, {})
            for field in ("size", "color"):
                if of.get(field) != df.get(field):
                    problems.append(f"fonts.{name}.{field} differs")
    osprite = original.get("sprites", {})
    dsprite = default.get("sprites", {})
    for name, ometa in osprite.items():
        if name not in dsprite:
            problems.append(f"default missing sprite {name}")
            continue
        dmeta = dsprite[name]
        for field in ("cell", "grid"):
            if (field in ometa) != (field in dmeta):
                problems.append(f"sprite {name} {field} presence differs")
            elif field in ometa and ometa[field] != dmeta[field]:
                problems.append(f"sprite {name} {field} differs")
    extra_sprites = sorted(set(dsprite) - set(osprite))
    if extra_sprites != ["frame_bottom"]:
        problems.append(f"unexpected default-only sprites: {extra_sprites}")
    return (not problems), "; ".join(problems) if problems else "semantic match"


def main() -> int:
    ok = True
    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)

    generated_default = OUT / "default"
    result = run([PY, str(ROOT / "tools" / "generate_default_ui.py"),
                  "--out", str(generated_default)])
    if result.returncode != 0:
        return 0 if report("default_generate", False, result.stderr[-300:]) else 1
    committed_files = digest_dir(DEFAULT_COMMITTED)
    generated_files = digest_dir(generated_default)
    same = committed_files == generated_files
    ok = report("default_committed_matches_generator", same,
                f"files={len(generated_files)}") and ok

    if SRVALIDATE.exists():
        valid = run([str(SRVALIDATE), "--ui", str(generated_default)])
        ok = report("default_srvalidate", valid.returncode == 0,
                    valid.stdout.strip().splitlines()[-1]
                    if valid.stdout.strip() else valid.stderr[-200:]) and ok

    if not SRIMPORT.exists() or not GAME_DIR.exists():
        print("ui pack original_import: skipped (local game / srimport unavailable)")
        print("ui pack verify:", "OK" if ok else "FAIL")
        return 0 if ok else 1

    original = OUT / "original"
    result = run([str(SRIMPORT), "--ui", "--game", str(GAME_DIR),
                  "--out", str(original)])
    if result.returncode != 0:
        ok = report("original_import", False, result.stderr[-300:]) and ok
    else:
        has_ui = (original / "ui.json").exists()
        has_layout = (original / "layout.json").exists()
        tex_count = len(list((original / "textures").glob("*"))) if (original / "textures").exists() else 0
        ok = report("original_import", has_ui and has_layout and tex_count >= 36,
                    f"textures={tex_count} layout={has_layout}") and ok
        if has_ui and has_layout:
            ojson = json.loads((original / "ui.json").read_text(encoding="utf-8"))
            djson = json.loads((generated_default / "ui.json").read_text(encoding="utf-8"))
            sem_ok, detail = compare_semantics(ojson, djson)
            ok = report("original_default_semantics", sem_ok, detail) and ok

            ljson = json.loads((original / "layout.json").read_text(encoding="utf-8"))
            layout_ok = (ljson.get("format") == "sr-layout/1" and
                         ljson.get("id") == "music" and
                         ljson.get("canvas", {}).get("w") == 1280 and
                         ljson.get("canvas", {}).get("h") == 720 and
                         len(ljson.get("widgets", [])) >= 10)
            ok = report("original_layout_json", layout_ok,
                        f"widgets={len(ljson.get('widgets', []))}") and ok

            if SRVALIDATE.exists():
                valid = run([str(SRVALIDATE), "--ui", str(original)])
                ok = report("original_srvalidate", valid.returncode == 0,
                            valid.stdout.strip().splitlines()[-1]
                            if valid.stdout.strip() else valid.stderr[-200:]) and ok

            if (ORIGINAL_COMMITTED / "ui.json").exists():
                local = json.loads((ORIGINAL_COMMITTED / "ui.json").read_text(
                    encoding="utf-8"))
                local_ok = local == ojson
                ok = report("local_original_pack_current", local_ok,
                            "assets/ui/original/ui.json equals fresh import") and ok

    print("ui pack verify:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
