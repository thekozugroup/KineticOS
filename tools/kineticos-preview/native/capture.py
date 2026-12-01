#!/usr/bin/env python3
"""Capture a KineticOS emulator screen as an upright 64 x 128 PNG.

Pure standard library. The source is the emulator's exact LCD dump from
`flipperemu shot --text`: 32 lines of 128 characters, each character two
stacked pixels (' ' none, '▀' top, '▄' bottom, '█' both). Using this dump
instead of the window's PPM avoids colour thresholds, scaling and bezel
cropping, so every pixel matches the firmware's frame buffer.

KineticOS runs the 128 x 64 LCD in portrait. The landscape frame is turned
90 degrees clockwise: landscape column x becomes portrait row x, and
landscape row y becomes portrait column 63 - y. The PNG is 1-bit greyscale,
black ink on white.

Usage:
  capture.py OUT.png                 ask the running device (default: recap)
  capture.py OUT.png --device demo   another emulator device
  capture.py OUT.png --text IN.txt   convert a saved `shot --text` dump
  capture.py OUT.png --landscape     keep the raw 128 x 64 orientation

Environment: FLIPPEREMU (path to flipperemu) and FLIPPEREMU_PYTHON (the
interpreter that runs it) override the defaults in the local tool cache.
"""
import argparse
import os
import struct
import subprocess
import sys
import zlib

W, H = 128, 64
CACHE = os.path.expanduser("~/Library/Caches/AI-Development/KineticOS")
EMU = os.environ.get("FLIPPEREMU", os.path.join(CACHE, "emu-v0.1.0", "flipperemu"))
EMU_PY = os.environ.get(
    "FLIPPEREMU_PYTHON", os.path.join(CACHE, "fbt-1.5.1", "toolchain", "current", "bin", "python3")
)
CELLS = {" ": (0, 0), "▀": (1, 0), "▄": (0, 1), "█": (1, 1)}


def read_dump(device, text_path):
    if text_path:
        with open(text_path, encoding="utf-8") as f:
            return f.read()
    out = subprocess.run(
        [EMU_PY, EMU, "-d", device, "shot", "--text"],
        check=True, capture_output=True, text=True, encoding="utf-8",
    )
    return out.stdout


def parse(dump):
    """Return a H x W grid of 0/1 (1 = lit pixel = ink)."""
    lines = dump.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    if len(lines) != H // 2:
        sys.exit(f"expected {H // 2} lines in the dump, got {len(lines)}")
    grid = [[0] * W for _ in range(H)]
    for row, line in enumerate(lines):
        if len(line) > W:
            sys.exit(f"line {row} is {len(line)} characters, expected at most {W}")
        for x, ch in enumerate(line.ljust(W)):
            if ch not in CELLS:
                sys.exit(f"unexpected character {ch!r} at line {row}, column {x}")
            top, bottom = CELLS[ch]
            grid[2 * row][x] = top
            grid[2 * row + 1][x] = bottom
    return grid


def to_portrait(grid):
    # portrait[py][px] = landscape[63 - px][py]
    return [[grid[H - 1 - px][py] for px in range(H)] for py in range(W)]


def write_png(path, grid):
    h, w = len(grid), len(grid[0])
    raw = bytearray()
    for row in grid:
        raw.append(0)  # filter: none
        bits = 0
        for x, ink in enumerate(row):
            bits = (bits << 1) | (0 if ink else 1)  # ink black, paper white
            if x % 8 == 7:
                raw.append(bits)
                bits = 0
        if w % 8:
            raw.append(bits << (8 - w % 8))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 1, 0, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("out", help="PNG to write")
    ap.add_argument("--device", default="recap", help="emulator device name")
    ap.add_argument("--text", help="read a saved `shot --text` dump instead of the device")
    ap.add_argument("--landscape", action="store_true", help="keep the raw 128 x 64 frame")
    args = ap.parse_args()
    grid = parse(read_dump(args.device, args.text))
    if not args.landscape:
        grid = to_portrait(grid)
    write_png(args.out, grid)
    print(f"{args.out}: {len(grid[0])} x {len(grid)}")


if __name__ == "__main__":
    main()
