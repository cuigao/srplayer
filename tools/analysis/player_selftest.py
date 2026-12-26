#!/usr/bin/env python3
"""Regression tests for the unified single-process srplayer executable.

Covers:
  * song catalog listing through srplayer (former srselect front end);
  * one-shot --play launch: select resolves the request and the in-process
    reader runs it headlessly from fixture data (no child process);
  * full menu session -> in-process reader -> Song Select resume lifecycle
    (uses the --auto-launch/--menu-auto-quit test hooks; skipped gracefully
    only when the current session has no usable SDL video device);
  * --trainer-arg forwarding/validation (and legacy --reader-arg alias);
  * source check that the launcher no longer spawns a child executable.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PLAYER = ROOT / "build-cmake" / "Release" / "srplayer.exe"
FIXTURE = ROOT / "out" / "trainer_selftest" / "fixture" / "frames.csv"


def make_fixture() -> None:
    FIXTURE.parent.mkdir(parents=True, exist_ok=True)
    with FIXTURE.open("w", encoding="utf-8", newline="") as out:
        out.write("index,audio,delta,state\n")
        ticks_per_frame = 88200 // 60
        for i in range(360):
            out.write(f"{i},{i * ticks_per_frame},1,3\n")


def run(args: list[str], timeout: int = 60) -> subprocess.CompletedProcess[str]:
    # Keep user config files out of the test matrix: loadUserConfig() prefers
    # %APPDATA%/srplayer/config.json, so point APPDATA at a local empty dir.
    env = os.environ.copy()
    env["APPDATA"] = str(ROOT / "out" / "trainer_selftest" / "appdata")
    (ROOT / "out" / "trainer_selftest" / "appdata").mkdir(parents=True, exist_ok=True)
    return subprocess.run(
        [str(PLAYER), *args],
        cwd=ROOT,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
        env=env,
    )


def main() -> int:
    if not PLAYER.exists():
        print(f"player_selftest: missing {PLAYER}", file=sys.stderr)
        return 1
    make_fixture()
    appdata_root = ROOT / "out" / "trainer_selftest" / "appdata"
    (appdata_root / "srplayer").mkdir(parents=True, exist_ok=True)
    (appdata_root / "srplayer" / "config.json").unlink(missing_ok=True)
    failures = 0

    def check(condition: bool, message: str) -> None:
        nonlocal failures
        if not condition:
            print(f"FAIL: {message}", file=sys.stderr)
            failures += 1

    common_reader_args = [
        "--trainer-arg", "--fixture", "--trainer-arg", str(FIXTURE),
        "--trainer-arg", "--word", "--trainer-arg", "off",
        "--trainer-arg", "--auto-free", "--trainer-arg", "1",
        "--trainer-arg", "--loop-a", "--trainer-arg", "0.5",
        "--trainer-arg", "--loop-b", "--trainer-arg", "1.1",
        "--trainer-arg", "--max-loops", "--trainer-arg", "1",
    ]

    # 1. Catalog/list mode via the unified front end.
    listed = run(["--list", "--songs", str(ROOT / "data" / "songs")])
    check(listed.returncode == 0, "srplayer --list exits 0")
    check("DEMO" in listed.stdout and "\t" in listed.stdout,
          "srplayer --list prints song ids")

    # 2. One-shot --play: select resolves args, reader runs in-process
    #    headless on the fixture (no window, no child process).
    one_shot = run([
        "--play", "DEMO", "--songs", str(ROOT / "data" / "songs"),
        "--ui", str(ROOT / "assets" / "ui" / "default"), "--language", "en",
        *common_reader_args,
    ])
    check(one_shot.returncode == 0, "one-shot --play exits 0")
    check("launch: --song" in one_shot.stdout, "one-shot prints launch args")
    check("--difficulty normal" in one_shot.stdout and "--language en" in one_shot.stdout,
          "one-shot forwards default Normal difficulty and language")
    check("renderer: headless fixture" in one_shot.stdout,
          "one-shot reader runs in-process headlessly")
    check("trainer.loop,1,0.5,1.1,0,21" in one_shot.stdout and
          "trainer: loops=1" in one_shot.stdout,
          "one-shot reader executed fixture A-B loop")
    for bad in ("srreader", "CreateProcess", "not found"):
        check(bad not in one_shot.stdout and bad not in one_shot.stderr,
              f"one-shot output has no child-spawn artifact ({bad})")

    # 3. Full menu -> reader -> Song Select resume lifecycle. The two menu
    #    sessions render one frame each, so this requires a usable video
    #    session; report SKIP only if SDL cannot create the test window.
    lifecycle = run([
        "--select", "--start-song", "DEMO",
        "--songs", str(ROOT / "data" / "songs"),
        "--ui", str(ROOT / "assets" / "ui" / "default"), "--language", "en",
        "--auto-launch", "--menu-auto-quit",
        *common_reader_args,
    ])
    video_unavailable = ("SDL_Init failed" in lifecycle.stderr or
                         "SDL_CreateWindow failed" in lifecycle.stderr or
                         "SDL_CreateRenderer failed" in lifecycle.stderr)
    if video_unavailable:
        print("player_selftest: menu lifecycle skipped (no SDL video device)")
    else:
        check(lifecycle.returncode == 0, "menu lifecycle exits 0")
        check("launch: --song" in lifecycle.stdout,
              "menu session produced launch request")
        check("renderer: headless fixture" in lifecycle.stdout,
              "menu lifecycle ran reader in-process")
        check("menu: resumed song=DEMO difficulty=normal status=trainer exited: 0"
              in lifecycle.stdout,
              "Song Select resumed with trainer status and selection")
        for bad in ("srreader", "CreateProcess"):
            check(bad not in lifecycle.stdout and bad not in lifecycle.stderr,
                  f"menu lifecycle has no child-spawn artifact ({bad})")

    # 3b. Option / ConfigMenu one-frame screenshot shape check.
    option_shot = ROOT / "out" / "trainer_selftest" / "option_shot.bmp"
    if option_shot.exists():
        option_shot.unlink()
    option = run([
        "--songs", str(ROOT / "data" / "songs"),
        "--ui", str(ROOT / "assets" / "ui" / "default"),
        "--option-shot", str(option_shot),
    ])
    option_video_unavailable = (
        "SDL_Init failed" in option.stderr or
        "SDL_CreateWindow failed" in option.stderr or
        "SDL_CreateRenderer failed" in option.stderr)
    if option_video_unavailable:
        print("player_selftest: option screenshot skipped (no SDL video device)")
    else:
        check(option.returncode == 0, "Option screenshot exits 0")
        check("saved screenshot:" in option.stdout, "Option screenshot reports saved")
        check(option_shot.exists(), "Option screenshot file exists")
        if option_shot.exists():
            data = option_shot.read_bytes()
            check(data[:2] == b"BM" and len(data) > 100000,
                  "Option screenshot is a non-empty BMP")
            width = int.from_bytes(data[18:22], "little")
            height = int.from_bytes(data[22:26], "little")
            check(width == 1280 and abs(height) == 720,
                  "Option screenshot is 1280x720")

    # Generic --menu-shot title/select hooks (default UI pack, no game art).
    for screen, extra in (("title", []), ("select", ["--menu-song", "DEMO"])):
        shot = ROOT / "out" / "trainer_selftest" / f"menu_{screen}.bmp"
        if shot.exists():
            shot.unlink()
        shot_run = run([
            "--songs", str(ROOT / "data" / "songs"),
            "--ui", str(ROOT / "assets" / "ui" / "default"),
            "--menu-shot", screen, str(shot), "--menu-mouse", "640", "360",
            *extra,
        ])
        shot_video_unavailable = (
            "SDL_Init failed" in shot_run.stderr or
            "SDL_CreateWindow failed" in shot_run.stderr or
            "SDL_CreateRenderer failed" in shot_run.stderr)
        if shot_video_unavailable:
            print(f"player_selftest: --menu-shot {screen} skipped (no SDL video device)")
        else:
            check(shot_run.returncode == 0,
                  f"--menu-shot {screen} exits 0")
            check("saved screenshot:" in shot_run.stdout,
                  f"--menu-shot {screen} reports saved")
            check(shot.exists() and shot.read_bytes()[:2] == b"BM",
                  f"--menu-shot {screen} writes BMP")

    # 3c. Persisted Option config feeds the in-process reader launch args.
    appdata_cfg = ROOT / "out" / "trainer_selftest" / "appdata" / "srplayer" / "config.json"
    appdata_cfg.parent.mkdir(parents=True, exist_ok=True)
    appdata_cfg.write_text(
        '{"format":"sr-config/1","audio":{"music_volume":0.7,"sample_volume":1.0},'
        '"input":{"offset_ms":0,"difficulty":"normal"},"ui":{"pack":"default"},'
        '"option":{"bgm_volume":70,"voice_volume":100,"se_volume":100,'
        '"rear_volume":90,"main_volume":100,"key_volume":100,"window_mode":true,'
        '"text_speed":65,"window_transparency":65,"auto_play_wait":1500,'
        '"effect_mode":"normal","show_place_name":false,"auto_adv":true,'
        '"auto_free":true,"word_mode":"off","anime":false}}\n',
        encoding="utf-8")
    try:
        configured = run([
            "--play", "DEMO", "--songs", str(ROOT / "data" / "songs"),
            "--ui", str(ROOT / "assets" / "ui" / "default"), "--language", "en",
            "--reader-arg", "--fixture", "--reader-arg", str(FIXTURE),
        ])
        check("--difficulty normal" in configured.stdout,
              "persisted Normal difficulty reaches reader args")
        check("--word off" in configured.stdout, "persisted word_mode reaches reader args")
        check("--anime off" in configured.stdout, "persisted anime reaches reader args")
        check("--auto-free 1" in configured.stdout,
              "persisted auto_free reaches reader args")
    finally:
        appdata_cfg.unlink(missing_ok=True)

    # 3d. Option screen clicks really drive saved config and PLAY args:
    #     Rank Easy -> input.difficulty=easy -> --difficulty easy;
    #     Main Sound left arrow -> main_volume 95, audio.music_volume 0.95.
    option_click_bmp = ROOT / "out" / "trainer_selftest" / "option_click.bmp"
    appdata_cfg.unlink(missing_ok=True)
    rank_click = run([
        "--songs", str(ROOT / "data" / "songs"),
        "--ui", str(ROOT / "assets" / "ui" / "default"),
        "--menu-shot", "option", str(option_click_bmp),
        "--menu-mouse", "900", "365", "--menu-click",
    ])
    click_video_unavailable = (
        "SDL_Init failed" in rank_click.stderr or
        "SDL_CreateWindow failed" in rank_click.stderr or
        "SDL_CreateRenderer failed" in rank_click.stderr)
    if click_video_unavailable:
        print("player_selftest: Option click checks skipped (no SDL video device)")
    else:
        check(rank_click.returncode == 0, "Option RankEasy click exits 0")
        saved_easy = json.loads(appdata_cfg.read_text(encoding="utf-8"))
        check(saved_easy.get("input", {}).get("difficulty") == "easy",
              "Option RankEasy persists input.difficulty=easy")
        easy_launch = run([
            "--play", "DEMO", "--songs", str(ROOT / "data" / "songs"),
            "--ui", str(ROOT / "assets" / "ui" / "default"), "--language", "en",
            "--reader-arg", "--fixture", "--reader-arg", str(FIXTURE),
        ])
        check("--difficulty easy" in easy_launch.stdout,
              "saved Option Easy reaches PLAY reader args")

        appdata_cfg.unlink(missing_ok=True)
        main_click = run([
            "--songs", str(ROOT / "data" / "songs"),
            "--ui", str(ROOT / "assets" / "ui" / "default"),
            "--menu-shot", "option", str(option_click_bmp),
            "--menu-mouse", "886", "152", "--menu-click",
        ])
        check(main_click.returncode == 0, "Option Main Sound left arrow exits 0")
        saved_main = json.loads(appdata_cfg.read_text(encoding="utf-8"))
        check(saved_main.get("option", {}).get("main_volume") == 95 and
              abs(saved_main.get("audio", {}).get("music_volume", 0.0) - 0.95) < 1e-4,
              "Option Main Sound nudge persists main_volume=95 and music gains 0.95")
        normal_launch = run([
            "--play", "DEMO", "--songs", str(ROOT / "data" / "songs"),
            "--ui", str(ROOT / "assets" / "ui" / "default"), "--language", "en",
            "--reader-arg", "--fixture", "--reader-arg", str(FIXTURE),
        ])
        check("--difficulty normal" in normal_launch.stdout,
              "fresh default Normal still reaches PLAY after volume edit")
        appdata_cfg.unlink(missing_ok=True)

    # 4. --trainer-arg validation and legacy --reader-arg alias.
    missing = run(["--play", "DEMO", "--songs", str(ROOT / "data" / "songs"),
                   "--trainer-arg"])
    check(missing.returncode != 0 and "missing value for --trainer-arg" in missing.stderr,
          "missing --trainer-arg value rejected")
    missing_legacy = run(["--play", "DEMO", "--songs", str(ROOT / "data" / "songs"),
                          "--reader-arg"])
    check(missing_legacy.returncode != 0 and
          "missing value for --reader-arg" in missing_legacy.stderr,
          "missing legacy --reader-arg value rejected")
    legacy = run([
        "--play", "DEMO", "--songs", str(ROOT / "data" / "songs"),
        "--ui", str(ROOT / "assets" / "ui" / "default"), "--language", "en",
        "--reader-arg", "--fixture", "--reader-arg", str(FIXTURE),
        "--reader-arg", "--word", "--reader-arg", "off",
    ])
    check(legacy.returncode == 0 and "renderer: headless fixture" in legacy.stdout,
          "legacy --reader-arg alias still forwards arguments")

    # 5. Source-level guarantee: unified launcher uses in-process call, not
    #    CreateProcess/ShellExecute/system.
    for rel in ("src/app/srplayer_main.cpp", "src/app/select_main.cpp"):
        text = (ROOT / rel).read_text(encoding="utf-8")
        for forbidden in ("CreateProcessA", "CreateProcessW", "ShellExecute",
                          "std::system"):
            check(forbidden not in text,
                  f"{rel} does not contain {forbidden}")

    if failures == 0:
        print("player_selftest: ok")
        return 0
    print(f"player_selftest: {failures} failure(s)", file=sys.stderr)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
