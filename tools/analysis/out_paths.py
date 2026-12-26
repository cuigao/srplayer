"""Resolve local test/analysis inputs with an `out/` -> archive fallback.

`out/` is the live working directory: tools write regenerated data there.
`archive/out-archive/` holds a locked snapshot of earlier local inputs that
cannot be rebuilt from the git checkout alone (retail captures, fixtures,
menu reference PNGs, SR01 capture trace, ...).  Resolution order is:

    out/<rel>                    (preferred, live working copy)
    archive/out-archive/<rel>    (fallback snapshot)
    out/<rel>                    (not present anywhere; let callers create it)

The archive root can be overridden with the `SR_OUT_ARCHIVE` environment
variable or `set_archive_root()` (CLI `--archive`).
"""

from __future__ import annotations

import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT_ROOT = ROOT / "out"
DEFAULT_ARCHIVE = ROOT / "archive" / "out-archive"


def archive_root() -> Path:
    override = os.environ.get("SR_OUT_ARCHIVE")
    if override:
        return Path(override).resolve()
    return DEFAULT_ARCHIVE


def set_archive_root(path: str | Path) -> None:
    os.environ["SR_OUT_ARCHIVE"] = str(Path(path).resolve())


def out_path(rel: str | Path) -> Path:
    rel_path = Path(rel)
    live = OUT_ROOT / rel_path
    if live.exists():
        return live
    snapshot = archive_root() / rel_path
    if snapshot.exists():
        return snapshot
    return live
