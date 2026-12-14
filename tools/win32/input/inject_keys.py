"""Inject keyboard strokes through the Interception driver (test-only).

The original game reads its gameplay keyboard through DirectInput. Synthetic
Win32 input (keybd_event/SendInput) is not visible to DirectInput, so tests that
need real lane presses or the Free Play countdown keys must inject at the driver
level.

Requirements:
  * Interception driver installed (https://github.com/oblitum/Interception)
  * interception.dll built from the upstream `library/interception.c`, 32-bit or
    64-bit matching this Python interpreter, path in --dll or INTERCEPTION_DLL

This script is a test prototype; it is not part of the runtime.
"""

from __future__ import annotations

import argparse
import ctypes
import os
import sys
import time

# Set 1 scan codes. Extended keys also need state bit 0x02.
KEYS = {
    "esc": (0x01, False),
    "enter": (0x1C, False),
    "space": (0x39, False),
    "tab": (0x0F, False),
    "backspace": (0x0E, False),
    "up": (0x48, True),
    "down": (0x50, True),
    "left": (0x4B, True),
    "right": (0x4D, True),
    "a": (0x1E, False),
    "b": (0x30, False),
    "c": (0x2E, False),
    "d": (0x20, False),
    "e": (0x12, False),
    "f": (0x21, False),
    "g": (0x22, False),
    "h": (0x23, False),
    "i": (0x17, False),
    "j": (0x24, False),
    "k": (0x25, False),
    "l": (0x26, False),
    "m": (0x32, False),
    "n": (0x31, False),
    "o": (0x18, False),
    "p": (0x19, False),
    "q": (0x10, False),
    "r": (0x13, False),
    "s": (0x1F, False),
    "t": (0x14, False),
    "u": (0x16, False),
    "v": (0x2F, False),
    "w": (0x11, False),
    "x": (0x2D, False),
    "y": (0x15, False),
    "z": (0x2C, False),
    "semicolon": (0x27, False),
    "comma": (0x33, False),
    "period": (0x34, False),
    "slash": (0x35, False),
    "0": (0x0B, False),
    "1": (0x02, False),
    "2": (0x03, False),
    "3": (0x04, False),
    "4": (0x05, False),
    "5": (0x06, False),
    "6": (0x07, False),
    "7": (0x08, False),
    "8": (0x09, False),
    "9": (0x0A, False),
}


class Stroke(ctypes.Structure):
    _fields_ = [
        ("code", ctypes.c_ushort),
        ("state", ctypes.c_ushort),
        ("information", ctypes.c_uint),
    ]


def load_dll(path: str):
    dll = ctypes.WinDLL(path)
    dll.interception_create_context.restype = ctypes.c_void_p
    dll.interception_is_keyboard.argtypes = [ctypes.c_int]
    dll.interception_is_keyboard.restype = ctypes.c_int
    dll.interception_send.argtypes = [
        ctypes.c_void_p,
        ctypes.c_int,
        ctypes.POINTER(Stroke),
        ctypes.c_uint,
    ]
    dll.interception_send.restype = ctypes.c_int
    dll.interception_destroy_context.argtypes = [ctypes.c_void_p]
    return dll


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--dll",
        default=os.environ.get("INTERCEPTION_DLL", "interception.dll"),
        help="path to interception.dll (or set INTERCEPTION_DLL)",
    )
    parser.add_argument("--device", type=int, default=1, help="keyboard device 1..10")
    parser.add_argument(
        "keys",
        nargs="+",
        help="key[:hold_ms] or sleep:ms; e.g. enter y:80 sleep:500 esc:1500",
    )
    args = parser.parse_args()

    dll = load_dll(args.dll)
    ctx = dll.interception_create_context()
    if not ctx or not dll.interception_is_keyboard(args.device):
        print(f"device {args.device} is not a keyboard", file=sys.stderr)
        return 1

    sent = 0
    for item in args.keys:
        if item.startswith("sleep:"):
            time.sleep(float(item.split(":", 1)[1]) / 1000.0)
            continue
        name, _, hold = item.partition(":")
        name = name.lower()
        if name not in KEYS:
            print(f"unknown key: {name}", file=sys.stderr)
            return 1
        hold_ms = float(hold) if hold else 50.0
        code, extended = KEYS[name]
        e0 = 0x02 if extended else 0
        down = Stroke(code, e0, 0)
        up = Stroke(code, 0x01 | e0, 0)
        dll.interception_send(ctx, args.device, ctypes.byref(down), 1)
        time.sleep(hold_ms / 1000.0)
        dll.interception_send(ctx, args.device, ctypes.byref(up), 1)
        sent += 1
        time.sleep(0.05)
    dll.interception_destroy_context(ctx)
    print(f"sent {sent} key(s) to device {args.device}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
