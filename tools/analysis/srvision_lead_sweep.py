#!/usr/bin/env python3
"""Sweep lead_ms for a fixed clone/original profile through srvision_matrix.

Each lead value is applied to a temporary copy of the base profile (fixed for
all songs in that sweep point), then the normal matrix runner is invoked. A
consolidated lead_sweep.csv is written under the output root.

Example:
  python tools/analysis/srvision_lead_sweep.py --root out/srv/lead_sweep_orig \
    --target original --profile tools/vision/profiles/srvision_original.json \
    --songs SR05 --leads -45,-40,-35.2,-30,-25
"""

from __future__ import annotations

import argparse
import csv
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MATRIX = Path(__file__).resolve().with_name("srvision_matrix.py")
sys.path.insert(0, str(Path(__file__).resolve().parent))
import srvision_verify as sv  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--profile", required=True, help="base profile JSON")
    ap.add_argument("--target", required=True, choices=("original", "clone_original"))
    ap.add_argument("--songs", default="SR05", help="comma-separated song list")
    ap.add_argument("--leads", required=True, help="comma-separated lead_ms values")
    ap.add_argument("--repeats", type=int, default=1)
    ap.add_argument("--original-current-slot", default="SR01")
    ap.add_argument("--clone-start-phase-ms", type=float, default=None,
                    help="fixed clone startup phase offset for every matrix point")
    args = ap.parse_args()

    root = Path(args.root)
    if not root.is_absolute():
        root = ROOT / root
    root.mkdir(parents=True, exist_ok=True)
    base = json.loads(Path(args.profile).read_text(encoding="utf-8"))
    leads = [float(x) for x in args.leads.split(",") if x.strip()]
    songs = [x.strip() for x in args.songs.split(",") if x.strip()]
    profile_dir = root / "profiles"
    profile_dir.mkdir(exist_ok=True)

    rows = []
    for lead in leads:
        profile = json.loads(json.dumps(base))
        profile.setdefault("trigger", {})["lead_ms"] = lead
        tag = f"{lead:+.2f}".replace("+", "p").replace("-", "m")
        profile_path = profile_dir / f"{args.target}_lead_{tag}.json"
        profile_path.write_text(json.dumps(profile, indent=2), encoding="utf-8")
        matrix_root = root / f"lead_{tag}"
        cmd = [sys.executable, str(MATRIX), "--root", str(matrix_root),
               "--profiles", args.target, str(profile_path),
               "--songs", ",".join(songs), "--repeats", str(args.repeats)]
        if args.target == "original":
            cmd += ["--original-current-slot", args.original_current_slot]
        elif args.clone_start_phase_ms is not None:
            cmd += ["--clone-start-phase-ms", str(args.clone_start_phase_ms)]
        print("RUN", " ".join(cmd), flush=True)
        subprocess.run(cmd, cwd=ROOT, check=True)
        for song in songs:
            for rep in range(1, args.repeats + 1):
                run_dir = matrix_root / args.target / song / f"r{rep}"
                item = sv.summarize_run(run_dir)
                game = item.get("game") or {}
                judge = game.get("judge") or {}
                counts = game.get("grade_counts") or {}
                rows.append({
                    "target": args.target, "song": song, "repeat": rep,
                    "lead_ms": lead,
                    "perfect": counts.get("Perfect", 0),
                    "great": counts.get("Great", 0),
                    "good": counts.get("Good", 0),
                    "miss": counts.get("Miss", 0),
                    "offset_mean_ms": judge.get("offset_ms_mean"),
                    "offset_std_ms": judge.get("offset_ms_pstdev"),
                    "run": str(run_dir),
                })

    out = root / "lead_sweep.csv"
    with open(out, "w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0].keys()) if rows else [])
        writer.writeheader()
        writer.writerows(rows)
    print(f"wrote {out}", flush=True)


if __name__ == "__main__":
    main()
