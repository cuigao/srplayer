#!/usr/bin/env python3
"""Run a profile one song at a time through srvision_matrix and audit each run.

Stops immediately with a non-zero exit code when a song is not clean, printing
STOP_AUDIT so the caller can inspect the reason (host stall vs real failure)
and decide whether to reboot/retry.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MATRIX = Path(__file__).resolve().with_name("srvision_matrix.py")
AUDIT = Path(__file__).resolve().with_name("srvision_stall_audit.py")
DEFAULT_SONGS = "SR01,SR02,SR03,SR04,SR05,SR06,SR07,SR08,SR09,SR10,SR12"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--profile-name", required=True,
                    choices=("original", "clone_original", "clone_precise"))
    ap.add_argument("--profile", required=True)
    ap.add_argument("--songs", default=DEFAULT_SONGS)
    ap.add_argument("--clone-start-phase-ms", type=float, default=None)
    ap.add_argument("--original-current-slot", default="SR01")
    args = ap.parse_args()

    root = Path(args.root)
    if not root.is_absolute():
        root = ROOT / root
    songs = [s.strip() for s in args.songs.split(",") if s.strip()]
    for song in songs:
        cmd = [sys.executable, str(MATRIX), "--root", str(root),
               "--profiles", args.profile_name, args.profile, "--songs", song]
        if args.profile_name != "original" and args.clone_start_phase_ms is not None:
            cmd += ["--clone-start-phase-ms", str(args.clone_start_phase_ms)]
        if args.profile_name == "original":
            cmd += ["--original-current-slot", args.original_current_slot]
        print(f"=== CLEAN_MATRIX {args.profile_name} {song} ===", flush=True)
        proc = subprocess.run(cmd, cwd=ROOT)
        if proc.returncode != 0:
            print(f"STOP_AUDIT matrix_rc={proc.returncode} song={song}", flush=True)
            return proc.returncode or 4
        run_dir = root / args.profile_name / song / "r1"
        audit = subprocess.run([sys.executable, str(AUDIT), str(run_dir)], cwd=ROOT)
        if audit.returncode != 0:
            print(f"STOP_AUDIT verdict_rc={audit.returncode} song={song} run={run_dir}",
                  flush=True)
            return audit.returncode
        print(f"CLEAN_OK {args.profile_name} {song}", flush=True)
    print(f"CLEAN_MATRIX_COMPLETE {args.profile_name}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
