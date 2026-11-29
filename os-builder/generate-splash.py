#!/usr/bin/env python3
"""Generate lightweight branded Unicore OS Imperial Leaf framebuffer boot splash (P6 PPM + fbsplash.ini).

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
    cx, cy = W // 2, 186
    scale = 48.0
    vein_ys = (-0.30, 0.04, 0.36)
    vein_max_u = (0.26, 0.42, 0.38)

    for y in range(H):
        row_off = y * W * 3
        for x in range(W):
            dx = x - cx
            dy = y - cy
            dist = math.hypot(dx, dy)
            r, g, b = 5, 8, 11
            if dist < 135.0:
                glow = (1.0 - dist / 135.0) ** 3
                r = min(255, int(r + 36 * glow))
                g = min(255, int(g + 64 * glow))
                b = min(255, int(b + 38 * glow))

            u = dx / scale
            v = dy / scale
            # Stem below leaf base
            if 0.58 <= v <= 0.94 and abs(dx) <= 2.2:
                r, g, b = 242, 188, 54
            # Imperial leaf blade
            elif -0.88 <= v <= 0.68:
                t = (v + 0.88) / 1.56
                half_w = 0.68 * (math.sin(t * math.pi) ** 0.78) * (0.62 + 0.56 * (t ** 0.45) * (1.12 - 0.30 * t))
                if abs(u) <= half_w:
                    is_right = u >= 0.0
                    shade = (0.76 - 0.24 * t) if is_right else (1.06 - 0.32 * t)
                    r = min(255, int((8 if is_right else 18) * shade))
                    g = min(255, int((132 if is_right else 192) * shade))
                    b = min(255, int((88 if is_right else 128) * shade))
                    # 24k Gold spine & lateral veins
                    in_vein = abs(u) < (0.015 + 0.022 * t)
                    if not in_vein and abs(u) >= 0.01:
                        for vy, vmax in zip(vein_ys, vein_max_u):
                            if abs(u) <= vmax and abs(v - (vy - abs(u) * 0.78)) < 0.026:
                                in_vein = True
                                break
                    if in_vein or (half_w - abs(u)) < 0.045:
                        r, g, b = 248, 200, 62

            off = row_off + x * 3
            buf[off] = r
            buf[off + 1] = g
            buf[off + 2] = b

    draw_text(buf, "UNICORE OS", W // 2, 282, 4, (248, 250, 252))

    bx0, by0, bw, bh = 180, 356, 280, 10
    for y in range(by0 - 2, by0 + bh + 2):
        for x in range(bx0 - 2, bx0 + bw + 2):
            off = (y * W + x) * 3
            if y < by0 or y >= by0 + bh or x < bx0 or x >= bx0 + bw:
                buf[off : off + 3] = bytes((28, 48, 40))
            else:
                buf[off : off + 3] = bytes((14, 24, 22))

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
            "BAR_R=16\n"
            "BAR_G=185\n"
            "BAR_B=129\n"
        )


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.stderr.write("Usage: generate-splash.py <out.ppm> <out.ini>\n")
        sys.exit(2)
    generate(sys.argv[1], sys.argv[2])
