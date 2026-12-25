#!/usr/bin/env python3
"""Compute theoretical maximum scores from standardized song charts.

The score model mirrors src/game/rhythm_judge.cpp and src/core/chart.cpp:

- lane comes from PackageNote.lane when present, else laneForChar(key[0]);
- Normal/Easy collapse: lane %= 10; if lane > 7: lane -= 5;
- Easy lanes outside 2..5 are Auto; explicit chart auto=true is also Auto;
- all manual notes are judged Perfect:
    perfect_streak = min(perfect_streak + 1, 10)
    points = 20 * perfect_streak + 15
    if gauge == 59: points += 96
    score = min(999999999, score + points)
    gauge = min(59, gauge + 1)
- Auto notes: score += 0, perfect_streak unchanged, gauge = min(59, gauge + 1).

Run from repo root, e.g.:
  python tools/analysis/srplayer_max_score.py
  python tools/analysis/srplayer_max_score.py --markdown
  python tools/analysis/srplayer_max_score.py --json
  python tools/analysis/srplayer_max_score.py --songs-dir release/data/songs --song SR10
"""

from __future__ import annotations

import argparse
import csv
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SONGS_DIR = ROOT / "data" / "songs"
DIFFICULTIES = ("hard", "normal", "easy")
MAX_SCORE = 999_999_999

# Mirrors laneForChar() in src/core/chart.cpp, including punctuation aliases.
_LANE_CHARS = {
    "a": 0, "A": 0,
    "s": 1, "S": 1,
    "d": 2, "D": 2,
    "f": 3, "F": 3,
    "g": 8, "G": 8,
    "h": 9, "H": 9,
    "j": 4, "J": 4,
    "k": 5, "K": 5,
    "l": 6, "L": 6,
    ";": 7, "+": 7,
    "q": 10, "Q": 10,
    "w": 11, "W": 11,
    "e": 12, "E": 12,
    "r": 13, "R": 13,
    "t": 18, "T": 18,
    "y": 19, "Y": 19,
    "u": 14, "U": 14,
    "i": 15, "I": 15,
    "o": 16, "O": 16,
    "p": 17, "P": 17,
    "z": 20, "Z": 20,
    "x": 21, "X": 21,
    "c": 22, "C": 22,
    "v": 23, "V": 23,
    "b": 28, "B": 28,
    "n": 29, "N": 29,
    "m": 24, "M": 24,
    ",": 25, "<": 25,
    ".": 26, ">": 26,
    "/": 27, "?": 27,
}


def lane_for_char(char: str) -> int:
    return _LANE_CHARS.get(char, -1)


def collapse_lane(lane: int, difficulty: str) -> int:
    if difficulty == "hard":
        return lane
    lane %= 10
    if lane > 7:
        lane -= 5
    return lane


def parse_bool_field(text: str) -> bool:
    value = (text or "").strip().lower()
    return value in ("1", "true", "yes", "on")


def load_notes(song_dir: Path) -> list[dict]:
    manifest_path = song_dir / "song.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    charts = manifest.get("charts") or {}
    chart_rel = charts.get("hard") or "chart/hard.csv"
    chart_path = (song_dir / chart_rel).resolve()
    rows = []
    with open(chart_path, newline="", encoding="utf-8-sig") as f:
        for row in csv.DictReader(f):
            key = (row.get("key") or "")
            lane_field = (row.get("lane") or "").strip()
            if lane_field:
                lane = int(lane_field)
            elif key:
                lane = lane_for_char(key[0])
            else:
                lane = -1
            if lane < 0:
                continue
            rows.append({
                "lane": lane,
                "explicit_auto": parse_bool_field(row.get("auto") or ""),
            })
    return rows


