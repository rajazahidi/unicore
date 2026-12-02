#!/usr/bin/env python3
"""Generate UniCore OS v4.2.0 Desktop Environment & 15 High-Art HD Wallpapers.

Pure Python 3 standard library only (runs cleanly inside Alpine 3.22 build containers).
Generates into <rootfs>:
  - 15 crisp 1280x800 HD PNG wallpapers (/usr/share/unicore/wallpaper*.png)
  - 10 Openbox / labwc window decoration themes (/usr/share/themes/UniCore-<Name>/openbox-3/themerc)
  - 10 Waybar CSS stylesheets (/usr/share/unicore/themes/waybar-<id>.css)
  - 10 Fuzzel launcher configs (/usr/share/unicore/themes/fuzzel-<id>.ini)
  - 10 Foot terminal color schemes (/usr/share/unicore/themes/foot-<id>.ini)
  - 10 Mako notification themes (/usr/share/unicore/themes/mako-<id>.conf)
"""

import math
import os
import struct
import sys
import zlib

W, H = 1280, 800

THEMES = [
    {
        "id": "midnight",
        "ob_name": "UniCore-Midnight",
        "mode": "dark",
        "radius": 14,
        "btn_radius": 8,
        "win_radius": 10,
        "bar_bg": "rgba(15, 23, 42, 0.94)",
        "bar_border": "rgba(56, 189, 248, 0.35)",
        "fg": "#f8fafc",
        "fg_muted": "#cbd5e1",
        "surface": "#1e293b",
        "surface_hover": "#334155",
        "border": "#334155",
        "accent": "#0284c7",
        "accent_dark": "#0369a1",
        "accent_bright": "#38bdf8",
        "active_bg": "#1e3a5f",
        "ai_bg": "#4f46e5",
        "ai_hover": "#4338ca",
        "power_bg": "#991b1b",
        "power_hover": "#b91c1c",
        "title_active": "#0f172a",
        "title_inactive": "#1e293b",
        "close_fg": "#f87171",
        "term_bg": "0f172a",
        "term_fg": "f8fafc",
        "wallpaper": "wallpaper.png",
    },
    {
        "id": "daylight",
        "ob_name": "UniCore-Daylight",
        "mode": "light",
        "radius": 14,
        "btn_radius": 8,
        "win_radius": 10,
        "bar_bg": "#f1f5f9",
        "bar_border": "rgba(148, 163, 184, 0.55)",
        "fg": "#0f172a",
        "fg_muted": "#334155",
        "surface": "#ffffff",
        "surface_hover": "#e2e8f0",
        "border": "#cbd5e1",
        "accent": "#0284c7",
        "accent_dark": "#0369a1",
        "accent_bright": "#0284c7",
        "active_bg": "#dbeafe",
        "ai_bg": "#4f46e5",
        "ai_hover": "#4338ca",
        "power_bg": "#dc2626",
        "power_hover": "#b91c1c",
        "title_active": "#f8fafc",
        "title_inactive": "#e2e8f0",
        "close_fg": "#dc2626",
        "term_bg": "f8fafc",
        "term_fg": "0f172a",
        "wallpaper": "wallpaper-light.png",
    },
    {
        "id": "aurora",
        "ob_name": "UniCore-Aurora",
        "mode": "dark",
        "radius": 14,
        "btn_radius": 8,
        "win_radius": 10,
        "bar_bg": "rgba(19, 17, 38, 0.94)",
        "bar_border": "rgba(165, 180, 252, 0.40)",
        "fg": "#f5f3ff",
        "fg_muted": "#c4b5fd",
        "surface": "#231f42",
        "surface_hover": "#312c5c",
        "border": "#3b3570",
        "accent": "#6366f1",
        "accent_dark": "#4f46e5",
        "accent_bright": "#a5b4fc",
        "active_bg": "#312e81",
        "ai_bg": "#7c3aed",
        "ai_hover": "#6d28d9",
        "power_bg": "#9f1239",
        "power_hover": "#be123c",
        "title_active": "#131126",
        "title_inactive": "#231f42",
        "close_fg": "#fb7185",
        "term_bg": "131126",
        "term_fg": "f5f3ff",
        "wallpaper": "wallpaper-aurora.png",
    },
    {
        "id": "nordic",
        "ob_name": "UniCore-Nordic",
        "mode": "dark",
        "radius": 14,
        "btn_radius": 9,
        "win_radius": 12,
        "bar_bg": "rgba(46, 52, 64, 0.94)",
        "bar_border": "rgba(136, 192, 208, 0.45)",
        "fg": "#eceff4",
        "fg_muted": "#d8dee9",
        "surface": "#3b4252",
        "surface_hover": "#434c5e",
        "border": "#4c566a",
        "accent": "#5e81ac",
        "accent_dark": "#4c6a8f",
        "accent_bright": "#88c0d0",
        "active_bg": "#434c5e",
        "ai_bg": "#5e81ac",
        "ai_hover": "#81a1c1",
        "power_bg": "#bf616a",
        "power_hover": "#a54e56",
        "title_active": "#2e3440",
        "title_inactive": "#3b4252",
        "close_fg": "#bf616a",
        "term_bg": "2e3440",
        "term_fg": "eceff4",
        "wallpaper": "wallpaper-nordic.png",
    },
    {
        "id": "dracula",
        "ob_name": "UniCore-Dracula",
        "mode": "dark",
        "radius": 14,
        "btn_radius": 8,
        "win_radius": 10,
        "bar_bg": "rgba(40, 42, 54, 0.95)",
        "bar_border": "rgba(189, 147, 249, 0.45)",
        "fg": "#f8f8f2",
        "fg_muted": "#bd93f9",
        "surface": "#343746",
        "surface_hover": "#44475a",
        "border": "#44475a",
        "accent": "#9580ff",
        "accent_dark": "#7c65e0",
        "accent_bright": "#ff79c6",
        "active_bg": "#44475a",
        "ai_bg": "#bd93f9",
        "ai_hover": "#a87ef0",
        "power_bg": "#ff5555",
        "power_hover": "#e04444",
        "title_active": "#282a36",
        "title_inactive": "#343746",
        "close_fg": "#ff5555",
        "term_bg": "282a36",
        "term_fg": "f8f8f2",
        "wallpaper": "wallpaper-dracula.png",
    },
    {
        "id": "emerald",
        "ob_name": "UniCore-Emerald",
        "mode": "dark",
        "radius": 14,
        "btn_radius": 8,
        "win_radius": 10,
        "bar_bg": "rgba(11, 31, 26, 0.94)",
        "bar_border": "rgba(52, 211, 153, 0.42)",
        "fg": "#ecfdf5",
        "fg_muted": "#a7f3d0",
        "surface": "#132e26",
        "surface_hover": "#1b4338",
        "border": "#1f4f42",
        "accent": "#059669",
        "accent_dark": "#047857",
        "accent_bright": "#34d399",
        "active_bg": "#064e3b",
        "ai_bg": "#0d9488",
        "ai_hover": "#0f766e",
        "power_bg": "#991b1b",
        "power_hover": "#b91c1c",
        "title_active": "#0b1f1a",
        "title_inactive": "#132e26",
        "close_fg": "#f87171",
        "term_bg": "0b1f1a",
        "term_fg": "ecfdf5",
        "wallpaper": "wallpaper-emerald.png",
    },
    {
        "id": "sunset",
        "ob_name": "UniCore-Sunset",
        "mode": "dark",
        "radius": 10,
        "btn_radius": 7,
        "win_radius": 8,
        "bar_bg": "rgba(28, 20, 16, 0.95)",
        "bar_border": "rgba(251, 191, 36, 0.42)",
        "fg": "#fffbeb",
        "fg_muted": "#fde68a",
        "surface": "#2c1f18",
        "surface_hover": "#3f2c22",
        "border": "#523a2d",
        "accent": "#d97706",
        "accent_dark": "#b45309",
        "accent_bright": "#fbbf24",
        "active_bg": "#78350f",
        "ai_bg": "#ea580c",
        "ai_hover": "#c2410c",
        "power_bg": "#991b1b",
        "power_hover": "#b91c1c",
        "title_active": "#1c1410",
        "title_inactive": "#2c1f18",
        "close_fg": "#fb923c",
        "term_bg": "1c1410",
        "term_fg": "fffbeb",
        "wallpaper": "wallpaper-sunset.png",
    },
    {
        "id": "sakura",
        "ob_name": "UniCore-Sakura",
        "mode": "light",
        "radius": 16,
        "btn_radius": 10,
        "win_radius": 12,
        "bar_bg": "rgba(255, 245, 247, 0.96)",
        "bar_border": "rgba(244, 63, 94, 0.35)",
        "fg": "#3f1722",
        "fg_muted": "#881337",
        "surface": "#ffffff",
        "surface_hover": "#ffe4e6",
        "border": "#fecdd3",
        "accent": "#e11d48",
        "accent_dark": "#be123c",
        "accent_bright": "#f43f5e",
        "active_bg": "#ffe4e6",
        "ai_bg": "#db2777",
        "ai_hover": "#be185d",
        "power_bg": "#be123c",
        "power_hover": "#9f1239",
        "title_active": "#fff5f7",
        "title_inactive": "#ffe4e6",
        "close_fg": "#e11d48",
        "term_bg": "fff5f7",
        "term_fg": "3f1722",
        "wallpaper": "wallpaper-sakura.png",
    },
    {
        "id": "cyberpunk",
        "ob_name": "UniCore-Cyberpunk",
        "mode": "dark",
        "radius": 8,
        "btn_radius": 5,
        "win_radius": 6,
        "bar_bg": "rgba(9, 8, 20, 0.96)",
        "bar_border": "rgba(236, 72, 153, 0.65)",
        "fg": "#f0fdfa",
        "fg_muted": "#67e8f9",
        "surface": "#16122b",
        "surface_hover": "#251e47",
        "border": "#3b2c6b",
        "accent": "#ec4899",
        "accent_dark": "#db2777",
        "accent_bright": "#22d3ee",
        "active_bg": "#3b1348",
        "ai_bg": "#06b6d4",
        "ai_hover": "#0891b2",
        "power_bg": "#be123c",
        "power_hover": "#e11d48",
        "title_active": "#090814",
        "title_inactive": "#16122b",
        "close_fg": "#f43f5e",
        "term_bg": "090814",
        "term_fg": "f0fdfa",
        "wallpaper": "wallpaper-cyberpunk.png",
    },
    {
        "id": "classic98",
        "ob_name": "UniCore-Classic98",
        "mode": "light",
        "radius": 0,
        "btn_radius": 2,
        "win_radius": 0,
        "bar_bg": "#c0c0c0",
        "bar_border": "#808080",
        "fg": "#000000",
        "fg_muted": "#202020",
        "surface": "#dfdfdf",
        "surface_hover": "#d4d0c8",
        "border": "#808080",
        "accent": "#000080",
        "accent_dark": "#00005c",
        "accent_bright": "#1084d0",
        "active_bg": "#ffffff",
        "ai_bg": "#008080",
        "ai_hover": "#006666",
        "power_bg": "#800000",
        "power_hover": "#a00000",
        "title_active": "#000080",
        "title_inactive": "#808080",
        "close_fg": "#ffffff",
        "term_bg": "000000",
        "term_fg": "c0c0c0",
        "wallpaper": "wallpaper-classic98.png",
    },
]

