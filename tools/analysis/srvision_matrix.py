#!/usr/bin/env python3
"""Run the full srvision profile x song verification matrix.

Calls srvision_verify.py collect-clone / collect-original for every imported
SR song (excluding demo). One frozen profile per target/clock is used for all
songs; a single original Song Select slot cursor is tracked across runs.

Usage:
  python tools/analysis/srvision_matrix.py --root out/srv/matrix_sr01 \
      --profiles original tools/vision/profiles/srvision_original.json \
      --profiles clone_original tools/vision/profiles/srvision_clone_original.json \
      --profiles clone_precise tools/vision/profiles/srvision_clone_precise.json \
      [--songs SR02,SR03,...] [--repeats 1] [--original-current-slot SR02]
"""

from __future__ import annotations

import argparse
import csv
import json
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VERIFY = Path(__file__).resolve().with_name("srvision_verify.py")
sys.path.insert(0, str(Path(__file__).resolve().parent))
import srvision_verify as sv  # noqa: E402

DEFAULT_SONGS = ["SR01", "SR02", "SR03", "SR04", "SR05", "SR06", "SR07", "SR08", "SR09",
                 "SR10", "SR12"]
SLOT_ORDER = ["SR01", "SR02", "SR03", "SR04", "SR05", "SR06", "SR07", "SR08",
              "SR09", "SR10", "SR12"]
PROFILE_TARGETS = {
    "original": "original",
    "clone_original": "clone_original",
    "clone_precise": "clone_precise",
}


def song_duration(song):
    path = ROOT / "data" / "songs" / song / "chart" / "hard.csv"
    last = 0.0
    with open(path, newline="", encoding="utf-8-sig") as f:
        for row in csv.DictReader(f):
            try:
                last = max(last, float(row.get("time", "0")))
            except ValueError:
                pass
    return last


def profile_target(name):
    if name not in PROFILE_TARGETS:
        raise SystemExit(f"unknown profile name: {name}")
    return PROFILE_TARGETS[name]


