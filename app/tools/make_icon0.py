#!/usr/bin/env python3
"""Make sce_sys/icon0.png from the official Kodi icon.

The source is the official Kodi icon at the root of the repository
(icon.png). It is read, resampled to 512x512 and written as an RGBA PNG,
which is the size and format that the PS4 package expects.

The source file is only read, never written.
No third-party modules.
"""

import struct
import sys
import zlib
from pathlib import Path

SIZE = 512
# ../../icon.png from app/tools/make_icon0.py
DEFAULT_SOURCE = Path(__file__).resolve().parent.parent.parent / "icon.png"


def fail(message):
    raise SystemExit("make_icon0: " + message)


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def read_png(path):
    """Return (width, height, rows of (r, g, b)) for an 8-bit RGB/RGBA PNG."""
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        fail("%s is not a PNG file" % path)

    pos = 8
    header = None
    idat = bytearray()
    palette = None
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        kind = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length

        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = body
        elif kind == b"IDAT":
            idat += body
        elif kind == b"IEND":
            break

    if header is None:
        fail("no IHDR chunk in %s" % path)

    width, height, depth, colour_type, _comp, _filt, interlace = header
    if depth != 8:
        fail("source is %d bits per channel, this tool wants 8" % depth)
    if interlace != 0:
        fail("source is interlaced, this tool wants a plain PNG")
    if colour_type not in (2, 6, 3):
        fail("source colour type %d is not RGB, RGBA or palette" % colour_type)

    channels = {2: 3, 6: 4, 3: 1}[colour_type]
    stride = width * channels
    raw = zlib.decompress(bytes(idat))

    rows = []
    previous = bytearray(stride)
    pos = 0
    for _y in range(height):
        filter_type = raw[pos]
        line = bytearray(raw[pos + 1:pos + 1 + stride])
        pos += 1 + stride

        if filter_type == 1:
            for i in range(channels, stride):
                line[i] = (line[i] + line[i - channels]) & 0xFF
        elif filter_type == 2:
            for i in range(stride):
                line[i] = (line[i] + previous[i]) & 0xFF
        elif filter_type == 3:
            for i in range(stride):
                left = line[i - channels] if i >= channels else 0
                line[i] = (line[i] + ((left + previous[i]) >> 1)) & 0xFF
        elif filter_type == 4:
            for i in range(stride):
                left = line[i - channels] if i >= channels else 0
                up = previous[i]
                upleft = previous[i - channels] if i >= channels else 0
                line[i] = (line[i] + paeth(left, up, upleft)) & 0xFF
        elif filter_type != 0:
            fail("unknown filter type %d" % filter_type)

        if colour_type == 3:
            if palette is None:
                fail("palette image without a PLTE chunk")
            row = [tuple(palette[line[i] * 3:line[i] * 3 + 3]) for i in range(width)]
        else:
            row = [tuple(line[i * channels:i * channels + 3]) for i in range(width)]

        rows.append(row)
        previous = line

    return width, height, rows


def resample(width, height, rows, size=SIZE):
    """Area-average resample to size x size."""
    # Source span and weight for each destination column and row.
    def spans(src, dst):
        result = []
        scale = src / dst
        for i in range(dst):
            start = i * scale
            end = (i + 1) * scale
            first = int(start)
            last = min(int(end) + 1, src)
            weights = []
            for j in range(first, last):
                overlap = min(end, j + 1) - max(start, j)
                if overlap > 0:
                    weights.append((j, overlap))
            total = sum(w for _j, w in weights) or 1.0
            result.append([(j, w / total) for j, w in weights])
        return result

    xspans = spans(width, size)
    yspans = spans(height, size)

    # Horizontal pass, then vertical pass.
    middle = []
    for y in range(height):
        row = rows[y]
        middle.append([tuple(
            int(sum(row[j][c] * w for j, w in weights) + 0.5) for c in range(3))
            for weights in xspans])

    out = []
    for weights in yspans:
        out.append([tuple(
            int(sum(middle[j][x][c] * w for j, w in weights) + 0.5) for c in range(3))
            for x in range(size)])
    return out


def png_chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def write_png(path, pixels):
    raw = bytearray()
    for row in pixels:
        raw.append(0)  # filter: none
        for pixel in row:
            raw.extend((pixel[0], pixel[1], pixel[2], 255))

    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)
    data = b"\x89PNG\r\n\x1a\n"
    data += png_chunk(b"IHDR", header)
    data += png_chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    data += png_chunk(b"IEND", b"")
    Path(path).write_bytes(data)


def main():
    args = [a for a in sys.argv[1:]]
    if not args:
        raise SystemExit("usage: make_icon0.py <out.png> [source.png]")

    out = Path(args[0])
    source = Path(args[1]) if len(args) > 1 else DEFAULT_SOURCE

    if not source.exists():
        fail("no source icon at %s" % source)

    width, height, rows = read_png(source)
    pixels = resample(width, height, rows)

    out.parent.mkdir(parents=True, exist_ok=True)
    write_png(out, pixels)
    print("wrote %s (%d bytes) from %s (%dx%d)" % (out, out.stat().st_size, source, width, height))


if __name__ == "__main__":
    main()
