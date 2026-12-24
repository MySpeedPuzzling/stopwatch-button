#!/usr/bin/env python3
"""Regenerates docs/images from the simulator: the pixels are drawn by the same code as on the device."""

import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

SCALE = 3
BORDER = 4  # in display pixels


def write_png(path, rows):
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\0" + bytes(255 if on else 16 for on in row) for row in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    path.write_bytes(
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    )


def main():
    program, target = sys.argv[1], pathlib.Path(sys.argv[2])
    target.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        subprocess.run([program, "--screenshots", folder], check=True)
        for source in sorted(pathlib.Path(folder).glob("*.pbm")):
            values = source.read_text().split()[3:]
            image = [[v == "1" for v in values[y * 128 : (y + 1) * 128]] for y in range(64)]
            blank = [False] * (128 + 2 * BORDER)
            framed = [blank] * BORDER + [[False] * BORDER + r + [False] * BORDER for r in image] + [blank] * BORDER
            scaled = [[on for on in row for _ in range(SCALE)] for row in framed for _ in range(SCALE)]
            write_png(target / f"{source.stem}.png", scaled)


if __name__ == "__main__":
    main()