WALLPAPERS = [
    ("solar-eclipse", "wallpaper.png"),
    ("daylight-silk", "wallpaper-light.png"),
    ("aurora", "wallpaper-aurora.png"),
    ("nordic", "wallpaper-nordic.png"),
    ("dracula", "wallpaper-dracula.png"),
    ("emerald", "wallpaper-emerald.png"),
    ("sunset", "wallpaper-sunset.png"),
    ("sakura", "wallpaper-sakura.png"),
    ("cyberpunk", "wallpaper-cyberpunk.png"),
    ("classic98", "wallpaper-classic98.png"),
    ("dunes", "wallpaper-dunes.png"),
    ("ocean", "wallpaper-ocean.png"),
    ("crimson", "wallpaper-crimson.png"),
    ("prism", "wallpaper-prism.png"),
    ("alpine", "wallpaper-alpine.png"),
]


def _png_chunk(tag: bytes, data: bytes) -> bytes:
    crc = zlib.crc32(tag + data) & 0xFFFFFFFF
    return struct.pack("!I", len(data)) + tag + data + struct.pack("!I", crc)


def write_png_rgb(path: str, width: int, height: int, buf: bytearray) -> None:
    stride = width * 3
    raw = bytearray((stride + 1) * height)
    dst_step = stride + 1
    for y in range(height):
        src_off = y * stride
        dst_off = y * dst_step + 1
        raw[dst_off : dst_off + stride] = buf[src_off : src_off + stride]
    ihdr = struct.pack("!IIBBBBB", width, height, 8, 2, 0, 0, 0)
    comp = zlib.compress(bytes(raw), level=6)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(_png_chunk(b"IHDR", ihdr))
        f.write(_png_chunk(b"IDAT", comp))
        f.write(_png_chunk(b"IEND", b""))


