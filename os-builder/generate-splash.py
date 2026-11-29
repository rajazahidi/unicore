#!/usr/bin/env python3
"""Generate lightweight branded UniCore OS Solar Eclipse Corona framebuffer boot splash (P6 PPM + fbsplash.ini).

Developed by Raja Zahidi bin Raja Abdullah <rajazahidi@aol.com>.
Uses Python standard library only so it runs inside Alpine 3.22 containers with zero extra deps.
"""

import math
import os
import sys

W, H = 640, 480

FONT = {
    "C": ["01111", "10000", "10000", "10000", "10000", "10000", "01111"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "I": ["01110", "00100", "00100", "00100", "00100", "00100", "01110"],
    "N": ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    "e": ["00000", "00000", "01110", "10001", "11111", "10000", "01110"],
    "i": ["00100", "00000", "01100", "00100", "00100", "00100", "01110"],
    "n": ["00000", "00000", "11110", "10001", "10001", "10001", "10001"],
    "o": ["00000", "00000", "01110", "10001", "10001", "10001", "01110"],
    "r": ["00000", "00000", "10110", "11001", "10000", "10000", "10000"],
    " ": ["00000", "00000", "00000", "00000", "00000", "00000", "00000"],
}


def draw_text(buf, text, cx, y0, scale, rgb):
    glyph_w = 5 * scale
    gap = 2 * scale
    total_w = len(text) * glyph_w + max(0, len(text) - 1) * gap
    x0 = cx - total_w // 2
    r, g, b = rgb
    for idx, ch in enumerate(text):
        rows = FONT.get(ch, FONT[" "])
        gx = x0 + idx * (glyph_w + gap)
        for ry, row in enumerate(rows):
            for rx, bit in enumerate(row):
                if bit != "1":
                    continue
                for dy in range(scale):
                    py = y0 + ry * scale + dy
                    if not (0 <= py < H):
                        continue
                    base = py * W * 3
                    for dx in range(scale):
                        px = gx + rx * scale + dx
                        if 0 <= px < W:
                            off = base + px * 3
                            buf[off] = r
                            buf[off + 1] = g
                            buf[off + 2] = b


def generate(out_ppm, out_ini):
    buf = bytearray(W * H * 3)
    cx, cy = W // 2, 184
    r_ring = 48.0
    r_disc = 45.2
    fx_star = cx + r_ring * 0.72
    fy_star = cy - r_ring * 0.69

    for y in range(H):
        row_off = y * W * 3
        for x in range(W):
            dx = x - cx
            dy = y - cy
            dist = math.hypot(dx, dy)
            r, g, b = 5.0, 8.0, 11.0

            if dist < 140.0:
                glow = (1.0 - dist / 140.0) ** 3
                ring_aura = math.exp(-((dist - r_ring) ** 2) / 180.0)
                r += 78.0 * glow + 120.0 * ring_aura
                g += 52.0 * glow + 78.0 * ring_aura
                b += 12.0 * glow + 14.0 * ring_aura

            if abs(dist - r_ring) <= 2.6:
                r, g, b = 251.0, 196.0, 56.0
            elif dist < r_disc:
                r, g, b = 5.0, 8.0, 11.0
                # Etched champagne-gold U inside totality
                hw = 13.0
                in_stem = (-12.0 <= dy <= 3.0) and (abs(abs(dx) - hw) <= 2.0)
                in_arc = (dy >= 3.0) and (abs(math.hypot(dx, dy - 3.0) - hw) <= 2.0)
                if in_stem or in_arc:
                    r, g, b = 252.0, 211.0, 92.0

            # 1-o'clock diamond star flare
            sx = x - fx_star
            sy = y - fy_star
            sd = math.hypot(sx, sy)
            if sd < 24.0:
                core = math.exp(-(sd * sd) / 18.0)
                ray_h = math.exp(-abs(sy) * 0.9) * math.exp(-abs(sx) * 0.14)
                ray_v = math.exp(-abs(sx) * 0.9) * math.exp(-abs(sy) * 0.14)
                star = min(1.2, core + (ray_h + ray_v) * 0.85)
                r = min(255.0, r + 255.0 * star)
                g = min(255.0, g + 244.0 * star)
                b = min(255.0, b + 195.0 * star)

            off = row_off + x * 3
            buf[off] = min(255, int(r))
            buf[off + 1] = min(255, int(g))
            buf[off + 2] = min(255, int(b))

    draw_text(buf, "UniCore OS", W // 2, 282, 4, (248, 250, 252))

    bx0, by0, bw, bh = 180, 356, 280, 10
    for y in range(by0 - 2, by0 + bh + 2):
        for x in range(bx0 - 2, bx0 + bw + 2):
            off = (y * W + x) * 3
            if y < by0 or y >= by0 + bh or x < bx0 or x >= bx0 + bw:
                buf[off : off + 3] = bytes((48, 38, 22))
            else:
                buf[off : off + 3] = bytes((24, 20, 14))

    os.makedirs(os.path.dirname(os.path.abspath(out_ppm)), exist_ok=True)
    with open(out_ppm, "wb") as f:
        f.write(f"P6\n{W} {H}\n255\n".encode("ascii"))
        f.write(buf)

    with open(out_ini, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            f"BAR_WIDTH={bw}\n"
            f"BAR_HEIGHT={bh}\n"
            f"BAR_LEFT={bx0}\n"
            f"BAR_TOP={by0}\n"
            "BAR_R=251\n"
            "BAR_G=191\n"
            "BAR_B=36\n"
        )


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.stderr.write("Usage: generate-splash.py <out.ppm> <out.ini>\n")
        sys.exit(2)
    generate(sys.argv[1], sys.argv[2])