def simulate(notes: list[dict], difficulty: str, initial_gauge: int = 20) -> dict:
    score = 0
    gauge = initial_gauge
    streak = 0
    manual = 0
    auto = 0
    bonus = 0
    for note in notes:
        lane = collapse_lane(note["lane"], difficulty)
        is_auto = note["explicit_auto"] or (
            difficulty == "easy" and (lane < 2 or lane > 5)
        )
        if is_auto:
            auto += 1
            gauge = min(59, gauge + 1)
            continue
        manual += 1
        streak = min(streak + 1, 10)
        points = 20 * streak + 15
        if gauge == 59:
            points += 96
            bonus += 1
        score = min(MAX_SCORE, score + points)
        gauge = min(59, gauge + 1)
    return {
        "score": score,
        "manual_notes": manual,
        "auto_notes": auto,
        "bonus_notes": bonus,
        "final_gauge": gauge,
    }


def load_song(song_dir: Path) -> dict:
    manifest_path = song_dir / "song.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    title_map = manifest.get("title") or {}
    title = title_map.get("zh") or title_map.get("cn") or title_map.get("en") or next(iter(title_map.values()), "")
    notes = load_notes(song_dir)
    difficulties = {}
    for diff in DIFFICULTIES:
        difficulties[diff] = simulate(notes, diff)
    return {
        "song": song_dir.name,
        "title": title,
        "notes": len(notes),
        "difficulties": difficulties,
    }


def collect_songs(songs_dir: Path, selected: list[str]) -> list[dict]:
    if not songs_dir.exists():
        raise SystemExit(f"songs directory not found: {songs_dir}")
    dirs = {p.name: p for p in songs_dir.iterdir() if p.is_dir() and (p / "song.json").exists()}
    names = sorted(dirs)
    if selected:
        names = []
        for requested in selected:
            for token in requested.split(","):
                token = token.strip()
                if not token:
                    continue
                if token not in dirs:
                    raise SystemExit(f"song not found: {token} (available: {', '.join(sorted(dirs))})")
                if token not in names:
                    names.append(token)
    results = []
    for name in names:
        results.append(load_song(dirs[name]))
    return results


def print_markdown(results: list[dict]) -> None:
    print("| 曲目 | Note 数 | Hard 最高分 | Normal 最高分 | Easy 最高分 | Easy 手动/Auto |")
    print("|---|---:|---:|---:|---:|---:|")
    for item in results:
        d = item["difficulties"]
        easy = d["easy"]
        print(f"| {item['song']} | {item['notes']} | {d['hard']['score']} | "
              f"{d['normal']['score']} | {easy['score']} | "
              f"{easy['manual_notes']} / {easy['auto_notes']} |")


def print_table(results: list[dict]) -> None:
    print(f"{'song':<6} {'notes':>5} {'hard':>8} {'normal':>8} {'easy':>8} "
          f"{'easy_manual/auto':>16} {'hard_bonus':>10}")
    for item in results:
        d = item["difficulties"]
        easy = d["easy"]
        print(f"{item['song']:<6} {item['notes']:>5} {d['hard']['score']:>8} "
              f"{d['normal']['score']:>8} {easy['score']:>8} "
              f"{easy['manual_notes']:>7} / {easy['auto_notes']:<6} "
              f"{d['hard']['bonus_notes']:>10}")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--songs-dir", default=str(DEFAULT_SONGS_DIR),
                    help="standardized songs root (default: <repo>/data/songs)")
    ap.add_argument("--song", action="append", default=[],
                    help="song id (repeatable or comma-separated); default all packages")
    ap.add_argument("--json", action="store_true", help="print JSON instead of table")
    ap.add_argument("--markdown", action="store_true", help="print Markdown table")
    args = ap.parse_args(argv)

    songs_dir = Path(args.songs_dir)
    if not songs_dir.is_absolute():
        songs_dir = (ROOT / songs_dir).resolve()
    results = collect_songs(songs_dir, args.song)
    if not results:
        raise SystemExit(f"no song packages under {songs_dir}")
    if args.json:
        print(json.dumps({"songs_dir": str(songs_dir), "songs": results},
                         ensure_ascii=False, indent=2))
    elif args.markdown:
        print_markdown(results)
    else:
        print_table(results)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