def _lerp(a: float, b: float, t: float) -> int:
    v = int(a + (b - a) * t)
    return 0 if v < 0 else (255 if v > 255 else v)


def _clamp(v: float) -> int:
    iv = int(v)
    return 0 if iv < 0 else (255 if iv > 255 else iv)


def _fill_vertical_grad(buf: bytearray, top_rgb, bot_rgb, mid_rgb=None, mid_t=0.55) -> None:
    for y in range(H):
        ty = y / float(H - 1)
        if mid_rgb is None:
            r = _lerp(top_rgb[0], bot_rgb[0], ty)
            g = _lerp(top_rgb[1], bot_rgb[1], ty)
            b = _lerp(top_rgb[2], bot_rgb[2], ty)
        elif ty < mid_t:
            kt = ty / mid_t
            r = _lerp(top_rgb[0], mid_rgb[0], kt)
            g = _lerp(top_rgb[1], mid_rgb[1], kt)
            b = _lerp(top_rgb[2], mid_rgb[2], kt)
        else:
            kt = (ty - mid_t) / (1.0 - mid_t)
            r = _lerp(mid_rgb[0], bot_rgb[0], kt)
            g = _lerp(mid_rgb[1], bot_rgb[1], kt)
            b = _lerp(mid_rgb[2], bot_rgb[2], kt)
        row = bytes((r, g, b)) * W
        off = y * W * 3
        buf[off : off + W * 3] = row


def _add_stars(buf: bytearray, count: int, seed: int, max_y_frac: float, tint_rgb=(255, 250, 235)) -> None:
    s = seed & 0xFFFFFFFF
    max_y = int(H * max_y_frac)
    tr, tg, tb = tint_rgb
    for i in range(count):
        s = (s * 1664525 + 1013904223) & 0xFFFFFFFF
        sx = (s >> 16) % (W - 6) + 3
        s = (s * 1664525 + 1013904223) & 0xFFFFFFFF
        sy = (s >> 16) % max(4, max_y - 4) + 2
        s = (s * 1664525 + 1013904223) & 0xFFFFFFFF
        bright = 0.35 + 0.65 * (((s >> 24) & 0xFF) / 255.0)
        off = (sy * W + sx) * 3
        buf[off] = _clamp(buf[off] + tr * bright)
        buf[off + 1] = _clamp(buf[off + 1] + tg * bright)
        buf[off + 2] = _clamp(buf[off + 2] + tb * bright)
        if (i % 7) == 0:
            for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                p = ((sy + dy) * W + (sx + dx)) * 3
                buf[p] = _clamp(buf[p] + tr * bright * 0.42)
                buf[p + 1] = _clamp(buf[p + 1] + tg * bright * 0.42)
                buf[p + 2] = _clamp(buf[p + 2] + tb * bright * 0.42)


def _add_glow_blob(buf: bytearray, cx: float, cy: float, radius: float, rgb, power: float = 2.0, aspect: float = 1.0) -> None:
    rx = radius
    ry = radius * aspect
    x0 = max(0, int(cx - rx))
    x1 = min(W - 1, int(cx + rx))
    y0 = max(0, int(cy - ry))
    y1 = min(H - 1, int(cy + ry))
    gr, gg, gb = rgb
    inv_rx = 1.0 / max(1.0, rx)
    inv_ry = 1.0 / max(1.0, ry)
    for y in range(y0, y1 + 1):
        dy = (y - cy) * inv_ry
        dy2 = dy * dy
        if dy2 >= 1.0:
            continue
        row_off = y * W * 3
        for x in range(x0, x1 + 1):
            dx = (x - cx) * inv_rx
            d2 = dx * dx + dy2
            if d2 >= 1.0:
                continue
            w = (1.0 - d2) ** power
            p = row_off + x * 3
            buf[p] = _clamp(buf[p] + gr * w)
            buf[p + 1] = _clamp(buf[p + 1] + gg * w)
            buf[p + 2] = _clamp(buf[p + 2] + gb * w)


def _paint_ridge(buf: bytearray, ys_float, rgb_top, rgb_bot, shimmer_rgb=None) -> None:
    tr, tg, tb = rgb_top
    br, bg, bb = rgb_bot
    for x in range(W):
        y_start = max(0, min(H - 1, int(ys_float[x] * H)))
        span = max(1, H - y_start)
        for y in range(y_start, H):
            t = (y - y_start) / float(span)
            off = (y * W + x) * 3
            r = _lerp(tr, br, t)
            g = _lerp(tg, bg, t)
            b = _lerp(tb, bb, t)
            if shimmer_rgb and (y - y_start) < 2:
                r = _clamp(r + shimmer_rgb[0])
                g = _clamp(g + shimmer_rgb[1])
                b = _clamp(b + shimmer_rgb[2])
            buf[off] = r
            buf[off + 1] = g
            buf[off + 2] = b


def _paint_ribbon(buf: bytearray, center_ys, thickness_px: float, rgb) -> None:
    rr, rg, rb = rgb
    half = int(thickness_px) + 1
    inv_t = 1.0 / max(1.0, thickness_px)
    for x in range(W):
        cy = int(center_ys[x] * H)
        y0 = max(0, cy - half)
        y1 = min(H - 1, cy + half)
        for y in range(y0, y1 + 1):
            u = 1.0 - abs(y - cy) * inv_t
            if u <= 0.0:
                continue
            w = u * u
            off = (y * W + x) * 3
            buf[off] = _clamp(buf[off] + rr * w)
            buf[off + 1] = _clamp(buf[off + 1] + rg * w)
            buf[off + 2] = _clamp(buf[off + 2] + rb * w)


