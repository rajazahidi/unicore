#!/usr/bin/env python3
"""Generate lightweight branded Fragaria OS framebuffer boot splash (P6 PPM + fbsplash.ini).

Developed by Raja Zahidi bin Raja Abdullah <rajazahidi@aol.com>.
Uses Python standard library only so it runs inside Alpine 3.22 containers with zero extra deps.
"""

import math
import os
import sys

W, H = 640, 480

FONT = {
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    "F": ["11111", "10000", "10000", "11110", "10000", "10000", "10000"],
    "G": ["01110", "10001", "10000", "10111", "10001", "10001", "01110"],
    "I": ["01110", "00100", "00100", "00100", "00100", "00100", "01110"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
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
    cx, cy = W // 2, 196
    scale = 44.0
    crown_y = cy - 0.66 * scale
    seeds = [
        (-0.40, -0.20), (0.0, -0.16), (0.40, -0.20),
        (-0.28, 0.16), (0.0, 0.20), (0.28, 0.16),
        (-0.14, 0.50), (0.14, 0.50), (0.0, 0.72),
    ]
    for y in range(H):
        row_off = y * W * 3
        for x in range(W):
            dx = x - cx
            dy = y - cy
            dist = math.hypot(dx, dy)
            r, g, b = 6, 4, 10
            if dist < 135.0:
                glow = (1.0 - dist / 135.0) ** 3
                r = min(255, int(r + 74 * glow))
                g = min(255, int(g + 12 * glow))
                b = min(255, int(b + 34 * glow))
            u = dx / scale
            v = dy / scale
            if -0.74 <= v <= 0.94:
                t = (v + 0.74) / 1.68
                half_w = 0.86 * (math.sin(t * math.pi) ** 0.68) * (1.26 - 0.50 * t)
                if abs(u) <= half_w:
                    light = max(0.35, min(1.15, 0.88 - 0.35 * u - 0.32 * v))
                    r = min(255, int(232 * light))
                    g = min(255, int(34 * light))
                    b = min(255, int(82 * light))
                    for su, sv in seeds:
                        if math.hypot((u - su) * 1.4, (v - sv) * 0.95) < 0.068:
                            r, g, b = 253, 224, 114
                            break
            # Simple emerald crown at top of strawberry
            if crown_y - 16 <= y <= crown_y + 12 and abs(dx) <= 28:
                ldx = abs(dx) / 28.0
                if (y - crown_y) <= 10.0 * (1.0 - ldx) and (crown_y - y) <= 12.0 * (1.0 - 0.5 * ldx):
                    r, g, b = 24, 196, 128
            off = row_off + x * 3
            buf[off] = r
            buf[off + 1] = g
            buf[off + 2] = b

    draw_text(buf, "FRAGARIA OS", W // 2, 282, 4, (248, 250, 252))

    bx0, by0, bw, bh = 180, 356, 280, 10
    for y in range(by0 - 2, by0 + bh + 2):
        for x in range(bx0 - 2, bx0 + bw + 2):
            off = (y * W + x) * 3
            if y < by0 or y >= by0 + bh or x < bx0 or x >= bx0 + bw:
                buf[off : off + 3] = bytes((58, 38, 68))
            else:
                buf[off : off + 3] = bytes((24, 16, 32))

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
            "BAR_R=244\n"
            "BAR_G=63\n"
            "BAR_B=94\n"
        )


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.stderr.write("Usage: generate-splash.py <out.ppm> <out.ini>\n")
        sys.exit(2)
    generate(sys.argv[1], sys.argv[2])
