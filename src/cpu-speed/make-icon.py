#!/usr/bin/env python3
"""make-icon.py -- the CPU Speed control panel's own icon (the About window's since 0.1d2; the Finder icon before it),
drawn here and written as Rez data. Written 2026-12-19 (run 47).

The icon is the panel in small: a black screen with a dark green grid and a bright green load line that rises and
falls (a Task Manager graph), and under it the speed bar, blue where the load would run the processor at full speed
and orange where Automatic would halve it. Every color is in the Mac's standard 8-bit palette (Keyboard Light's
make-icons.py builds it the same way), so 'icl8' and 'ics8' reproduce it exactly; 'ICN#' and 'ics#' are drawn
separately in black and white (a white screen, a black line, the bar solid where full and grey where half), since a
black screen would hide the line at one bit.

    python3 -I make-icon.py                  writes cpuspeed_about_icon.r (committed; the build reads it)
    python3 -I make-icon.py --png out.png    also a preview: the four icons at 4x, color and 1-bit, large and small

Since 0.1d2 this family is the About window's icon, at ID 128 (cpuspeed_app.c plots it with PlotIconID). The
Finder icon is a hand-drawn family (cpuspeed_icon.r, made by scripts/custom-icon-to-r.py from a file that wears it).
"""
import argparse
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))

BLACK, WHITE = (0x00, 0x00, 0x00), (0xFF, 0xFF, 0xFF)
GRID, FILL, LINE = (0x00, 0x55, 0x00), (0x00, 0x33, 0x00), (0x33, 0xFF, 0x33)
FULL, HALF = (0x33, 0x99, 0xFF), (0xFF, 0x99, 0x00)

# The load across the screen, one value a column (0..1): idle, a burst of work, idle, a shorter burst, idle.
LOAD32 = [0.08, 0.10, 0.06, 0.12, 0.08, 0.30, 0.75, 0.92, 0.96, 0.88, 0.93, 0.97, 0.90, 0.62, 0.25, 0.12,
          0.08, 0.10, 0.07, 0.14, 0.55, 0.85, 0.90, 0.80, 0.40, 0.15, 0.09, 0.07]
LOAD16 = [0.08, 0.10, 0.40, 0.92, 0.95, 0.90, 0.55, 0.12, 0.08, 0.60, 0.88, 0.35, 0.10, 0.08]


def mac_palette():
    """The standard 8-bit system palette ('clut' 8), as Keyboard Light's make-icons.py builds it."""
    steps = (0xFF, 0xCC, 0x99, 0x66, 0x33, 0x00)
    pal = [(r, g, b) for r in steps for g in steps for b in steps][:215]
    ramp = (0xEE, 0xDD, 0xBB, 0xAA, 0x88, 0x77, 0x55, 0x44, 0x22, 0x11)
    pal += [(v, 0, 0) for v in ramp] + [(0, v, 0) for v in ramp] + [(0, 0, v) for v in ramp]
    pal += [(v, v, v) for v in ramp] + [(0, 0, 0)]
    assert len(pal) == 256
    return pal


def policy_full(load):
    """Which columns Automatic would run at full speed: DynamicPowerStep's rule on a window of the last few columns
    (the icon's own small version of the panel's policy; only the look matters here)."""
    out, hist = [], []
    for v in load:
        hist = (hist + [v])[-3:]
        out.append(sum(hist) / len(hist) >= 0.5)
    return out


