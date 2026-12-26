"""Run the local fixture regression suite.

Default (no original game required):
  fixture_smoke.py
  fixture_reader_compare.py
  fixture_render_compare.py
  fixture_path_matrix.py
  fixture_jitter_matrix.py --offline
  fixture_144_check.py (if the 144 logs/fixture exist)

Optional --with-original also runs:
  fixture_path_matrix.py --original --path abort
  fixture_path_matrix.py --original --short-play 60 --skip-rate --path fail --path clear --path retry

Pixel options:
  --pixel                  run fixture_pixel_verify.py (offline default-UI A/B
                           + baseline SHA-256), default_menu_verify.py (default
                           UI menu deterministic baseline) and reader_backend_verify.py
                           (SDL vs OpenGL reader pixels) and continuous_app_verify.py
                           (single-window menu->reader->menu on both backends),
                           mask_transition_verify.py (Swirl entry / Windmill
                           exit mask ticks on both backends),
                           menu_transition_verify.py (Title<->Song Select
                           loading crossfade + Now Loading + Windmill, and
                           Song Select->Reader loading on both backends) and
                           ui_pack_verify.py (default UI generator == committed pack,
                           ui.json/sprites/layout semantic parity vs fresh srimport --ui);
                           no retail assets needed (local game enables extra parity)
  demo_audio_verify.py    real-audio demo song advances past 8s to 12s end
                          (skips if no audio device)
  fullscreen_scale_verify.py  upscaled/fullscreen frames use bilinear filtering
                          (SDL/GL parity, trace, real fullscreen toggle)
  --pixel-original         also compare local out/game-run/fb_pixel_* captures
                           and local Title/SongSelect/Option menu captures
  --pixel-update-baseline  rewrite tools/analysis/pixel_baseline.json
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

from out_paths import out_path, set_archive_root

ROOT = Path(__file__).resolve().parents[2]
PY = sys.executable
TOOLS = ROOT / "tools" / "analysis"


def run(label: str, args: list[str]) -> bool:
    print(f"=== {label}", flush=True)
    result = subprocess.run([PY, *args])
    ok = result.returncode == 0
    print(f"--- {label}: {'OK' if ok else 'FAIL'} (exit {result.returncode})", flush=True)
    return ok


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--with-original", action="store_true")
    parser.add_argument("--pixel", action="store_true",
                        help="run offline default-UI deterministic pixel verify")
    parser.add_argument("--pixel-original", action="store_true",
                        help="also run saved retail original pixel captures")
    parser.add_argument("--pixel-update-baseline", action="store_true")
    parser.add_argument("--archive", default="",
                        help="fallback snapshot root (default archive/out-archive, "
                             "or SR_OUT_ARCHIVE)")
    args = parser.parse_args()
    if args.archive:
        set_archive_root(args.archive)
    steps = [
        ("smoke", [str(TOOLS / "fixture_smoke.py")]),
        ("reader_compare", [str(TOOLS / "fixture_reader_compare.py")]),
        ("render_compare", [str(TOOLS / "fixture_render_compare.py")]),
        ("path_matrix", [str(TOOLS / "fixture_path_matrix.py")]),
        ("jitter_offline", [str(TOOLS / "fixture_jitter_matrix.py"), "--offline"]),
        ("trainer_selftest", [str(TOOLS / "trainer_selftest.py")]),
        ("player_selftest", [str(TOOLS / "player_selftest.py")]),
        ("demo_audio", [str(TOOLS / "demo_audio_verify.py")]),
        ("fullscreen_scale", [str(TOOLS / "fullscreen_scale_verify.py")]),
    ]
    if args.pixel or args.pixel_original or args.pixel_update_baseline:
        pixel = [str(TOOLS / "fixture_pixel_verify.py")]
        if args.pixel_update_baseline:
            pixel.append("--update-baseline")
        elif args.pixel_original:
            pixel.append("--original")
        steps.append(("pixel", pixel))
        default_menu = [str(TOOLS / "default_menu_verify.py")]
        if args.pixel_update_baseline:
            default_menu.append("--update-baseline")
        steps.append(("default_menu", default_menu))
        steps.append(("reader_backend", [str(TOOLS / "reader_backend_verify.py")]))
        steps.append(("continuous_app", [str(TOOLS / "continuous_app_verify.py")]))
        steps.append(("mask_transition", [str(TOOLS / "mask_transition_verify.py")]))
        steps.append(("menu_transition", [str(TOOLS / "menu_transition_verify.py")]))
        steps.append(("ui_pack", [str(TOOLS / "ui_pack_verify.py")]))
        steps.append(("song_import", [str(TOOLS / "song_import_verify.py")]))
        steps.append(("no_imgui", [str(TOOLS / "no_imgui_verify.py")]))
    if args.pixel_original:
        steps.append(("menu_pixel", [str(TOOLS / "menu_pixel_verify.py")]))
    ok = True
    for label, cmd in steps:
        ok = run(label, cmd) and ok
    log144 = out_path("game-run/flow_fixture_fps144_30_nopresent.log")
    fixture144 = out_path("fixture_fps144_30")
    if fixture144.exists() and log144.exists():
        ok = run("fps144", [
            str(TOOLS / "fixture_144_check.py"),
            str(fixture144), str(log144),
        ]) and ok
    if args.with_original:
        ok = run("original_abort", [
            str(TOOLS / "fixture_path_matrix.py"),
            "--original", "--path", "abort",
        ]) and ok
        ok = run("original_short_paths", [
            str(TOOLS / "fixture_path_matrix.py"),
            "--original", "--short-play", "60", "--skip-rate",
            "--path", "fail", "--path", "clear", "--path", "retry",
        ]) and ok
    print("overall:", "OK" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