def generate_wallpaper(wp_id: str, out_path: str) -> None:
    """Fast procedural 1280x800 HD wallpaper generator (pure Python stdlib)."""
    xs = [x / float(W - 1) for x in range(W)]
    s1 = [math.sin(t * math.pi * 2.1 + 0.4) for t in xs]
    s2 = [math.sin(t * math.pi * 4.6 + 1.9) for t in xs]
    s3 = [math.sin(t * math.pi * 8.3 + 0.7) for t in xs]

    buf = bytearray(W * H * 3)

    if wp_id == "solar-eclipse":
        # Default: Royal obsidian cosmos with subtle amber horizon mist & radiant 24k Solar Eclipse Corona
        _fill_vertical_grad(buf, (4, 6, 12), (24, 15, 7), (7, 10, 18), 0.72)
        _add_stars(buf, 190, 4242, 0.75, (254, 240, 190))
        cx, cy = W * 0.50, H * 0.44
        _add_glow_blob(buf, cx, cy, 380.0, (130, 82, 16), power=2.6, aspect=0.95)
        _add_glow_blob(buf, cx, cy, 175.0, (215, 145, 28), power=2.2)
        # Corona ring + obsidian eclipse totality center + 1-o'clock diamond star flare
        r_ring, r_disc = 108.0, 102.0
        bx0, bx1 = max(0, int(cx - 145)), min(W - 1, int(cx + 145))
        by0, by1 = max(0, int(cy - 145)), min(H - 1, int(cy + 145))
        fx_star, fy_star = cx + r_ring * 0.72, cy - r_ring * 0.69
        for y in range(by0, by1 + 1):
            dy = y - cy
            row_off = y * W * 3
            for x in range(bx0, bx1 + 1):
                dx = x - cx
                d = math.hypot(dx, dy)
                p = row_off + x * 3
                r, g, b = float(buf[p]), float(buf[p + 1]), float(buf[p + 2])
                if d < r_disc:
                    fade = max(0.0, min(1.0, (r_disc - d) * 0.5))
                    rim = math.exp(-(r_disc - d) / 5.0) * 0.25
                    r = r * (1.0 - fade) + (5.0 + 180.0 * rim) * fade
                    g = g * (1.0 - fade) + (7.0 + 120.0 * rim) * fade
                    b = b * (1.0 - fade) + (11.0 + 25.0 * rim) * fade
                ring_d = abs(d - r_ring)
                if ring_d < 8.0:
                    ra = math.exp(-(ring_d * ring_d) / 8.5)
                    r = r * (1.0 - ra) + 252.0 * ra
                    g = g * (1.0 - ra) + 206.0 * ra
                    b = b * (1.0 - ra) + 72.0 * ra
                sd = math.hypot(x - fx_star, y - fy_star)
                if sd < 48.0:
                    sx, sy = x - fx_star, y - fy_star
                    core = math.exp(-(sd * sd) / 36.0)
                    rh = math.exp(-abs(sy) * 0.55) * math.exp(-abs(sx) * 0.08)
                    rv = math.exp(-abs(sx) * 0.55) * math.exp(-abs(sy) * 0.08)
                    st = min(1.2, core + (rh + rv) * 0.85)
                    r += 255.0 * st
                    g += 245.0 * st
                    b += 195.0 * st
                buf[p], buf[p + 1], buf[p + 2] = _clamp(r), _clamp(g), _clamp(b)
        _paint_ridge(buf, [0.85 + 0.03 * s1[x] + 0.012 * s2[x] for x in range(W)], (28, 19, 10), (7, 9, 14), (75, 52, 14))

    elif wp_id == "daylight-silk":
        _fill_vertical_grad(buf, (238, 245, 255), (224, 236, 250), (248, 250, 252), 0.5)
        _add_glow_blob(buf, W * 0.78, H * 0.24, 340.0, (25, 18, 5), power=2.0)
        _add_glow_blob(buf, W * 0.22, H * 0.35, 320.0, (0, 20, 40), power=2.0)
        for idx, amp in enumerate((0.40, 0.48, 0.56)):
            rib = [amp + 0.08 * s1[x] + 0.03 * math.sin(xs[x] * 7.0 + idx) for x in range(W)]
            col = (-28, -12, 12) if idx != 1 else (-14, -20, -4)
            _paint_ribbon(buf, rib, 32.0, col)
        _paint_ridge(buf, [0.76 + 0.045 * s1[x] + 0.015 * s2[x] for x in range(W)], (215, 228, 245), (186, 206, 232))
        _paint_ridge(buf, [0.86 + 0.03 * s2[x] for x in range(W)], (196, 214, 238), (168, 192, 222))

    elif wp_id == "aurora":
        _fill_vertical_grad(buf, (6, 8, 24), (10, 14, 34), (16, 22, 54), 0.65)
        _add_stars(buf, 260, 1337, 0.66, (220, 238, 255))
        _paint_ribbon(buf, [0.28 + 0.08 * s1[x] + 0.04 * s2[x] for x in range(W)], 68.0, (28, 155, 128))
        _paint_ribbon(buf, [0.36 + 0.09 * s2[x] - 0.03 * s1[x] for x in range(W)], 54.0, (115, 68, 210))
        _paint_ribbon(buf, [0.32 + 0.06 * s3[x] for x in range(W)], 30.0, (52, 220, 175))
        _paint_ridge(buf, [0.68 + 0.07 * s1[x] + 0.03 * s2[x] for x in range(W)], (19, 17, 42), (9, 10, 22), (35, 70, 68))
        _paint_ridge(buf, [0.80 + 0.04 * s2[x] for x in range(W)], (12, 12, 28), (6, 7, 16))

    elif wp_id == "nordic":
        _fill_vertical_grad(buf, (32, 38, 52), (48, 58, 76), (42, 49, 64), 0.6)
        _add_stars(buf, 160, 777, 0.60, (210, 235, 245))
        _paint_ribbon(buf, [0.30 + 0.09 * s1[x] + 0.04 * s2[x] for x in range(W)], 56.0, (82, 148, 168))
        _paint_ribbon(buf, [0.34 + 0.06 * s2[x] for x in range(W)], 28.0, (136, 192, 208))
        _paint_ridge(buf, [0.66 + 0.08 * s1[x] + 0.03 * s2[x] for x in range(W)], (46, 52, 64), (36, 42, 54), (60, 88, 102))
        _paint_ridge(buf, [0.79 + 0.045 * s2[x] + 0.02 * s3[x] for x in range(W)], (36, 42, 54), (27, 32, 42))

    elif wp_id == "dracula":
        _fill_vertical_grad(buf, (24, 24, 38), (44, 38, 66), (34, 34, 52), 0.5)
        _add_stars(buf, 220, 999, 0.92, (240, 210, 255))
        _add_glow_blob(buf, W * 0.27, H * 0.32, 340.0, (118, 76, 195), power=2.1)
        _add_glow_blob(buf, W * 0.74, H * 0.64, 360.0, (175, 55, 138), power=2.1)
        _add_glow_blob(buf, W * 0.52, H * 0.48, 260.0, (42, 138, 168), power=2.4)
        _paint_ribbon(buf, [0.48 + 0.14 * s1[x] + 0.04 * s3[x] for x in range(W)], 42.0, (80, 48, 128))

    elif wp_id == "emerald":
        _fill_vertical_grad(buf, (8, 26, 22), (16, 62, 48), (12, 42, 34), 0.45)
        _add_stars(buf, 110, 314, 0.48, (190, 255, 225))
        _add_glow_blob(buf, W * 0.55, H * 0.36, 360.0, (24, 108, 78), power=2.0)
        _paint_ridge(buf, [0.54 + 0.07 * s1[x] + 0.025 * s3[x] for x in range(W)], (18, 62, 49), (12, 42, 34), (40, 115, 86))
        _paint_ridge(buf, [0.69 + 0.06 * s2[x] + 0.02 * s1[x] for x in range(W)], (13, 44, 35), (9, 30, 24), (24, 85, 62))
        _paint_ridge(buf, [0.83 + 0.04 * s3[x] for x in range(W)], (8, 25, 20), (5, 16, 13))

    elif wp_id == "sunset":
        _fill_vertical_grad(buf, (36, 18, 34), (58, 30, 22), (225, 105, 42), 0.62)
        _add_glow_blob(buf, W * 0.50, H * 0.50, 360.0, (130, 62, 18), power=2.1, aspect=0.75)
        _add_glow_blob(buf, W * 0.50, H * 0.52, 128.0, (240, 190, 75), power=1.5)
        _paint_ribbon(buf, [0.38 + 0.04 * s1[x] for x in range(W)], 24.0, (95, 42, 18))
        _paint_ridge(buf, [0.61 + 0.055 * s1[x] + 0.02 * s2[x] for x in range(W)], (54, 30, 22), (34, 19, 15), (90, 45, 20))
        _paint_ridge(buf, [0.76 + 0.04 * s2[x] + 0.015 * s3[x] for x in range(W)], (28, 17, 13), (17, 11, 9))

    elif wp_id == "sakura":
        _fill_vertical_grad(buf, (255, 232, 240), (255, 246, 249), (255, 241, 246), 0.55)
        _add_glow_blob(buf, W * 0.72, H * 0.28, 220.0, (4, -36, -18), power=1.8)
        _add_glow_blob(buf, W * 0.72, H * 0.28, 86.0, (8, -6, 6), power=1.6)
        # Drifting sakura blossom petals
        seed = 2026
        for _ in range(95):
            seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
            px = (seed >> 16) % (W - 14) + 7
            seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
            py = (seed >> 16) % (H - 80) + 10
            for dy in range(-2, 3):
                for dx in range(-3, 4):
                    if dx * dx + dy * dy <= 7:
                        p = ((py + dy) * W + (px + dx)) * 3
                        buf[p], buf[p + 1], buf[p + 2] = 244, 114, 182
        _paint_ridge(buf, [0.73 + 0.06 * s1[x] + 0.02 * s2[x] for x in range(W)], (253, 216, 228), (249, 192, 212))
        _paint_ridge(buf, [0.85 + 0.04 * s2[x] for x in range(W)], (249, 192, 212), (244, 168, 196))

    elif wp_id == "cyberpunk":
        horizon_y = int(H * 0.56)
        _fill_vertical_grad(buf, (8, 7, 22), (14, 9, 32), (46, 14, 72), 0.56)
        _add_stars(buf, 160, 8080, 0.45, (145, 245, 255))
        _add_glow_blob(buf, W * 0.50, H * 0.42, 280.0, (145, 28, 115), power=2.2)
        # Retro synthwave sliced sun
        cx_s, cy_s, rad_s = W * 0.50, H * 0.42, 138.0
        for y in range(max(0, int(cy_s - rad_s)), min(horizon_y, int(cy_s + rad_s))):
            if y > cy_s and (y % 11) >= 7:
                continue
            dy = y - cy_s
            st = max(0.0, min(1.0, (dy + rad_s) / (2.0 * rad_s)))
            sr, sg, sb = _lerp(253, 236, st), _lerp(224, 72, st), _lerp(71, 153, st)
            half_x = int(math.sqrt(max(0.0, rad_s * rad_s - dy * dy)))
            row_off = y * W * 3
            for x in range(max(0, int(cx_s - half_x)), min(W, int(cx_s + half_x))):
                p = row_off + x * 3
                buf[p], buf[p + 1], buf[p + 2] = sr, sg, sb
        # Perspective synthwave grid below horizon
        for y in range(horizon_y, H):
            depth = max(0.015, (y - horizon_y) / float(H - horizon_y))
            h_phase = (1.0 / (depth + 0.06)) % 1.0
            is_h = h_phase < 0.08
            bg_r, bg_g, bg_b = _lerp(22, 10, depth), _lerp(12, 8, depth), _lerp(42, 22, depth)
            inv_d = 2.2 / (depth + 0.08)
            thr = 0.028 / (depth + 0.25)
            row_off = y * W * 3
            for x in range(W):
                vc = (xs[x] - 0.5) * inv_d
                is_v = abs(vc - round(vc)) < thr
                p = row_off + x * 3
                if is_h or is_v:
                    buf[p], buf[p + 1], buf[p + 2] = (34, 211, 238) if is_v else (236, 72, 153)
                else:
                    buf[p], buf[p + 1], buf[p + 2] = bg_r, bg_g, bg_b

    elif wp_id == "classic98":
        _fill_vertical_grad(buf, (0, 128, 128), (0, 104, 108), (0, 134, 134), 0.45)
        for y in range(H):
            row_off = y * W * 3
            band = (y // 4) & 1
            yv = int(12 * abs(y / float(H - 1) - 0.5))
            for x in range(W):
                chk = 4 if (((x // 4) + band) & 1) == 0 else -3
                vig = yv + int(12 * abs(xs[x] - 0.5))
                p = row_off + x * 3
                buf[p] = 0
                buf[p + 1] = _clamp(128 + chk - vig)
                buf[p + 2] = _clamp(128 + chk - vig)
        _add_glow_blob(buf, W * 0.50, H * 0.44, 290.0, (12, 34, 34), power=2.0)

    elif wp_id == "dunes":
        # Imperial Gold Dunes under starry indigo sky
        _fill_vertical_grad(buf, (11, 14, 36), (38, 28, 46), (26, 22, 48), 0.48)
        _add_stars(buf, 200, 5150, 0.56, (254, 240, 185))
        _add_glow_blob(buf, W * 0.72, H * 0.25, 220.0, (120, 88, 30), power=2.2)
        _paint_ridge(buf, [0.54 + 0.06 * s1[x] - 0.02 * s2[x] for x in range(W)], (180, 122, 42), (96, 58, 18), (251, 191, 36))
        _paint_ridge(buf, [0.68 + 0.07 * s2[x] + 0.025 * s1[x] for x in range(W)], (146, 92, 28), (66, 38, 12), (245, 158, 11))
        _paint_ridge(buf, [0.82 + 0.05 * s1[x] + 0.015 * s3[x] for x in range(W)], (98, 58, 16), (36, 20, 8), (217, 119, 6))

    elif wp_id == "ocean":
        # Bioluminescent Deep Ocean with caustic shafts
        _fill_vertical_grad(buf, (6, 44, 78), (3, 12, 28), (5, 28, 56), 0.42)
        _add_glow_blob(buf, W * 0.50, H * 0.08, 420.0, (24, 150, 185), power=2.2, aspect=0.65)
        for sx_frac in (0.24, 0.42, 0.60, 0.78):
            _paint_ribbon(buf, [0.22 + 0.35 * xs[x] * (0.5 + sx_frac) for x in range(W)], 26.0, (14, 96, 128))
        _add_stars(buf, 140, 6262, 0.90, (103, 232, 249))
        _paint_ridge(buf, [0.80 + 0.04 * s1[x] + 0.02 * s2[x] for x in range(W)], (5, 26, 48), (3, 10, 22), (34, 211, 238))

    elif wp_id == "crimson":
        # Crimson Volcano Nebula
        _fill_vertical_grad(buf, (16, 6, 14), (24, 8, 12), (46, 12, 22), 0.52)
        _add_stars(buf, 185, 7171, 0.85, (254, 215, 170))
        _add_glow_blob(buf, W * 0.36, H * 0.38, 360.0, (175, 34, 52), power=2.2)
        _add_glow_blob(buf, W * 0.68, H * 0.60, 320.0, (220, 92, 28), power=2.1)
        _paint_ribbon(buf, [0.46 + 0.11 * s1[x] - 0.04 * s2[x] for x in range(W)], 44.0, (165, 58, 22))
        _paint_ridge(buf, [0.78 + 0.05 * s2[x] for x in range(W)], (42, 12, 16), (14, 5, 8), (190, 68, 32))

    elif wp_id == "prism":
        # Crystal Prism Cathedral (dark slate facets + iridescent gold/cyan/violet beams)
        _fill_vertical_grad(buf, (12, 16, 28), (18, 24, 42), (15, 20, 34), 0.5)
        for y in range(H):
            ty = y / float(H - 1)
            row_off = y * W * 3
            for x in range(W):
                tx = xs[x]
                diag1 = (tx * 1.15 - ty * 0.85 + 0.5)
                diag2 = (tx * 0.70 + ty * 1.10)
                facet = ((int(diag1 * 7.0) + int(diag2 * 5.0)) & 3) * 7
                beam = max(0.0, 1.0 - abs(tx * 0.9 - ty * 0.85 - 0.05) * 4.5) ** 2
                beam2 = max(0.0, 1.0 - abs(tx * 0.65 + ty * 0.8 - 0.72) * 5.0) ** 2
                p = row_off + x * 3
                buf[p] = _clamp(buf[p] + facet + 195 * beam + 75 * beam2)
                buf[p + 1] = _clamp(buf[p + 1] + facet + 145 * beam + 165 * beam2)
                buf[p + 2] = _clamp(buf[p + 2] + facet + 45 * beam + 210 * beam2)
        _add_stars(buf, 90, 9090, 0.9, (254, 243, 199))

    else:
        # alpine: Alpine Milky Way
        _fill_vertical_grad(buf, (7, 11, 24), (20, 32, 58), (13, 21, 42), 0.62)
        # Diagonal Milky Way band glow
        _paint_ribbon(buf, [0.58 - 0.44 * xs[x] + 0.04 * s1[x] for x in range(W)], 92.0, (55, 72, 128))
        _add_stars(buf, 320, 3003, 0.68, (235, 244, 255))
        _add_glow_blob(buf, W * 0.22, H * 0.24, 150.0, (110, 145, 210), power=2.0)
        _paint_ridge(buf, [0.60 + 0.09 * abs(s1[x]) + 0.04 * s2[x] for x in range(W)], (64, 86, 120), (22, 30, 48), (150, 185, 230))
        _paint_ridge(buf, [0.74 + 0.05 * s2[x] + 0.025 * s3[x] for x in range(W)], (26, 36, 56), (11, 15, 26), (70, 95, 130))

    write_png_rgb(out_path, W, H, buf)


def write_themerc(t: dict, out_path: str) -> None:
    is_light = t["mode"] == "light"
    is_c98 = t["id"] == "classic98"
    active_label_fg = "#ffffff" if is_c98 else t["fg"]
    inactive_label_fg = "#e0e0e0" if is_c98 else t["fg_muted"]
    btn_fg = "#ffffff" if is_c98 else ("#334155" if is_light else t["fg"])
    border_w = 2 if is_c98 else 1
    content = f"""# {t["ob_name"]} - UniCore OS v4.2.0 Openbox/labwc decoration theme

border.width: {border_w}
padding.width: 6
padding.height: 5
window.handle.width: 0
window.client.padding.width: 0
window.client.padding.height: 0

window.active.border.color: {t["accent_bright"]}
window.inactive.border.color: {t["border"]}

window.active.title.bg: flat solid
window.active.title.bg.color: {t["title_active"]}
window.inactive.title.bg: flat solid
window.inactive.title.bg.color: {t["title_inactive"]}

window.active.label.bg: parentrelative
window.active.label.text.color: {active_label_fg}
window.inactive.label.bg: parentrelative
window.inactive.label.text.color: {inactive_label_fg}
window.label.text.justify: left

window.button.width: 26
window.button.height: 24

window.active.button.unpressed.bg: parentrelative
window.active.button.unpressed.image.color: {btn_fg}
window.active.button.iconify.unpressed.image.color: {btn_fg}
window.active.button.max.unpressed.image.color: {btn_fg}
window.active.button.hover.bg: flat solid
window.active.button.hover.bg.color: {t["surface_hover"]}
window.active.button.pressed.bg: flat solid
window.active.button.pressed.bg.color: {t["border"]}

window.inactive.button.unpressed.bg: parentrelative
window.inactive.button.unpressed.image.color: {inactive_label_fg}

window.active.button.close.unpressed.bg: parentrelative
window.active.button.close.unpressed.image.color: {t["close_fg"]}
window.active.button.close.hover.bg: flat solid
window.active.button.close.hover.bg.color: {t["power_bg"]}
window.active.button.close.hover.image.color: #ffffff
window.active.button.close.pressed.bg: flat solid
window.active.button.close.pressed.bg.color: {t["power_hover"]}

window.inactive.button.unpressed.bg: parentrelative
window.inactive.button.unpressed.image.color: {inactive_label_fg}
window.inactive.button.hover.bg: flat solid
window.inactive.button.hover.bg.color: {t["surface_hover"]}

osd.border.width: 1
osd.border.color: {t["accent_bright"]}
osd.bg: flat solid
osd.bg.color: {t["title_active"]}
osd.label.text.color: {active_label_fg}
osd.hilight.bg.color: {t["accent"]}
osd.unhilight.bg.color: {t["border"]}

menu.width.min: 230
menu.width.max: 340
menu.border.width: 1
menu.border.color: {t["border"]}
menu.items.padding.x: 12
menu.items.padding.y: 5
menu.items.bg: flat solid
menu.items.bg.color: {t["surface"]}
menu.items.text.color: {t["fg"]}
menu.items.active.bg: flat solid
menu.items.active.bg.color: {t["accent"]}
menu.items.active.text.color: #ffffff
menu.separator.color: {t["border"]}
"""
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(content)


def write_waybar_css(t: dict, out_path: str) -> None:
    is_light = t["mode"] == "light"
    active_fg = "#0f172a" if is_light else "#ffffff"
    hover_bg = "rgba(15, 23, 42, 0.08)" if is_light else "rgba(255, 255, 255, 0.10)"
    active_bg = "rgba(15, 23, 42, 0.11)" if is_light else "rgba(255, 255, 255, 0.13)"
    top_border = "rgba(15, 23, 42, 0.12)" if is_light else "rgba(255, 255, 255, 0.09)"
    sep_border = "rgba(15, 23, 42, 0.18)" if is_light else "rgba(255, 255, 255, 0.16)"
    btn_rad = min(t["btn_radius"], 6)
    css = f"""* {{
    font-family: "Liberation Sans", "DejaVu Sans", sans-serif;
    font-size: 12px;
    border: none;
    border-radius: 0;
    min-height: 0;
}}

tooltip,
tooltip label {{
    font-family: "Liberation Sans", "DejaVu Sans", sans-serif;
    font-size: 12px;
}}

window#waybar {{
    background-color: {t["bar_bg"]};
    color: {t["fg"]};
    border-top: 1px solid {top_border};
    border-radius: 0;
}}

#custom-widgets,
#custom-start,
#custom-search,
#custom-files,
#custom-browser,
#custom-center,
#custom-taskmgr,
#custom-ai,
#network,
#pulseaudio,
#battery,
#custom-quick {{
    font-family: "Font Awesome 6 Free Solid", "Font Awesome 6 Free", "DejaVu Sans", sans-serif;
    font-weight: 900;
    background-color: transparent;
    color: {t["fg"]};
    font-size: 15px;
    padding: 0 10px;
    margin: 5px 1px;
    border-radius: {btn_rad}px;
}}

#custom-start {{
    color: {t["accent_bright"]};
    font-size: 17px;
    padding: 0 11px;
}}

#custom-widgets {{
    margin-left: 8px;
    color: {t["fg_muted"]};
    font-size: 15px;
}}

#custom-search {{
    font-size: 14px;
    color: {t["fg_muted"]};
}}

#custom-widgets:hover,
#custom-start:hover,
#custom-search:hover,
#custom-files:hover,
#custom-browser:hover,
#custom-center:hover,
#custom-taskmgr:hover,
#custom-ai:hover,
#network:hover,
#pulseaudio:hover,
#battery:hover,
#custom-quick:hover {{
    background-color: {hover_bg};
    color: {active_fg};
}}

#taskbar button {{
    padding: 0 9px;
    margin: 5px 1px;
    border-radius: {btn_rad}px;
    background-color: transparent;
    color: {t["fg_muted"]};
    border-bottom: 2px solid transparent;
}}

#taskbar button:hover {{
    background-color: {hover_bg};
}}

#taskbar button.active {{
    background-color: {active_bg};
    color: {active_fg};
    border-bottom: 2px solid {t["accent_bright"]};
}}

#custom-rec.recording {{
    background-color: #dc2626;
    color: #ffffff;
    font-weight: bold;
    padding: 2px 8px;
    margin: 6px 2px;
    border-radius: {btn_rad}px;
}}

#custom-rec.idle,
#custom-update.up-to-date {{
    padding: 0;
    margin: 0;
    min-width: 0;
}}

#custom-update.update-available {{
    background-color: {t["accent"]};
    color: #ffffff;
    font-weight: bold;
    padding: 2px 8px;
    margin: 6px 2px;
    border-radius: {btn_rad}px;
}}

#custom-update.update-available:hover {{
    background-color: {t["accent_dark"]};
}}

#tray {{
    padding: 0 6px;
    margin: 5px 2px;
    background-color: transparent;
    border-radius: {btn_rad}px;
}}

#network,
#pulseaudio,
#battery,
#custom-quick {{
    font-size: 13.5px;
    padding: 0 7px;
}}

#custom-ai {{
    font-size: 14px;
    color: {t["accent_bright"]};
    padding: 0 8px;
}}

#clock {{
    font-family: "Liberation Sans", "DejaVu Sans", sans-serif;
    padding: 2px 10px;
    margin: 4px 2px;
    background-color: transparent;
    border-radius: {btn_rad}px;
    color: {t["fg"]};
    font-size: 11px;
    font-weight: 700;
}}

#clock:hover {{
    background-color: {hover_bg};
}}

#custom-desktop {{
    min-width: 5px;
    padding: 0 2px;
    margin: 6px 2px 6px 4px;
    border-left: 1px solid {sep_border};
    background-color: transparent;
}}

#custom-desktop:hover {{
    background-color: {t["accent_bright"]};
    border-radius: 3px;
}}
"""
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(css)


def _strip_hex(h: str) -> str:
    return h.lstrip("#").lower()


def write_fuzzel_ini(t: dict, out_path: str) -> None:
    bg_hex = _strip_hex(t["surface"] if t["mode"] == "light" else t["title_active"])
    fg_hex = _strip_hex(t["fg"])
    match_hex = _strip_hex(t["accent_bright"])
    sel_hex = _strip_hex(t["accent"])
    border_hex = _strip_hex(t["accent_bright"])
    content = f"""[main]
font=Carlito:size=11
icon-theme=Adwaita
prompt="Search apps... "
anchor=bottom
x-margin=0
y-margin=54
width=42
lines=12
horizontal-pad=16
vertical-pad=12
inner-pad=6
terminal=foot -e

[colors]
background={bg_hex}ff
text={fg_hex}ff
match={match_hex}ff
selection={sel_hex}ff
selection-text=ffffffff
border={border_hex}ff

[border]
width=2
radius={t["btn_radius"]}
"""
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(content)


def write_foot_ini(t: dict, out_path: str) -> None:
    content = f"""# UniCore OS {t["ob_name"]} foot terminal palette
[main]
font=DejaVu Sans Mono:size=10.5
pad=8x6

[colors]
alpha=0.96
background={t["term_bg"]}
foreground={t["term_fg"]}
selection-background={_strip_hex(t["accent"])}
selection-foreground=ffffff
"""
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(content)


def write_mako_conf(t: dict, out_path: str) -> None:
    bg_hex = _strip_hex(t["surface"] if t["mode"] == "light" else t["title_active"])
    content = f"""# UniCore OS {t["ob_name"]} mako notification theme
font=Carlito 11
background-color=#{bg_hex}ee
text-color={t["fg"]}
border-color={t["accent_bright"]}
border-size=2
border-radius={t["btn_radius"]}
padding=12
margin=12
default-timeout=5000
max-visible=4
anchor=top-right

[urgency=high]
border-color=#ef4444
default-timeout=8000

[mode=do-not-disturb]
invisible=1
"""
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(content)


def generate_all(rootfs: str) -> None:
    share_dir = os.path.join(rootfs, "usr", "share", "unicore")
    themes_dir = os.path.join(share_dir, "themes")
    ob_root = os.path.join(rootfs, "usr", "share", "themes")
    os.makedirs(themes_dir, exist_ok=True)
    os.makedirs(ob_root, exist_ok=True)

    for wp_id, fname in WALLPAPERS:
        generate_wallpaper(wp_id, os.path.join(share_dir, fname))

    for t in THEMES:
        tid = t["id"]
        write_themerc(t, os.path.join(ob_root, t["ob_name"], "openbox-3", "themerc"))
        write_waybar_css(t, os.path.join(themes_dir, f"waybar-{tid}.css"))
        write_fuzzel_ini(t, os.path.join(themes_dir, f"fuzzel-{tid}.ini"))
        write_foot_ini(t, os.path.join(themes_dir, f"foot-{tid}.ini"))
        write_mako_conf(t, os.path.join(themes_dir, f"mako-{tid}.conf"))

    compat_links = [
        (os.path.join(ob_root, "UniCore-Dark"), "UniCore-Midnight"),
        (os.path.join(ob_root, "UniCore-Light"), "UniCore-Daylight"),
        (os.path.join(themes_dir, "waybar-dark.css"), "waybar-midnight.css"),
        (os.path.join(themes_dir, "waybar-light.css"), "waybar-daylight.css"),
        (os.path.join(themes_dir, "fuzzel-dark.ini"), "fuzzel-midnight.ini"),
        (os.path.join(themes_dir, "fuzzel-light.ini"), "fuzzel-daylight.ini"),
    ]
    for link_path, target in compat_links:
        if os.path.lexists(link_path):
            if os.path.isdir(link_path) and not os.path.islink(link_path):
                import shutil
                shutil.rmtree(link_path)
            else:
                os.unlink(link_path)
        try:
            os.symlink(target, link_path)
        except OSError:
            if os.name != "nt":
                raise

    print(f"Generated {len(WALLPAPERS)} UniCore OS HD Wallpapers & {len(THEMES)} Theme Environments into {rootfs}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.stderr.write("Usage: generate-theme-assets.py <rootfs_dir>\n")
        sys.exit(2)
    generate_all(sys.argv[1])
