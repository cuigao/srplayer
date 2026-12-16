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
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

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
    args = parser.parse_args()
    steps = [
        ("smoke", [str(TOOLS / "fixture_smoke.py")]),
        ("reader_compare", [str(TOOLS / "fixture_reader_compare.py")]),
        ("render_compare", [str(TOOLS / "fixture_render_compare.py")]),
        ("path_matrix", [str(TOOLS / "fixture_path_matrix.py")]),
        ("jitter_offline", [str(TOOLS / "fixture_jitter_matrix.py"), "--offline"]),
    ]
    ok = True
    for label, cmd in steps:
        ok = run(label, cmd) and ok
    log144 = ROOT / "out" / "game-run" / "flow_fixture_fps144_30_nopresent.log"
    fixture144 = ROOT / "out" / "fixture_fps144_30"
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
