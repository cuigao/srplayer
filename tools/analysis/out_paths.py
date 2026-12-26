"""Resolve local test/analysis inputs with an `out/` -> archive fallback.

`out/` is the live working directory: tools write regenerated data there.
`archive/out-archive/` holds a locked snapshot of earlier local inputs that
cannot be rebuilt from the git checkout alone (retail captures, fixtures,
menu reference PNGs, SR01 capture trace, ...).  Resolution order is:

    out/<rel>                    (preferred, live working copy)
    archive/out-archive/<rel>    (fallback snapshot)
    out/<rel>                    (not present anywhere; let callers create it)

Some large original-capture directories/logs are stored as per-case 7z
archives under `archive/out-archive/game-run/7z/`; `ensure_from_7z()` extracts
the owning archive into `out/game-run/` on demand.

The archive root can be overridden with the `SR_OUT_ARCHIVE` environment
variable or `set_archive_root()` (CLI `--archive`).

The local original game directory is located by `game_dir()`: `SR_GAME_DIR` /
`GAME_DIR` process env if set, else `GAME_DIR=` from `srplayer.env`, else the
sibling `../Symphonic Rain`, else the legacy `archive/Symphonic Rain`.
"""

from __future__ import annotations

import json
import os
import shutil
import subprocess
import threading
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT_ROOT = ROOT / "out"
DEFAULT_ARCHIVE = ROOT / "archive" / "out-archive"

_extract_lock = threading.Lock()
_extract_done: set[tuple[str, str]] = set()


def archive_root() -> Path:
    override = os.environ.get("SR_OUT_ARCHIVE")
    if override:
        return Path(override).resolve()
    return DEFAULT_ARCHIVE


def set_archive_root(path: str | Path) -> None:
    os.environ["SR_OUT_ARCHIVE"] = str(Path(path).resolve())


def _read_env_game_dir() -> str:
    """Read GAME_DIR= from the local srplayer.env (same rules as PowerShell)."""
    env_path = ROOT / "srplayer.env"
    if not env_path.is_file():
        return ""
    try:
        text = env_path.read_text(encoding="utf-8-sig", errors="replace")
    except OSError:
        return ""
    for raw_line in text.splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        if key.strip().upper() != "GAME_DIR":
            continue
        value = value.strip()
        if len(value) >= 2 and value[0] == value[-1] and value[0] in "\"'":
            value = value[1:-1].strip()
        if value:
            return value
    return ""


def game_dir() -> Path:
    """Locate the local Symphonic Rain game directory (contains Game.pak)."""
    candidates: list[Path] = []
    for override in (os.environ.get("SR_GAME_DIR"), os.environ.get("GAME_DIR")):
        if override:
            value = Path(override)
            candidates.append(value if value.is_absolute() else ROOT / value)
    env_value = _read_env_game_dir()
    if env_value:
        value = Path(env_value)
        candidates.append(value if value.is_absolute() else ROOT / value)
    candidates.append(ROOT.parent / "Symphonic Rain")
    candidates.append(ROOT / "archive" / "Symphonic Rain")
    for candidate in candidates:
        if (candidate / "Game.pak").is_file():
            return candidate
    return candidates[0]


def out_path(rel: str | Path) -> Path:
    rel_path = Path(rel)
    live = OUT_ROOT / rel_path
    if live.exists():
        return live
    snapshot = archive_root() / rel_path
    if snapshot.exists():
        return snapshot
    return live


def find_7z() -> str | None:
    candidates = [
        r"C:\Program Files\7-Zip\7z.exe",
        r"C:\Program Files (x86)\7-Zip\7z.exe",
    ]
    for candidate in candidates:
        if Path(candidate).exists():
            return candidate
    for name in ("7z", "7za", "7zz"):
        exe = shutil.which(name)
        if exe:
            return exe
    return None


def ensure_from_7z(rel: str | Path) -> Path:
    """Resolve `rel`; if it only exists inside a 7z case archive, extract it to out/."""
    rel_path = Path(rel)
    live = OUT_ROOT / rel_path
    if live.exists():
        return live
    direct = archive_root() / rel_path
    if direct.exists():
        return direct
    base = archive_root() / "game-run" / "7z"
    manifest_path = base / "manifest.json"
    if not manifest_path.is_file():
        return live
    try:
        data = json.loads(manifest_path.read_text(encoding="utf-8"))
    except Exception:
        return live
    key = rel_path.as_posix()
    inner = key[len("game-run/"):] if key.startswith("game-run/") else key
    archive_name = None
    for info in data.get("cases", {}).values():
        members = info.get("paths", [])
        if any(inner == m or inner.startswith(m + "/") for m in members):
            archive_name = info.get("archive")
            break
    if not archive_name:
        return live
    archive = base / archive_name
    if not archive.is_file():
        return live
    exe = find_7z()
    if not exe:
        raise RuntimeError(
            f"7z is required to extract {archive}; install 7-Zip or pass --archive "
            "pointing at an extracted snapshot")
    marker = (str(archive.resolve()), str(live.resolve()))
    with _extract_lock:
        if not live.exists() and marker not in _extract_done:
            target = OUT_ROOT / "game-run"
            target.mkdir(parents=True, exist_ok=True)
            proc = subprocess.run(
                [exe, "x", "-y", "-bd", f"-o{target}", str(archive)],
                capture_output=True, text=True, errors="replace")
            if proc.returncode != 0:
                raise RuntimeError(
                    f"7z extract failed for {archive}: {proc.stderr[-500:]}")
            _extract_done.add(marker)
    return OUT_ROOT / rel_path if (OUT_ROOT / rel_path).exists() else live
