#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The power-on splash's logo (assets/logo/freque_icon.png, Freque Audio Labs) as a header: LOGO_W x LOGO_H pixels, a
rounded plate (the corners transparent, index 0), 15 colours (LOGO_PAL, RGB565, index 0 unused), run-length coded.

  gen_splash_logo.py OUT.h [--preview PNG]

The coding: one byte a run, colour index << 4 | (run - 1) (1..16 pixels); a longer run is several bytes. The pixels go
left to right, top to bottom. firmware/src/ui_draw.c draw_splash decodes it onto the screen.
"""
import argparse
from pathlib import Path

from PIL import Image, ImageFilter

SRC = Path(__file__).resolve().parents[1] / "assets" / "logo" / "freque_icon.png"
SIZE = 136          # the plate, px (the screen is 240 wide)
RADIUS = 16         # its corners, px
NCOL = 15           # colours besides the transparent corners


def plate_mask(size, radius, ss=4):
    """1 where the rounded square covers the pixel (the centre's coverage over half), 0 in the corners"""
    m = []
    for y in range(size):
        row = []
        for x in range(size):
            cov = 0
            for sy in range(ss):
                for sx in range(ss):
                    px, py = x + (sx + 0.5) / ss, y + (sy + 0.5) / ss
                    cx = min(max(px, radius), size - radius)
                    cy = min(max(py, radius), size - radius)
                    if (px - cx) ** 2 + (py - cy) ** 2 <= radius * radius:
                        cov += 1
            row.append(cov * 2 > ss * ss)
        m.append(row)
    return m


def palette(colors, k):
    """k colours by a k-means over the distinct colours (colors: {rgb: pixel count}), a rare colour weighted up (the eyes'
    cyan, the highlights: a plain median cut drops them). Pure Python, deterministic: the start is farthest-point,
    from the commonest colour"""
    items = sorted(colors.items())
    cells = {}
    for (r, g, b), n in items:
        cells[(r // 32, g // 32, b // 32)] = cells.get((r // 32, g // 32, b // 32), 0) + n
    px = [c for c, _ in items]
    w = [n / (cells[(c[0] // 32, c[1] // 32, c[2] // 32)] ** 0.5) for c, n in items]   # (the rarer the cell, the more each counts)

    def d2(p, q):
        return (p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2 + (p[2] - q[2]) ** 2

    top = max(range(len(items)), key=lambda i: (items[i][1], -i))
    cen = [px[top]]
    for _ in range(k - 1):
        far = max(range(len(px)), key=lambda i: (min(d2(px[i], c) for c in cen) * w[i], -i))
        cen.append(px[far])
    cen = [tuple(float(v) for v in c) for c in cen]
    for _ in range(30):
        sums = [[0.0, 0.0, 0.0, 0.0] for _ in cen]
        for i, p in enumerate(px):
            j = min(range(k), key=lambda j: (d2(p, cen[j]), j))
            sj = sums[j]
            sj[0] += p[0] * w[i]
            sj[1] += p[1] * w[i]
            sj[2] += p[2] * w[i]
            sj[3] += w[i]
        new = [(sj[0] / sj[3], sj[1] / sj[3], sj[2] / sj[3]) if sj[3] else c for sj, c in zip(sums, cen)]
        if new == cen:
            break
        cen = new
    return [tuple(int(round(v)) for v in c) for c in cen]


def build():
    img = Image.open(SRC).convert("RGB").filter(ImageFilter.MedianFilter(5))   # the paper's grain out before it is cut down
    img = img.resize((SIZE, SIZE), Image.LANCZOS)
    raw = img.tobytes()
    pix = [(raw[i], raw[i + 1], raw[i + 2]) for i in range(0, len(raw), 3)]
    count = {}
    for c in pix:
        count[c] = count.get(c, 0) + 1
    cols = palette(count, NCOL)
    near = {}
    for c in count:
        near[c] = min(range(NCOL), key=lambda j: ((c[0] - cols[j][0]) ** 2 + (c[1] - cols[j][1]) ** 2 +
                                                  (c[2] - cols[j][2]) ** 2, j))
    mask = plate_mask(SIZE, RADIUS)
    idx = [near[pix[y * SIZE + x]] + 1 if mask[y][x] else 0 for y in range(SIZE) for x in range(SIZE)]
    return cols, idx


def rle(idx):
    out, i = bytearray(), 0
    while i < len(idx):
        v, n = idx[i], 1
        while i + n < len(idx) and idx[i + n] == v:
            n += 1
        i += n
        while n:
            k = min(n, 16)
            out.append(v << 4 | (k - 1))
            n -= k
    return bytes(out)


def rgb565(c):
    return ((c[0] * 31 + 127) // 255) << 11 | ((c[1] * 63 + 127) // 255) << 5 | (c[2] * 31 + 127) // 255


def preview(cols, idx, path, bg=(12, 12, 12), scale=3):
    im = Image.new("RGB", (SIZE, SIZE), bg)
    px = im.load()
    for n, v in enumerate(idx):
        if v:
            c = rgb565(cols[v - 1])                                     # as the 565 shows it
            px[n % SIZE, n // SIZE] = ((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)
    im.resize((SIZE * scale, SIZE * scale), Image.NEAREST).save(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--preview")
    a = ap.parse_args()
    cols, idx = build()
    data = rle(idx)
    if a.preview:
        preview(cols, idx, a.preview)
    lines = ["/* generated by tools/gen_splash_logo.py from assets/logo/freque_icon.png: do not edit */",
             f"#define LOGO_W {SIZE}",
             f"#define LOGO_H {SIZE}",
             "/* RGB565, index 1..15 (0 = transparent, the plate's corners) */",
             "static const uint16_t LOGO_PAL[16] = {0x0000, " + ", ".join(f"0x{rgb565(c):04x}" for c in cols) + "};",
             f"/* run-length coded: colour << 4 | (run - 1), {len(data)} bytes */",
             "static const uint8_t LOGO_RLE[] = {"]
    for i in range(0, len(data), 16):
        lines.append("    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ",")
    lines.append("};")
    Path(a.out).write_text("\n".join(lines) + "\n")
    print(f"gen_splash_logo: {SIZE}x{SIZE}, {len(data)} bytes of runs, {len(set(idx))} indices used")


if __name__ == "__main__":
    main()
