"""Converts every .ppm in a folder to a 2x scaled PNG, without needing any packages."""
import pathlib
import struct
import sys
import zlib

SCALE = 2
for ppm in pathlib.Path(sys.argv[1]).glob("*.ppm"):
    header, data = ppm.read_bytes().split(b"255\n", 1)
    w, h = map(int, header.split()[1:3])
    rows = b""
    for y in range(h):
        row = data[y * w * 3:(y + 1) * w * 3]
        wide = b"".join(row[x * 3:x * 3 + 3] * SCALE for x in range(w))
        rows += (b"\0" + wide) * SCALE

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    ihdr = struct.pack(">IIBBBBB", w * SCALE, h * SCALE, 8, 2, 0, 0, 0)
    ppm.with_suffix(".png").write_bytes(
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
    ppm.unlink()
