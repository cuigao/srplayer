"""Check that the built SR.EXE is a Windows 3.x NE executable."""

from __future__ import annotations

import struct
import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) > 1:
        path = Path(sys.argv[1])
    else:
        path = Path(__file__).resolve().parents[3] / "out" / "win31" / "build" / "SR.EXE"
    data = path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        print("not an MZ executable:", path)
        return 1
    ne_offset = struct.unpack_from("<H", data, 0x3C)[0]
    if ne_offset + 2 > len(data) or data[ne_offset:ne_offset + 2] != b"NE":
        print("missing NE header at", hex(ne_offset))
        return 1
    print(f"OK {path} size={len(data)} NE=0x{ne_offset:x}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
