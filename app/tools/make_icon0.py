#!/usr/bin/env python3
"""Draw the 512x512 icon0.png for KodiPS4 - Native Test.

No third-party modules. The glyphs come from the same bitmap table that the
application uses (src/font8x8.h), so the icon and the screen agree.
"""

import re
import struct
import sys
import zlib
from pathlib import Path

SIZE = 512

ROOT = Path(__file__).resolve().parent.parent
FONT_HEADER = ROOT / "src" / "font8x8.h"


def load_font(path=FONT_HEADER):
    text = path.read_text()
    rows = re.findall(r"\{\s*((?:0x[0-9a-fA-F]{2},\s*){7}0x[0-9a-fA-F]{2})\s*\}", text)
    if len(rows) != 128:
        raise SystemExit("font table in %s has %d glyphs, expected 128" % (path, len(rows)))
    return [[int(v, 16) for v in row.split(",")] for row in rows]


FONT = load_font()


def png_chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def write_png(path, pixels):
    raw = bytearray()
    for y in range(SIZE):
        raw.append(0)  # filter: none
        row = pixels[y]
        for x in range(SIZE):
            raw.extend(row[x])
    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)
    data = b"\x89PNG\r\n\x1a\n"
    data += png_chunk(b"IHDR", header)
    data += png_chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    data += png_chunk(b"IEND", b"")
    Path(path).write_bytes(data)


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/sce_sys/icon0.png")

    pixels = [[(0, 0, 0, 0)] * SIZE for _ in range(SIZE)]

    # Background: vertical gradient from dark navy to slate.
    for y in range(SIZE):
        t = y / (SIZE - 1)
        r = int(16 + (28 - 16) * t)
        g = int(24 + (38 - 24) * t)
        b = int(32 + (48 - 32) * t)
        pixels[y] = [(r, g, b, 255)] * SIZE

    # Accent bar at the top.
    for y in range(0, 24):
        pixels[y] = [(79, 163, 255, 255)] * SIZE

    def rect(x, y, w, h, colour):
        for iy in range(max(0, y), min(SIZE, y + h)):
            row = pixels[iy]
            for ix in range(max(0, x), min(SIZE, x + w)):
                row[ix] = colour

    def text(x, y, string, scale, colour):
        for ch in string:
            code = ord(ch)
            if code > 127:
                code = ord("?")
            glyph = FONT[code]
            for row in range(8):
                for col in range(8):
                    if glyph[row] & (1 << col):
                        rect(x + col * scale, y + row * scale, scale, scale, colour)
            x += 8 * scale
        return x

    def width(string, scale):
        return len(string) * 8 * scale

    white = (240, 240, 240, 255)
    accent = (79, 163, 255, 255)

    s = 12
    text((SIZE - width("KODI", s)) // 2, 110, "KODI", s, white)
    s = 10
    text((SIZE - width("PS4", s)) // 2, 230, "PS4", s, accent)
    s = 3
    text((SIZE - width("NATIVE TEST", s)) // 2, 340, "NATIVE TEST", s, white)

    # Colour bars along the bottom.
    bars = [
        (255, 255, 255, 255),
        (255, 255, 0, 255),
        (0, 255, 255, 255),
        (0, 255, 0, 255),
        (255, 0, 255, 255),
        (255, 0, 0, 255),
        (0, 0, 255, 255),
        (0, 0, 0, 255),
    ]
    bar_w = SIZE // len(bars)
    for i, colour in enumerate(bars):
        rect(i * bar_w, 420, bar_w if i < len(bars) - 1 else SIZE - i * bar_w, 60, colour)

    out.parent.mkdir(parents=True, exist_ok=True)
    write_png(out, pixels)
    print("wrote %s (%d bytes)" % (out, out.stat().st_size))


if __name__ == "__main__":
    main()