def update_results(root, run_dir, profile, song, rep):
    item = sv.summarize_run(run_dir)
    results_path = root / "results.json"
    results = {"runs": []}
    if results_path.exists():
        try:
            results = json.loads(results_path.read_text(encoding="utf-8"))
        except Exception:
            results = {"runs": []}
    entry = {
        "profile": profile,
        "song": song,
        "repeat": rep,
        "run": str(run_dir),
        "target": item.get("target"),
        "vision": item.get("vision"),
        "game": item.get("game"),
        "meta": item.get("meta"),
    }
    results["runs"] = [r for r in results.get("runs", [])
                       if not (r.get("profile") == profile and r.get("song") == song and r.get("repeat") == rep)]
    results["runs"].append(entry)
    results["updated_at"] = time.strftime("%Y-%m-%d %H:%M:%S")
    results_path.write_text(json.dumps(results, ensure_ascii=False, indent=2), encoding="utf-8")
    return item


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", required=True)
    parser.add_argument("--profiles", nargs=2, action="append", metavar=("NAME", "PATH"), required=True)
    parser.add_argument("--songs", default=",".join(DEFAULT_SONGS))
    parser.add_argument("--repeats", type=int, default=1)
    parser.add_argument("--original-current-slot", default="SR01")
    parser.add_argument("--clone-start-phase-ms", type=float, default=None,
                        help="fixed per-run startup phase offset passed to every clone collect")
    parser.add_argument("--skip-existing", action="store_true")
    args = parser.parse_args(argv)

    root = Path(args.root)
    root = root if root.is_absolute() else (ROOT / root)
    root.mkdir(parents=True, exist_ok=True)
    songs = [s.strip() for s in args.songs.split(",") if s.strip()]
    profiles = [(name, Path(path) if Path(path).is_absolute() else ROOT / path)
                for name, path in args.profiles]
    for _, path in profiles:
        if not path.exists():
            raise SystemExit(f"profile not found: {path}")

    state_path = root / "matrix_state.json"
    if state_path.exists():
        state = json.loads(state_path.read_text(encoding="utf-8"))
        current_slot = state.get("original_slot", args.original_current_slot)
    else:
        current_slot = args.original_current_slot
        state = {"original_slot": current_slot}
        state_path.write_text(json.dumps(state, indent=2), encoding="utf-8")

    results_path = root / "results.json"
    if not results_path.exists():
        results_path.write_text(json.dumps({"runs": []}, indent=2), encoding="utf-8")

    libtorch_dir = sv._resolve_first(sv.LIBTORCH_CANDIDATES, "LibTorch directory")
    child_env = sv.player_env(libtorch_dir)
    child_env["SR_LIBTORCH_DIR"] = str(libtorch_dir)
    print(f"libtorch={libtorch_dir}", flush=True)
    print(f"matrix root={root} songs={songs} profiles={[p[0] for p in profiles]} "
          f"original_launch_slot={args.original_current_slot}", flush=True)
    for profile_name, profile_path in profiles:
        target = profile_target(profile_name)
        for song in songs:
            duration = song_duration(song) + 35.0
            for rep in range(1, args.repeats + 1):
                run_dir = root / profile_name / song / f"r{rep}"
                if args.skip_existing and (run_dir / "vision.jsonl").exists() and (run_dir / "run.json").exists():
                    print(f"SKIP {profile_name} {song} r{rep}", flush=True)
                    continue
                verify_cmd = [sys.executable, str(VERIFY)]
                if target == "original":
                    if song not in SLOT_ORDER:
                        raise SystemExit(f"unknown original slot song: {song}")
                    # SR.exe launches on its persisted slot (SR01 in this test
                    # environment); a killed run does not persist song changes.
                    # Always compute NEXT clicks from the configured launch slot.
                    delta = ((SLOT_ORDER.index(song) - SLOT_ORDER.index(args.original_current_slot))
                             % len(SLOT_ORDER))
                    verify_cmd += ["collect-original", "--run", str(run_dir), "--song", song,
                                   "--duration", f"{duration:.1f}", "--profile", str(profile_path),
                                   "--select-next", str(delta)]
                else:
                    clock = "original" if target == "clone_original" else "precise"
                    verify_cmd += ["collect-clone", "--run", str(run_dir), "--song", song,
                                   "--duration", f"{duration:.1f}", "--renderer", "gl",
                                   "--clock", clock, "--profile", str(profile_path)]
                    if args.clone_start_phase_ms is not None:
                        verify_cmd += ["--start-phase-ms", str(args.clone_start_phase_ms)]
                print(f"RUN {profile_name} {song} r{rep} target={target} duration={duration:.0f}s", flush=True)
                started = time.time()
                proc = subprocess.run(verify_cmd, cwd=ROOT, env=child_env, text=True,
                                      stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
                elapsed = time.time() - started
                print(proc.stdout, end="", flush=True)
                if proc.returncode != 0:
                    print(f"COLLECT FAILED rc={proc.returncode} ({elapsed:.0f}s)", flush=True)
                if target == "original":
                    run_json = run_dir / "run.json"
                    check = None
                    if run_json.exists():
                        check = json.loads(run_json.read_text(encoding="utf-8")).get("original_song_check")
                    if not check or check.get("ok") is not True:
                        print(f"ORIGINAL SONG CHECK FAILED: {check}", flush=True)
                        raise SystemExit(3)
                    state["original_slot"] = song
                    state_path.write_text(json.dumps(state, indent=2), encoding="utf-8")
                try:
                    item = update_results(root, run_dir, profile_name, song, rep)
                    print("  " + sv.format_summary_row(item), flush=True)
                except Exception as e:
                    print(f"summary failed: {e}", flush=True)
    print("matrix complete", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