def draw(size, color):
    """{(x, y): colour} for a 32 x 32 (size 32) or 16 x 16 (size 16) icon; colour False = the 1-bit drawing."""
    px = {}
    if size == 32:
        sx0, sx1, sy0, sy1 = 1, 30, 2, 22          # the screen's outline
        bx0, bx1, by0, by1 = 1, 30, 24, 29         # the bar's outline
        load, grid_y, grid_x = LOAD32, (7, 12, 17), (8, 15, 22)
    else:
        sx0, sx1, sy0, sy1 = 0, 15, 1, 11
        bx0, bx1, by0, by1 = 0, 15, 12, 15
        load, grid_y, grid_x = LOAD16, (6,), (5, 10)
    # the screen: outline and inside
    for x in range(sx0, sx1 + 1):
        for y in range(sy0, sy1 + 1):
            edge = x in (sx0, sx1) or y in (sy0, sy1)
            px[(x, y)] = BLACK if edge else (BLACK if color else WHITE)
    if color:
        for x in range(sx0 + 1, sx1):
            px[(x, sy0 + 1)] = BLACK
        for y in grid_y:
            for x in range(sx0 + 1, sx1):
                px[(x, y)] = GRID
        for x in grid_x:
            for y in range(sy0 + 1, sy1):
                px[(x, y)] = GRID
    else:
        for y in grid_y:                            # a dotted grid at one bit
            for x in range(sx0 + 2, sx1, 2):
                px[(x, y)] = BLACK
    # the load line, joined column to column, with the area under it filled (colour only)
    top, bottom = sy0 + 2, sy1 - 1
    ys = [round(bottom - v * (bottom - top)) for v in load]
    xs = list(range(sx0 + 1, sx0 + 1 + len(load)))
    assert xs[-1] == sx1 - 1, (xs[-1], sx1)
    if color:
        for x, y in zip(xs, ys):
            for yy in range(y + 1, bottom + 1):
                px[(x, yy)] = FILL
    for i, (x, y) in enumerate(zip(xs, ys)):
        lo, hi = (y, y) if i == 0 else (min(y, ys[i - 1]), max(y, ys[i - 1]))
        for yy in range(lo, hi + 1):                # vertical joins keep the line unbroken
            px[(x, yy)] = LINE if color else BLACK
        if i and abs(y - ys[i - 1]) > 1:            # the step belongs half to each column
            mid = (y + ys[i - 1]) // 2
            for yy in range(min(mid, ys[i - 1]), max(mid, ys[i - 1]) + 1):
                px[(xs[i - 1], yy)] = LINE if color else BLACK
    # the speed bar
    full = policy_full(load)
    for x in range(bx0, bx1 + 1):
        for y in range(by0, by1 + 1):
            if x in (bx0, bx1) or y in (by0, by1):
                px[(x, y)] = BLACK
    for i, x in enumerate(xs):
        for y in range(by0 + 1, by1):
            if color:
                px[(x, y)] = FULL if full[i] else HALF
            else:
                px[(x, y)] = BLACK if full[i] or (x + y) % 2 == 0 else WHITE
    return px


def icl(px, size, pal):
    idx = {c: i for i, c in enumerate(pal)}
    out = bytearray()
    for y in range(size):
        for x in range(size):
            c = px.get((x, y))
            if c is not None and c not in idx:
                sys.exit('a colour outside the standard palette: %r' % (c,))
            out.append(0 if c is None else idx[c])          # 0 = white; the mask hides it
    return bytes(out)


def bits(px, size):
    """The 1-bit icon (black pixels) then its mask (every pixel drawn): ICN# 128 + 128, ics# 32 + 32."""
    row = size // 8
    icon, mask = bytearray(row * size), bytearray(row * size)
    for (x, y), c in px.items():
        mask[y * row + x // 8] |= 0x80 >> (x % 8)
        if c == BLACK:
            icon[y * row + x // 8] |= 0x80 >> (x % 8)
    return bytes(icon + mask)


def rez(rtype, data):
    lines = ["data '%s' (128) {" % rtype]
    for i in range(0, len(data), 16):
        chunk = data[i:i + 16].hex().upper()
        lines.append('\t$"%s"' % ' '.join(chunk[k:k + 4] for k in range(0, len(chunk), 4)))
    lines.append("};")
    return "\n".join(lines)


def png(path, images, scale=4):
    """The icons side by side at scale x (white behind)."""
    w = sum(s for s, _ in images) * scale + (len(images) + 1) * 8
    h = 32 * scale + 16
    rows = [[WHITE] * w for _ in range(h)]
    x0 = 8
    for size, px in images:
        for (x, y), c in px.items():
            for dy in range(scale):
                for dx in range(scale):
                    rows[8 + y * scale + dy][x0 + x * scale + dx] = c
        x0 += size * scale + 8
    raw = b"".join(b"\x00" + bytes(v for p in r for v in p) for r in rows)

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--png', help='also write a preview PNG here')
    a = ap.parse_args()
    pal = mac_palette()
    big_c, big_b, small_c, small_b = draw(32, True), draw(32, False), draw(16, True), draw(16, False)
    text = ["/*",
            " *  cpuspeed_about_icon.r -- the CPU Speed control panel's About window icon, GENERATED by make-icon.py.",
            " *  Do not hand-edit: change make-icon.py and run it again.",
            " *",
            " *  ID 128: cpuspeed_app.c draws it with PlotIconID. The Finder icon is another one (cpuspeed_icon.r).",
            " */",
            "",
            rez('ICN#', bits(big_b, 32)), "",
            rez('icl8', icl(big_c, 32, pal)), "",
            rez('ics#', bits(small_b, 16)), "",
            rez('ics8', icl(small_c, 16, pal)), ""]
    out = os.path.join(HERE, 'cpuspeed_about_icon.r')
    tmp = out + '.tmp'
    with open(tmp, 'w', encoding='utf-8') as f:
        f.write("\n".join(text))
    os.replace(tmp, out)
    print('wrote', out)
    if a.png:
        png(a.png, [(32, big_c), (32, big_b), (16, small_c), (16, small_b)])
        print('wrote', a.png)


if __name__ == '__main__':
    main()
