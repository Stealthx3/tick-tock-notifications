#!/usr/bin/env python3
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Reads a link in an expanded pill's body from a surface snapshot.

Usage: linkcheck.py <snapshot.png> <x,y,w,h of the body>

Prints key=value pairs:
- link:      the link's color as drawn (the commonest strongly colored pixel)
- pill:      the pill behind the text (the commonest pixel)
- text:      the body's plain text (the commonest light, grey pixel)
- contrast:  WCAG contrast of link against pill, the lower of the pill laid
             over a black and over a white desktop (the pill is not opaque)
- vstext:    WCAG contrast of link against text
- underline: the longest row of link-colored pixels, in pixels

No third-party modules (the PNG is decoded by edgecheck.py).
"""
import os
import sys
from collections import Counter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from edgecheck import read_png  # noqa: E402


def lin(v):
    v /= 255
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def luminance(c):
    return 0.2126 * lin(c[0]) + 0.7152 * lin(c[1]) + 0.0722 * lin(c[2])


def contrast(a, b):
    la, lb = luminance(a), luminance(b)
    return (max(la, lb) + 0.05) / (min(la, lb) + 0.05)


def over(c, backdrop):
    a = c[3] / 255
    return tuple(c[i] * a + backdrop[i] * (1 - a) for i in range(3))


def hexof(c):
    return "#%02x%02x%02x" % tuple(int(round(v)) for v in c[:3])


def main():
    path, rect = sys.argv[1], sys.argv[2]
    bx, by, bw, bh = (int(round(float(v))) for v in rect.split(","))
    w, h, px = read_png(path)
    rows = [[px(x, y) for x in range(max(0, bx), min(w, bx + bw))] for y in range(max(0, by), min(h, by + bh))]
    pixels = [c for row in rows for c in row if c[3] >= 200]
    if not pixels:
        print("link=none")
        return
    pill = Counter(pixels).most_common(1)[0][0]

    def saturated(c):
        return max(c[:3]) - min(c[:3]) >= 80

    colored = Counter(c for c in pixels if saturated(c))
    greys = Counter(c for c in pixels if not saturated(c) and sum(c[:3]) > 550)
    if not colored:
        print("link=none pill=%s" % hexof(pill))
        return
    link = colored.most_common(1)[0][0]
    text = greys.most_common(1)[0][0] if greys else pill

    def near(c):
        return c[3] >= 200 and sum(abs(c[i] - link[i]) for i in range(3)) <= 60

    underline = 0
    for row in rows:
        run = 0
        for c in row:
            run = run + 1 if near(c) else 0
            underline = max(underline, run)
    worst = min(contrast(over(link, bd), over(pill, bd)) for bd in ((0, 0, 0), (255, 255, 255)))
    print("link=%s pill=%s text=%s contrast=%.2f vstext=%.2f underline=%d"
          % (hexof(link), hexof(pill), hexof(text), worst, contrast(over(link, (0, 0, 0)), over(text, (0, 0, 0))), underline))


if __name__ == "__main__":
    main()
