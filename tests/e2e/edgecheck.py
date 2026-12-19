#!/usr/bin/env python3
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Counts anti-aliased edge pixels around a bead in a surface snapshot.

Usage: edgecheck.py <snapshot.png> <x,y,w,h of the bead> <ring|arc|glass|ink>

- ring:  pixels on the bead's outer circle with partial alpha (the dark ring's
         edge against the transparent surface).
- arc:   pixels in the amber arc's band that blend amber with the dark ring
         under it: an anti-aliased curve has many, an aliased one next to none.
- glass: pixels on the disc's circle, below the centre, that blend the fill
         with the dark ring (the glass fill's curved edge).
- ink:   white pixels in the rectangle, which is the icon's here: a line icon
         on the app's color (rule 6.1).

Prints the count. No third-party modules: the PNG is decoded here
(8-bit RGBA or RGB, not interlaced, as QImage::save writes it).
"""
import math
import struct
import sys
import zlib


def read_png(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit("not a PNG")
    pos, idat, w, h, ctype = 8, b"", 0, 0, 0
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or ctype not in (2, 6) or interlace:
                raise SystemExit("unsupported PNG")
        elif kind == b"IDAT":
            idat += body
        elif kind == b"IEND":
            break
    bpp = 4 if ctype == 6 else 3
    raw = zlib.decompress(idat)
    stride = w * bpp
    rows, prev, i = [], bytearray(stride), 0
    for _ in range(h):
        ftype = raw[i]
        line = bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if ftype == 1:
                line[x] = (line[x] + a) & 255
            elif ftype == 2:
                line[x] = (line[x] + b) & 255
            elif ftype == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif ftype == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(line))
        prev = line

    def px(x, y):
        o = x * bpp
        r = rows[y]
        return (r[o], r[o + 1], r[o + 2], r[o + 3] if bpp == 4 else 255)

    return w, h, px


def on_segment(c, a, b, residual=22):
    """True when c is a blend of a and b: between them (not either), on the line."""
    ab = [b[i] - a[i] for i in range(3)]
    n = sum(v * v for v in ab)
    if n < 60 * 60:
        return False
    t = sum((c[i] - a[i]) * ab[i] for i in range(3)) / n
    if not 0.15 < t < 0.85:
        return False
    return math.sqrt(sum((c[i] - (a[i] + t * ab[i])) ** 2 for i in range(3))) < residual


def dark_of(pixels):
    darks = sorted((c for c in pixels if sum(c) < 150), key=sum)
    return darks[len(darks) // 2] if darks else (12, 14, 20)


def main():
    path, rect, mode = sys.argv[1], sys.argv[2], sys.argv[3]
    bx, by, bw, bh = (float(v) for v in rect.split(","))
    w, h, px = read_png(path)
    cx, cy, r = bx + bw / 2, by + bh / 2, bw / 2
    count = 0
    if mode == "ring":
        for y in range(int(by) - 2, int(by + bh) + 3):
            for x in range(int(bx) - 2, int(bx + bw) + 3):
                if 0 <= x < w and 0 <= y < h and abs(math.hypot(x + 0.5 - cx, y + 0.5 - cy) - r) < 1.5:
                    if 0 < px(x, y)[3] < 250:
                        count += 1
    elif mode in ("arc", "glass"):
        disc = round(bw * 60 / 74) / 2
        if mode == "arc":
            mid = (r + disc) / 2
            band, below_only = (mid - bw * 0.06 - 1.5, mid + bw * 0.06 + 1.5), False
        else:
            band, below_only = (disc - 1.5, disc + 1.5), True
        pixels = []
        for y in range(int(by), int(by + bh) + 1):
            for x in range(int(bx), int(bx + bw) + 1):
                if not (0 <= x < w and 0 <= y < h) or (below_only and y < cy + disc * 0.3):
                    continue
                c = px(x, y)
                if c[3] >= 250 and band[0] <= math.hypot(x + 0.5 - cx, y + 0.5 - cy) <= band[1]:
                    pixels.append(c[:3])
        dark = dark_of(pixels)
        if mode == "arc":
            light = (0xf2, 0xa5, 0x16)
        else:
            # The fill: the disc's colour straight below the centre.
            light = px(int(cx), int(cy + disc * 0.7))[:3]
        count = sum(1 for c in pixels if on_segment(c, dark, light))
    elif mode == "ink":
        for y in range(int(by), int(by + bh)):
            for x in range(int(bx), int(bx + bw)):
                if 0 <= x < w and 0 <= y < h and min(px(x, y)[:3]) >= 235:
                    count += 1
    print(count)


if __name__ == "__main__":
    main()
