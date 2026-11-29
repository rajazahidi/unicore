/*
 * UniCore OS Native 15-Mode Wayland Animated Screensaver Engine (/usr/libexec/unicore-screensaver)
 * Developed by Raja Zahidi bin Raja Abdullah <rajazahidi@aol.com>
 *
 * Uses GTK3 + gtk-layer-shell + Cairo strictly as an idle overlay that exits cleanly
 * on any key press, mouse click, pointer motion (>12px after grace period), touch, or SIGTERM.
 * Consumes 0 MB RAM when idle or awake; never traps passwordless sessions.
 */

#define _POSIX_C_SOURCE 200809L

#include <cairo.h>
#include <gtk/gtk.h>
#include <gtk-layer-shell/gtk-layer-shell.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static volatile sig_atomic_t g_sig_stop = 0;

static void on_posix_sig(int sig) {
    (void)sig;
    g_sig_stop = 1;
}

static uint32_t lcg_next(uint32_t *s) {
    *s = (*s) * 1664525u + 1013904223u;
    return *s;
}

static double lcg_unit(uint32_t *s) {
    return (double)(lcg_next(s) >> 8) / (double)0x01000000u;
}

static double clampd(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static int ci_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        char ca = *a >= 'A' && *a <= 'Z' ? (char)(*a + 32) : *a;
        char cb = *b >= 'A' && *b <= 'Z' ? (char)(*b + 32) : *b;
        if (ca != cb) return 0;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

/* 1. Solar Eclipse Corona */
static void ss_solar_eclipse(cairo_t *cr, int w, int h, double t) {
    double cx = w * 0.5, cy = h * 0.46;
    double r = fmin((double)w, (double)h) * 0.17;

    cairo_pattern_t *bg = cairo_pattern_create_radial(cx, cy, r * 0.4, cx, cy, fmax((double)w, (double)h) * 0.72);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.14, 0.08, 0.02);
    cairo_pattern_add_color_stop_rgb(bg, 0.45, 0.03, 0.04, 0.07);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.015, 0.02, 0.035);
    cairo_set_source(cr, bg);
    cairo_paint(cr);
    cairo_pattern_destroy(bg);

    /* Twinkling stars */
    uint32_t s = 4242u;
    for (int i = 0; i < 110; ++i) {
        double sx = lcg_unit(&s) * w;
        double sy = lcg_unit(&s) * h;
        double ph = lcg_unit(&s) * 6.283;
        double sz = 0.8 + lcg_unit(&s) * 1.4;
        double tw = 0.25 + 0.65 * (0.5 + 0.5 * sin(t * 2.1 + ph));
        cairo_set_source_rgba(cr, 0.99, 0.94, 0.76, tw);
        cairo_arc(cr, sx, sy, sz, 0, 2.0 * M_PI);
        cairo_fill(cr);
    }

    /* Outer breathing golden solar glow */
    double pulse = 1.0 + 0.03 * sin(t * 2.0);
    double r_eff = r * pulse;
    cairo_pattern_t *corona = cairo_pattern_create_radial(cx, cy, r_eff * 0.75, cx, cy, r_eff * 2.8);
    cairo_pattern_add_color_stop_rgba(corona, 0.0, 0.99, 0.78, 0.22, 0.65);
    cairo_pattern_add_color_stop_rgba(corona, 0.4, 0.96, 0.62, 0.08, 0.22);
    cairo_pattern_add_color_stop_rgba(corona, 1.0, 0.02, 0.03, 0.05, 0.0);
    cairo_set_source(cr, corona);
    cairo_arc(cr, cx, cy, r_eff * 2.8, 0, 2.0 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(corona);

    /* 24k Gold Corona Ring */
    cairo_set_line_width(cr, fmax(3.0, r * 0.075));
    cairo_set_source_rgb(cr, 0.99, 0.76, 0.16);
    cairo_arc(cr, cx, cy, r_eff, 0, 2.0 * M_PI);
    cairo_stroke(cr);

    /* Orbiting comet trail */
    double head = fmod(t * 1.4, 2.0 * M_PI);
    for (int k = 0; k < 18; ++k) {
        double a0 = head - k * 0.10;
        double a1 = a0 - 0.11;
        double frac = 1.0 - (double)k / 18.0;
        cairo_set_line_width(cr, fmax(2.0, r * 0.045) * frac);
        cairo_set_source_rgba(cr, 1.0, 0.88, 0.42, 0.9 * frac * frac);
        cairo_arc_negative(cr, cx, cy, r * 1.18, a0, a1);
        cairo_stroke(cr);
    }

    /* Obsidian totality disc + etched champagne-gold U */
    cairo_set_source_rgb(cr, 0.02, 0.03, 0.045);
    cairo_arc(cr, cx, cy, r_eff * 0.94, 0, 2.0 * M_PI);
    cairo_fill(cr);

    double uw = r * 0.28, uy_top = cy - r * 0.24, uy_arc = cy + r * 0.07;
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, fmax(2.5, r * 0.065));
    cairo_set_source_rgb(cr, 0.99, 0.84, 0.36);
    cairo_move_to(cr, cx - uw, uy_top);
    cairo_line_to(cr, cx - uw, uy_arc);
    cairo_arc_negative(cr, cx, uy_arc, uw, M_PI, 0.0);
    cairo_line_to(cr, cx + uw, uy_top);
    cairo_stroke(cr);

    /* 1 o'clock diamond ring flare */
    double fx = cx + r_eff * 0.71, fy = cy - r_eff * 0.70;
    double fl = r * (0.28 + 0.06 * sin(t * 3.1));
    cairo_set_source_rgba(cr, 1.0, 0.97, 0.82, 0.92);
    cairo_set_line_width(cr, fmax(1.5, r * 0.028));
    cairo_move_to(cr, fx - fl, fy); cairo_line_to(cr, fx + fl, fy);
    cairo_move_to(cr, fx, fy - fl); cairo_line_to(cr, fx, fy + fl);
    cairo_stroke(cr);
    cairo_arc(cr, fx, fy, fmax(2.5, r * 0.055), 0, 2.0 * M_PI);
    cairo_fill(cr);
}

/* 2. Hyperspace Starfield Warp */
static void ss_starfield_warp(cairo_t *cr, int w, int h, double t) {
    double cx = w * 0.5, cy = h * 0.5;
    cairo_pattern_t *bg = cairo_pattern_create_radial(cx, cy, 20.0, cx, cy, fmax((double)w, (double)h) * 0.65);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.05, 0.09, 0.19);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.015, 0.02, 0.05);
    cairo_set_source(cr, bg);
    cairo_paint(cr);
    cairo_pattern_destroy(bg);

    uint32_t s = 1701u;
    double scale = fmin((double)w, (double)h) * 0.85;
    for (int i = 0; i < 200; ++i) {
        double ang = lcg_unit(&s) * 2.0 * M_PI;
        double rad = 0.08 + lcg_unit(&s) * 0.95;
        double spd = 0.28 + lcg_unit(&s) * 0.55;
        double tint = lcg_unit(&s);
        double z = fmod(rad + (1.0 - fmod(t * spd + rad, 1.0)), 1.0);
        if (z < 0.04) z = 0.04;
        double z_prev = z + 0.045 * spd;
        double px = cx + (cos(ang) * rad / z) * scale;
        double py = cy + (sin(ang) * rad / z) * scale;
        double ox = cx + (cos(ang) * rad / z_prev) * scale;
        double oy = cy + (sin(ang) * rad / z_prev) * scale;
        double a = clampd(1.0 - z, 0.08, 0.95);
        if (tint > 0.72) cairo_set_source_rgba(cr, 0.99, 0.84, 0.38, a);
        else if (tint > 0.35) cairo_set_source_rgba(cr, 0.45, 0.85, 0.99, a);
        else cairo_set_source_rgba(cr, 0.95, 0.97, 1.0, a);
        cairo_set_line_width(cr, 0.8 + (1.0 - z) * 2.2);
        cairo_move_to(cr, ox, oy);
        cairo_line_to(cr, px, py);
        cairo_stroke(cr);
    }
}

/* 3. Aurora Borealis Curtains */
static void ss_aurora_curtains(cairo_t *cr, int w, int h, double t) {
    cairo_pattern_t *sky = cairo_pattern_create_linear(0, 0, 0, h);
    cairo_pattern_add_color_stop_rgb(sky, 0.0, 0.02, 0.03, 0.10);
    cairo_pattern_add_color_stop_rgb(sky, 0.7, 0.04, 0.07, 0.18);
    cairo_pattern_add_color_stop_rgb(sky, 1.0, 0.02, 0.03, 0.08);
    cairo_set_source(cr, sky);
    cairo_paint(cr);
    cairo_pattern_destroy(sky);

    uint32_t s = 9001u;
    for (int i = 0; i < 120; ++i) {
        double sx = lcg_unit(&s) * w;
        double sy = lcg_unit(&s) * h * 0.65;
        double br = 0.25 + 0.65 * (0.5 + 0.5 * sin(t * 1.5 + i));
        cairo_set_source_rgba(cr, 0.88, 0.96, 1.0, br);
        cairo_arc(cr, sx, sy, 1.1, 0, 2.0 * M_PI);
        cairo_fill(cr);
    }

    const double cols[3][3] = {{0.15, 0.88, 0.68}, {0.42, 0.38, 0.95}, {0.18, 0.94, 0.56}};
    for (int layer = 0; layer < 3; ++layer) {
        double y_base = h * (0.28 + layer * 0.09);
        double amp = h * 0.06;
        cairo_move_to(cr, 0, y_base - 90.0);
        for (int x = 0; x <= w; x += 24) {
            double u = (double)x / w;
            double y = y_base + sin(u * 6.0 + t * (0.6 + layer * 0.2) + layer) * amp
                              + cos(u * 11.0 - t * 0.45) * (amp * 0.45);
            cairo_line_to(cr, x, y);
        }
        cairo_line_to(cr, w, y_base + 120.0);
        cairo_line_to(cr, 0, y_base + 120.0);
        cairo_close_path(cr);
        cairo_pattern_t *g = cairo_pattern_create_linear(0, y_base - 90.0, 0, y_base + 120.0);
        cairo_pattern_add_color_stop_rgba(g, 0.0, cols[layer][0], cols[layer][1], cols[layer][2], 0.0);
        cairo_pattern_add_color_stop_rgba(g, 0.45, cols[layer][0], cols[layer][1], cols[layer][2], 0.36);
        cairo_pattern_add_color_stop_rgba(g, 1.0, cols[layer][0], cols[layer][1], cols[layer][2], 0.0);
        cairo_set_source(cr, g);
        cairo_fill(cr);
        cairo_pattern_destroy(g);
    }

    /* Polar mountain ridge */
    cairo_move_to(cr, 0, h);
    for (int x = 0; x <= w; x += 32) {
        double u = (double)x / w;
        double my = h * (0.72 + 0.08 * sin(u * 5.2 + 0.6) + 0.03 * cos(u * 13.0));
        cairo_line_to(cr, x, my);
    }
    cairo_line_to(cr, w, h);
    cairo_close_path(cr);
    cairo_set_source_rgb(cr, 0.03, 0.04, 0.08);
    cairo_fill(cr);
}

/* 4. Golden Cipher Rain */
static void ss_matrix_gold(cairo_t *cr, int w, int h, double t) {
    cairo_set_source_rgb(cr, 0.02, 0.03, 0.025);
    cairo_paint(cr);
    int cols = 42;
    double col_w = (double)w / cols;
    uint32_t s = 7331u;
    for (int c = 0; c < cols; ++c) {
        double spd = 0.25 + lcg_unit(&s) * 0.55;
        double offset = lcg_unit(&s) * 10.0;
        int len = 10 + (int)(lcg_unit(&s) * 14.0);
        double head = fmod((t * spd + offset) * 0.7, 1.35) * h;
        double x = (c + 0.5) * col_w;
        for (int k = 0; k < len; ++k) {
            double y = head - k * 16.0;
            if (y < -20 || y > h + 20) continue;
            double frac = 1.0 - (double)k / len;
            if (k == 0) cairo_set_source_rgba(cr, 1.0, 0.96, 0.72, 0.95);
            else cairo_set_source_rgba(cr, 0.94 * frac, 0.76 * frac + 0.15, 0.16 * frac, 0.85 * frac);
            double bw = ((c + k) & 1) ? col_w * 0.34 : col_w * 0.22;
            cairo_rectangle(cr, x - bw * 0.5, y - 5.0, bw, 10.0);
            cairo_fill(cr);
        }
    }
}

/* 5. Moonlit Sakura Drift */
static void ss_sakura_drift(cairo_t *cr, int w, int h, double t) {
    cairo_pattern_t *bg = cairo_pattern_create_linear(0, 0, 0, h);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.08, 0.04, 0.11);
    cairo_pattern_add_color_stop_rgb(bg, 0.65, 0.22, 0.09, 0.18);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.12, 0.05, 0.10);
    cairo_set_source(cr, bg);
    cairo_paint(cr);
    cairo_pattern_destroy(bg);

    double mx = w * 0.74, my = h * 0.28, mr = fmin((double)w, (double)h) * 0.11;
    cairo_pattern_t *halo = cairo_pattern_create_radial(mx, my, mr * 0.6, mx, my, mr * 2.7);
    cairo_pattern_add_color_stop_rgba(halo, 0.0, 1.0, 0.88, 0.92, 0.55);
    cairo_pattern_add_color_stop_rgba(halo, 1.0, 0.30, 0.10, 0.20, 0.0);
    cairo_set_source(cr, halo);
    cairo_arc(cr, mx, my, mr * 2.7, 0, 2.0 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(halo);

    cairo_set_source_rgb(cr, 1.0, 0.94, 0.96);
    cairo_arc(cr, mx, my, mr, 0, 2.0 * M_PI);
    cairo_fill(cr);

    uint32_t s = 5050u;
    for (int i = 0; i < 65; ++i) {
        double x0 = lcg_unit(&s) * w;
        double y0 = lcg_unit(&s) * h;
        double sp = 28.0 + lcg_unit(&s) * 42.0;
        double sz = 4.0 + lcg_unit(&s) * 4.5;
        double py = fmod(y0 + t * sp, h + 40.0) - 20.0;
        double px = fmod(x0 + t * sp * 0.6 + sin(t * 1.4 + i) * 28.0, w + 40.0) - 20.0;
        cairo_save(cr);
        cairo_translate(cr, px, py);
        cairo_rotate(cr, t * 1.3 + i * 0.7);
        cairo_scale(cr, 1.0, 0.55);
        cairo_set_source_rgba(cr, 0.98, 0.66, 0.78, 0.86);
        cairo_arc(cr, 0, 0, sz, 0, 2.0 * M_PI);
        cairo_fill(cr);
        cairo_restore(cr);
    }
}

/* 6. Bioluminescent Abyss */
static void ss_ocean_caustics(cairo_t *cr, int w, int h, double t) {
    cairo_pattern_t *bg = cairo_pattern_create_linear(0, 0, 0, h);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.02, 0.18, 0.34);
    cairo_pattern_add_color_stop_rgb(bg, 0.5, 0.015, 0.10, 0.22);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.01, 0.03, 0.09);
    cairo_set_source(cr, bg);
    cairo_paint(cr);
    cairo_pattern_destroy(bg);

    for (int r = 0; r < 6; ++r) {
        double rx = w * (0.12 + r * 0.16) + sin(t * 0.7 + r) * 45.0;
        cairo_move_to(cr, rx - 30.0, 0);
        cairo_line_to(cr, rx + 30.0, 0);
        cairo_line_to(cr, rx + 130.0 + sin(t * 0.5 + r) * 40.0, h);
        cairo_line_to(cr, rx - 70.0 + sin(t * 0.5 + r) * 40.0, h);
        cairo_close_path(cr);
        cairo_pattern_t *sh = cairo_pattern_create_linear(0, 0, 0, h);
        cairo_pattern_add_color_stop_rgba(sh, 0.0, 0.20, 0.88, 0.98, 0.18);
        cairo_pattern_add_color_stop_rgba(sh, 1.0, 0.08, 0.55, 0.78, 0.0);
        cairo_set_source(cr, sh);
        cairo_fill(cr);
        cairo_pattern_destroy(sh);
    }

    uint32_t s = 6161u;
    for (int i = 0; i < 65; ++i) {
        double x0 = lcg_unit(&s) * w;
        double y0 = lcg_unit(&s) * h;
        double sp = 18.0 + lcg_unit(&s) * 34.0;
        double rad = 2.0 + lcg_unit(&s) * 5.0;
        double by = h - fmod(y0 + t * sp, h + 30.0);
        double bx = x0 + sin(t * 1.5 + i) * 14.0;
        cairo_set_source_rgba(cr, 0.35, 0.95, 0.98, 0.55);
        cairo_arc(cr, bx, by, rad, 0, 2.0 * M_PI);
        cairo_fill(cr);
    }
}

/* 7. Orchid Cosmic Nebula */
static void ss_cosmic_nebula(cairo_t *cr, int w, int h, double t) {
    cairo_set_source_rgb(cr, 0.04, 0.03, 0.08);
    cairo_paint(cr);
    double cx = w * 0.5, cy = h * 0.5;
    double rmax = fmin((double)w, (double)h) * 0.45;
    for (int k = 0; k < 5; ++k) {
        double a = t * (0.18 + k * 0.05) + k * 1.25;
        double bx = cx + cos(a) * rmax * 0.32;
        double by = cy + sin(a) * rmax * 0.25;
        cairo_pattern_t *nb = cairo_pattern_create_radial(bx, by, 10.0, bx, by, rmax * 0.8);
        if (k % 2 == 0) cairo_pattern_add_color_stop_rgba(nb, 0.0, 0.74, 0.35, 0.98, 0.34);
        else cairo_pattern_add_color_stop_rgba(nb, 0.0, 0.16, 0.78, 0.92, 0.28);
        cairo_pattern_add_color_stop_rgba(nb, 1.0, 0.04, 0.03, 0.08, 0.0);
        cairo_set_source(cr, nb);
        cairo_arc(cr, bx, by, rmax * 0.8, 0, 2.0 * M_PI);
        cairo_fill(cr);
        cairo_pattern_destroy(nb);
    }
    uint32_t s = 9991u;
    for (int i = 0; i < 160; ++i) {
        double sx = lcg_unit(&s) * w, sy = lcg_unit(&s) * h;
        double tw = 0.3 + 0.7 * (0.5 + 0.5 * sin(t * 2.2 + i));
        cairo_set_source_rgba(cr, 0.96, 0.90, 1.0, tw);
        cairo_arc(cr, sx, sy, 1.2, 0, 2.0 * M_PI);
        cairo_fill(cr);
    }
}

/* 8. Emerald Firefly Glade */
static void ss_firefly_forest(cairo_t *cr, int w, int h, double t) {
    cairo_pattern_t *bg = cairo_pattern_create_linear(0, 0, 0, h);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.02, 0.08, 0.07);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.04, 0.14, 0.11);
    cairo_set_source(cr, bg);
    cairo_paint(cr);
    cairo_pattern_destroy(bg);

    for (int layer = 0; layer < 2; ++layer) {
        cairo_move_to(cr, 0, h);
        for (int x = 0; x <= w; x += 28) {
            double u = (double)x / w;
            double my = h * (0.64 + layer * 0.12 + 0.06 * sin(u * 8.0 + layer * 2.0));
            cairo_line_to(cr, x, my);
        }
        cairo_line_to(cr, w, h);
        cairo_close_path(cr);
        cairo_set_source_rgb(cr, 0.015, 0.06 + layer * 0.02, 0.045);
        cairo_fill(cr);
    }

    uint32_t s = 3141u;
    for (int i = 0; i < 60; ++i) {
        double bx = lcg_unit(&s) * w;
        double by = lcg_unit(&s) * h;
        double ph = lcg_unit(&s) * 6.283;
        double fx = fmod(bx + sin(t * 0.5 + ph) * 38.0 + w, w);
        double fy = fmod(by + cos(t * 0.6 + ph) * 26.0 + h, h);
        double glow = pow(0.5 + 0.5 * sin(t * 1.8 + ph), 2.0);
        cairo_pattern_t *ff = cairo_pattern_create_radial(fx, fy, 1.0, fx, fy, 18.0);
        cairo_pattern_add_color_stop_rgba(ff, 0.0, 0.99, 0.95, 0.52, glow);
        cairo_pattern_add_color_stop_rgba(ff, 0.4, 0.35, 0.94, 0.62, glow * 0.45);
        cairo_pattern_add_color_stop_rgba(ff, 1.0, 0.04, 0.25, 0.16, 0.0);
        cairo_set_source(cr, ff);
        cairo_arc(cr, fx, fy, 18.0, 0, 2.0 * M_PI);
        cairo_fill(cr);
        cairo_pattern_destroy(ff);
    }
}

/* 9. Neon Synthwave Drive */
static void ss_synthwave_drive(cairo_t *cr, int w, int h, double t) {
    double hy = h * 0.54;
    cairo_pattern_t *sky = cairo_pattern_create_linear(0, 0, 0, hy);
    cairo_pattern_add_color_stop_rgb(sky, 0.0, 0.03, 0.02, 0.09);
    cairo_pattern_add_color_stop_rgb(sky, 1.0, 0.24, 0.06, 0.32);
    cairo_set_source(cr, sky);
    cairo_paint(cr);
    cairo_pattern_destroy(sky);

    /* Retro sun */
    double sr = fmin((double)w, (double)h) * 0.17;
    cairo_pattern_t *sun = cairo_pattern_create_linear(0, hy - sr * 1.2, 0, hy);
    cairo_pattern_add_color_stop_rgb(sun, 0.0, 0.99, 0.88, 0.28);
    cairo_pattern_add_color_stop_rgb(sun, 1.0, 0.93, 0.28, 0.60);
    cairo_set_source(cr, sun);
    cairo_arc(cr, w * 0.5, hy - sr * 0.18, sr, 0, 2.0 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(sun);

    /* Ground + perspective scrolling grid */
    cairo_set_source_rgb(cr, 0.04, 0.03, 0.11);
    cairo_rectangle(cr, 0, hy, w, h - hy);
    cairo_fill(cr);

    cairo_set_source_rgba(cr, 0.13, 0.83, 0.93, 0.72);
    cairo_set_line_width(cr, 1.5);
    for (int i = -10; i <= 10; ++i) {
        cairo_move_to(cr, w * 0.5 + i * 18.0, hy);
        cairo_line_to(cr, w * 0.5 + i * 165.0, h);
        cairo_stroke(cr);
    }
    cairo_set_source_rgba(cr, 0.93, 0.28, 0.60, 0.78);
    double phase = fmod(t * 0.9, 1.0);
    for (int row = 0; row < 12; ++row) {
        double p = ((double)row + phase) / 12.0;
        double py = hy + pow(p, 2.1) * (h - hy);
        cairo_move_to(cr, 0, py);
        cairo_line_to(cr, w, py);
        cairo_stroke(cr);
    }
}

/* 10. Celestial Solar Orrery */
static void ss_solar_orrery(cairo_t *cr, int w, int h, double t) {
    double cx = w * 0.5, cy = h * 0.5;
    double rmax = fmin((double)w, (double)h) * 0.42;
    cairo_set_source_rgb(cr, 0.02, 0.03, 0.06);
    cairo_paint(cr);

    cairo_pattern_t *sun = cairo_pattern_create_radial(cx, cy, 4.0, cx, cy, rmax * 0.22);
    cairo_pattern_add_color_stop_rgb(sun, 0.0, 1.0, 0.96, 0.78);
    cairo_pattern_add_color_stop_rgb(sun, 0.45, 0.98, 0.75, 0.18);
    cairo_pattern_add_color_stop_rgba(sun, 1.0, 0.02, 0.03, 0.06, 0.0);
    cairo_set_source(cr, sun);
    cairo_arc(cr, cx, cy, rmax * 0.22, 0, 2.0 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(sun);

    const double pcol[6][3] = {
        {0.78, 0.74, 0.70}, {0.96, 0.76, 0.40}, {0.22, 0.72, 0.98},
        {0.92, 0.36, 0.26}, {0.95, 0.68, 0.32}, {0.58, 0.72, 0.96}
    };
    for (int p = 0; p < 6; ++p) {
        double orbit = rmax * (0.20 + p * 0.13);
        cairo_set_source_rgba(cr, 0.98, 0.76, 0.24, 0.20);
        cairo_set_line_width(cr, 1.0);
        cairo_arc(cr, cx, cy, orbit, 0, 2.0 * M_PI);
        cairo_stroke(cr);

        double ang = t * (0.95 / (1.0 + p * 0.45)) + p * 1.1;
        double px = cx + cos(ang) * orbit;
        double py = cy + sin(ang) * orbit;
        double pr = 4.5 + (p == 4 ? 5.5 : (p % 3) * 2.0);
        cairo_set_source_rgb(cr, pcol[p][0], pcol[p][1], pcol[p][2]);
        cairo_arc(cr, px, py, pr, 0, 2.0 * M_PI);
        cairo_fill(cr);
    }
}

/* 11. Sacred Prism Mandala */
static void ss_geometric_prism(cairo_t *cr, int w, int h, double t) {
    double cx = w * 0.5, cy = h * 0.5;
    double rmax = fmin((double)w, (double)h) * 0.40;
    cairo_set_source_rgb(cr, 0.03, 0.04, 0.07);
    cairo_paint(cr);

    for (int ring = 1; ring <= 6; ++ring) {
        double rad = rmax * (ring / 6.0) * (0.94 + 0.06 * sin(t * 1.4 + ring));
        double rot = t * (ring % 2 == 0 ? 0.32 : -0.26) + ring * 0.4;
        int sides = 6 + (ring % 2) * 2;
        cairo_move_to(cr, cx + cos(rot) * rad, cy + sin(rot) * rad);
        for (int k = 1; k <= sides; ++k) {
            double a = rot + k * (2.0 * M_PI / sides);
            cairo_line_to(cr, cx + cos(a) * rad, cy + sin(a) * rad);
        }
        cairo_close_path(cr);
        cairo_set_line_width(cr, 2.0);
        if (ring % 3 == 0) cairo_set_source_rgba(cr, 0.99, 0.78, 0.22, 0.75);
        else if (ring % 3 == 1) cairo_set_source_rgba(cr, 0.22, 0.85, 0.96, 0.65);
        else cairo_set_source_rgba(cr, 0.76, 0.45, 0.98, 0.65);
        cairo_stroke(cr);
    }
}

/* 12. Molten Aurora Waves */
static void ss_liquid_plasma(cairo_t *cr, int w, int h, double t) {
    cairo_set_source_rgb(cr, 0.03, 0.03, 0.07);
    cairo_paint(cr);
    for (int rib = 0; rib < 10; ++rib) {
        double base_y = h * (0.20 + rib * 0.065);
        cairo_move_to(cr, 0, base_y);
        for (int x = 0; x <= w; x += 24) {
            double u = (double)x / w;
            double y = base_y + sin(u * 5.0 + t * 0.9 + rib * 0.5) * (h * 0.06)
                              + cos(u * 9.0 - t * 0.6 - rib) * (h * 0.025);
            cairo_line_to(cr, x, y);
        }
        double mix = (double)rib / 9.0;
        cairo_set_line_width(cr, 3.0);
        cairo_set_source_rgba(cr, 0.99 * (1.0 - mix) + 0.20 * mix,
                                  0.74 * (1.0 - mix) + 0.85 * mix,
                                  0.18 * (1.0 - mix) + 0.96 * mix, 0.55);
        cairo_stroke(cr);
    }
}

/* 13. Nordic Winter Snowfall */
static void ss_snowfall_pine(cairo_t *cr, int w, int h, double t) {
    cairo_pattern_t *bg = cairo_pattern_create_linear(0, 0, 0, h);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.08, 0.12, 0.20);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.17, 0.22, 0.30);
    cairo_set_source(cr, bg);
    cairo_paint(cr);
    cairo_pattern_destroy(bg);

    uint32_t s = 1225u;
    for (int i = 0; i < 110; ++i) {
        double x0 = lcg_unit(&s) * w;
        double y0 = lcg_unit(&s) * h;
        double sp = 35.0 + lcg_unit(&s) * 55.0;
        double rad = 1.4 + lcg_unit(&s) * 3.0;
        double py = fmod(y0 + t * sp, h + 20.0) - 10.0;
        double px = fmod(x0 + sin(t * 0.9 + i) * 24.0 + w, w);
        cairo_set_source_rgba(cr, 0.92, 0.96, 1.0, 0.45 + 0.45 * (rad / 4.4));
        cairo_arc(cr, px, py, rad, 0, 2.0 * M_PI);
        cairo_fill(cr);
    }

    cairo_move_to(cr, 0, h);
    for (int x = 0; x <= w; x += 24) {
        double u = (double)x / w;
        double my = h * (0.78 + 0.05 * sin(u * 7.0) + 0.02 * cos(u * 19.0));
        cairo_line_to(cr, x, my);
    }
    cairo_line_to(cr, w, h);
    cairo_close_path(cr);
    cairo_set_source_rgb(cr, 0.07, 0.10, 0.16);
    cairo_fill(cr);
}

/* 14. Royal Ember Sparks */
static void ss_ember_phoenix(cairo_t *cr, int w, int h, double t) {
    cairo_pattern_t *bg = cairo_pattern_create_linear(0, 0, 0, h);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.03, 0.015, 0.02);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.18, 0.04, 0.02);
    cairo_set_source(cr, bg);
    cairo_paint(cr);
    cairo_pattern_destroy(bg);

    uint32_t s = 8888u;
    for (int i = 0; i < 110; ++i) {
        double x0 = lcg_unit(&s) * w;
        double ph = lcg_unit(&s);
        double sp = 0.15 + lcg_unit(&s) * 0.25;
        double life = fmod(t * sp + ph, 1.0);
        double ey = h * (1.02 - life * 1.06);
        double ex = x0 + sin(t * 2.4 + i) * 32.0;
        double fade = 1.0 - life;
        cairo_set_source_rgba(cr, 1.0, 0.42 + 0.52 * fade, 0.08 + 0.35 * fade, 0.9 * fade);
        cairo_arc(cr, ex, ey, 1.6 + 2.6 * fade, 0, 2.0 * M_PI);
        cairo_fill(cr);
    }
}

/* 15. Obsidian Royal Clock */
static void ss_minimal_clock(cairo_t *cr, int w, int h, double t) {
    cairo_set_source_rgb(cr, 0.02, 0.03, 0.045);
    cairo_paint(cr);

    double drift_x = sin(t * 0.17) * (w * 0.04);
    double drift_y = cos(t * 0.13) * (h * 0.04);
    double cx = w * 0.5 + drift_x, cy = h * 0.48 + drift_y;
    double r = fmin((double)w, (double)h) * 0.26;

    cairo_set_source_rgba(cr, 0.99, 0.76, 0.22, 0.85);
    cairo_set_line_width(cr, 3.0);
    cairo_arc(cr, cx, cy, r, 0, 2.0 * M_PI);
    cairo_stroke(cr);

    for (int k = 0; k < 12; ++k) {
        double a = k * (M_PI / 6.0);
        cairo_set_line_width(cr, (k % 3 == 0) ? 3.5 : 1.5);
        cairo_move_to(cr, cx + cos(a) * r * 0.86, cy + sin(a) * r * 0.86);
        cairo_line_to(cr, cx + cos(a) * r * 0.95, cy + sin(a) * r * 0.95);
        cairo_stroke(cr);
    }

    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    double sec_a = (tm_now.tm_sec + fmod(t, 1.0)) * (M_PI / 30.0) - M_PI * 0.5;
    double min_a = (tm_now.tm_min + tm_now.tm_sec / 60.0) * (M_PI / 30.0) - M_PI * 0.5;
    double hr_a = ((tm_now.tm_hour % 12) + tm_now.tm_min / 60.0) * (M_PI / 6.0) - M_PI * 0.5;

    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_source_rgb(cr, 0.98, 0.98, 0.99);
    cairo_set_line_width(cr, 5.0);
    cairo_move_to(cr, cx, cy);
    cairo_line_to(cr, cx + cos(hr_a) * r * 0.50, cy + sin(hr_a) * r * 0.50);
    cairo_stroke(cr);

    cairo_set_line_width(cr, 3.2);
    cairo_move_to(cr, cx, cy);
    cairo_line_to(cr, cx + cos(min_a) * r * 0.72, cy + sin(min_a) * r * 0.72);
    cairo_stroke(cr);

    cairo_set_source_rgb(cr, 0.99, 0.78, 0.22);
    cairo_set_line_width(cr, 1.8);
    cairo_move_to(cr, cx, cy);
    cairo_line_to(cr, cx + cos(sec_a) * r * 0.82, cy + sin(sec_a) * r * 0.82);
    cairo_stroke(cr);

    cairo_arc(cr, cx, cy, 5.5, 0, 2.0 * M_PI);
    cairo_fill(cr);
}

typedef void (*RenderFn)(cairo_t *cr, int w, int h, double t);

typedef struct {
    const char *id;
    const char *name_en;
    const char *name_ms;
    RenderFn fn;
} ScreensaverDef;

static const ScreensaverDef kScreensavers[] = {
    {"solar-eclipse",   "Solar Eclipse Corona",     "Korona Gerhana Suria",      ss_solar_eclipse},
    {"starfield-warp",  "Hyperspace Starfield",     "Medan Bintang Hiper",       ss_starfield_warp},
    {"aurora-curtains", "Aurora Borealis Curtains", "Tirai Aurora Kutub",        ss_aurora_curtains},
    {"matrix-gold",     "Golden Cipher Rain",       "Hujan Sifer Emas",          ss_matrix_gold},
    {"sakura-drift",    "Moonlit Sakura Drift",     "Sakura Bulan Mengambang",   ss_sakura_drift},
    {"ocean-caustics",  "Bioluminescent Abyss",     "Lautan Dalam Bercahaya",    ss_ocean_caustics},
    {"cosmic-nebula",   "Orchid Cosmic Nebula",     "Nebula Kosmik Orkid",       ss_cosmic_nebula},
    {"firefly-forest",  "Emerald Firefly Glade",    "Rimba Kelip-Kelip Zamrud",  ss_firefly_forest},
    {"synthwave-drive", "Neon Synthwave Drive",     "Lebuhraya Neon Synthwave",  ss_synthwave_drive},
    {"solar-orrery",    "Celestial Solar Orrery",   "Orbit Sistem Suria",        ss_solar_orrery},
    {"geometric-prism", "Sacred Prism Mandala",     "Mandala Prisma Kristal",    ss_geometric_prism},
    {"liquid-plasma",   "Molten Aurora Waves",      "Ombak Aurora Emas",         ss_liquid_plasma},
    {"snowfall-pine",   "Nordic Winter Snowfall",   "Salji Musim Sejuk Nordik",  ss_snowfall_pine},
    {"ember-phoenix",   "Royal Ember Sparks",       "Percikan Bara Diraja",      ss_ember_phoenix},
    {"minimal-clock",   "Obsidian Royal Clock",     "Jam Diraja Obsidian",       ss_minimal_clock},
};

static const size_t kNumScreensavers = sizeof(kScreensavers) / sizeof(kScreensavers[0]);

static int find_screensaver_idx(const char *id) {
    if (!id || !id[0]) return 0;
    for (size_t i = 0; i < kNumScreensavers; ++i) {
        if (ci_eq(id, kScreensavers[i].id)) return (int)i;
    }
    return 0;
}

static void draw_clock_overlay(cairo_t *cr, int w, int h, double t) {
    (void)w;
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char tbuf[32], dbuf[64];
    strftime(tbuf, sizeof(tbuf), "%H:%M", &tm_now);
    strftime(dbuf, sizeof(dbuf), "%a, %d %b %Y", &tm_now);

    double ox = 36.0 + 18.0 * (0.5 + 0.5 * sin(t * 0.11));
    double oy = h - 76.0 - 12.0 * (0.5 + 0.5 * cos(t * 0.09));

    cairo_select_font_face(cr, "Liberation Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 42.0);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.45);
    cairo_move_to(cr, ox + 2.0, oy + 2.0);
    cairo_show_text(cr, tbuf);
    cairo_set_source_rgba(cr, 0.99, 0.94, 0.78, 0.92);
    cairo_move_to(cr, ox, oy);
    cairo_show_text(cr, tbuf);

    cairo_set_font_size(cr, 14.0);
    cairo_set_source_rgba(cr, 0.98, 0.78, 0.28, 0.88);
    cairo_move_to(cr, ox + 2.0, oy + 22.0);
    cairo_show_text(cr, dbuf);
}

static void draw_preview_hint(cairo_t *cr, int w, int h, const char *title) {
    char msg[160];
    snprintf(msg, sizeof(msg), "%s  |  Move mouse or press any key to exit  (UniCore OS)", title);
    cairo_select_font_face(cr, "Liberation Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 13.0);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, msg, &ext);
    double bx = (w - ext.width) * 0.5 - 16.0;
    double by = h - 42.0;
    cairo_set_source_rgba(cr, 0.03, 0.04, 0.07, 0.72);
    cairo_rectangle(cr, bx, by, ext.width + 32.0, 28.0);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, 0.99, 0.84, 0.36, 0.92);
    cairo_move_to(cr, bx + 16.0, by + 18.5);
    cairo_show_text(cr, msg);
}

static void render_screensaver(cairo_t *cr, int w, int h, int idx, double t, int show_clock, int preview_hint) {
    if (idx < 0 || (size_t)idx >= kNumScreensavers) idx = 0;
    kScreensavers[idx].fn(cr, w, h, t);
    if (show_clock) draw_clock_overlay(cr, w, h, t);
    if (preview_hint) draw_preview_hint(cr, w, h, kScreensavers[idx].name_en);
}

static int render_ppm_headless(const char *path, int idx, int frame, int w, int h, int show_clock) {
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(surf);
    render_screensaver(cr, w, h, idx, (double)frame / 30.0, show_clock, 0);
    cairo_destroy(cr);
    cairo_surface_flush(surf);

    const uint8_t *data = cairo_image_surface_get_data(surf);
    int stride = cairo_image_surface_get_stride(surf);
    FILE *f = fopen(path, "wb");
    if (!f) {
        cairo_surface_destroy(surf);
        return -1;
    }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    uint8_t *row = (uint8_t *)malloc((size_t)w * 3u);
    if (!row) {
        fclose(f);
        cairo_surface_destroy(surf);
        return -1;
    }
    for (int y = 0; y < h; ++y) {
        const uint32_t *src = (const uint32_t *)(data + (size_t)y * (size_t)stride);
        for (int x = 0; x < w; ++x) {
            uint32_t px = src[x];
            row[x * 3 + 0] = (uint8_t)((px >> 16) & 0xFFu);
            row[x * 3 + 1] = (uint8_t)((px >> 8) & 0xFFu);
            row[x * 3 + 2] = (uint8_t)(px & 0xFFu);
        }
        fwrite(row, 1, (size_t)w * 3u, f);
    }
    free(row);
    fclose(f);
    cairo_surface_destroy(surf);
    return 0;
}

typedef struct {
    GtkWidget *window;
    GtkWidget *area;
    int idx;
    int show_clock;
    int preview_mode;
    double duration_sec;
    struct timespec start_ts;
    int has_init_ptr;
    double init_x;
    double init_y;
} AppState;

static double elapsed_sec(const AppState *st) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)(now.tv_sec - st->start_ts.tv_sec)
         + (double)(now.tv_nsec - st->start_ts.tv_nsec) * 1e-9;
}

static gboolean on_draw_area(GtkWidget *widget, cairo_t *cr, gpointer data) {
    AppState *st = (AppState *)data;
    int w = gtk_widget_get_allocated_width(widget);
    int h = gtk_widget_get_allocated_height(widget);
    if (w < 16) w = 1280;
    if (h < 16) h = 800;
    render_screensaver(cr, w, h, st->idx, elapsed_sec(st), st->show_clock, st->preview_mode);
    return FALSE;
}

static gboolean on_tick(gpointer data) {
    AppState *st = (AppState *)data;
    if (g_sig_stop) {
        gtk_main_quit();
        return G_SOURCE_REMOVE;
    }
    double t = elapsed_sec(st);
    if (st->duration_sec > 0.0 && t >= st->duration_sec) {
        gtk_main_quit();
        return G_SOURCE_REMOVE;
    }
    gtk_widget_queue_draw(st->area);
    return G_SOURCE_CONTINUE;
}

static gboolean on_input_exit(GtkWidget *widget, GdkEvent *ev, gpointer data) {
    (void)widget;
    AppState *st = (AppState *)data;
    if (ev->type == GDK_MOTION_NOTIFY) {
        GdkEventMotion *me = (GdkEventMotion *)ev;
        double grace = st->preview_mode ? 0.55 : 0.30;
        if (elapsed_sec(st) < grace) return FALSE;
        if (!st->has_init_ptr) {
            st->has_init_ptr = 1;
            st->init_x = me->x;
            st->init_y = me->y;
            return FALSE;
        }
        if (hypot(me->x - st->init_x, me->y - st->init_y) < 12.0) return FALSE;
    }
    gtk_main_quit();
    return TRUE;
}

static void on_realize_hide_cursor(GtkWidget *widget, gpointer data) {
    (void)data;
    GdkWindow *gw = gtk_widget_get_window(widget);
    if (!gw) return;
    GdkDisplay *dpy = gdk_window_get_display(gw);
    GdkCursor *cur = gdk_cursor_new_for_display(dpy, GDK_BLANK_CURSOR);
    gdk_window_set_cursor(gw, cur);
    if (cur) g_object_unref(cur);
}

static void enforce_single_instance(char *pid_buf, size_t pid_sz) {
    snprintf(pid_buf, pid_sz, "/tmp/unicore-screensaver-%u.pid", (unsigned)getuid());
    FILE *rf = fopen(pid_buf, "r");
    if (rf) {
        long old_pid = 0;
        if (fscanf(rf, "%ld", &old_pid) == 1 && old_pid > 1 && old_pid != (long)getpid()) {
            kill((pid_t)old_pid, SIGTERM);
            struct timespec wait_ts = {0, 60000000L};
            nanosleep(&wait_ts, NULL);
        }
        fclose(rf);
    }
    FILE *wf = fopen(pid_buf, "w");
    if (wf) {
        fprintf(wf, "%ld\n", (long)getpid());
        fclose(wf);
    }
}

int main(int argc, char **argv) {
    const char *id = "solar-eclipse";
    const char *render_ppm = NULL;
    int render_frame = 30;
    int render_w = 1280;
    int render_h = 800;
    int show_clock = 0;
    int preview_mode = 0;
    double duration_sec = 0.0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--check") == 0) {
            printf("{\"screensaver\":\"ok\",\"os\":\"UniCore OS\",\"count\":%zu,\"default\":\"solar-eclipse\"}\n",
                   kNumScreensavers);
            return 0;
        } else if (strcmp(argv[i], "--list") == 0) {
            for (size_t k = 0; k < kNumScreensavers; ++k) {
                printf("%s|%s|%s\n", kScreensavers[k].id, kScreensavers[k].name_en, kScreensavers[k].name_ms);
            }
            return 0;
        } else if (strcmp(argv[i], "--id") == 0 && i + 1 < argc) {
            id = argv[++i];
        } else if (strcmp(argv[i], "--render-ppm") == 0 && i + 1 < argc) {
            render_ppm = argv[++i];
        } else if (strcmp(argv[i], "--frame") == 0 && i + 1 < argc) {
            render_frame = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
            render_w = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
            render_h = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--clock") == 0) {
            show_clock = 1;
        } else if (strcmp(argv[i], "--preview") == 0) {
            preview_mode = 1;
            if (duration_sec <= 0.0) duration_sec = 12.0;
        } else if (strcmp(argv[i], "--idle") == 0) {
            preview_mode = 0;
        } else if (strcmp(argv[i], "--duration") == 0 && i + 1 < argc) {
            duration_sec = atof(argv[++i]);
        }
    }

    int idx = find_screensaver_idx(id);
    if (render_ppm) {
        if (render_w < 320 || render_w > 4096) render_w = 1280;
        if (render_h < 240 || render_h > 2160) render_h = 800;
        if (render_ppm_headless(render_ppm, idx, render_frame, render_w, render_h, show_clock) != 0) {
            fprintf(stderr, "Failed writing screensaver PPM: %s\n", render_ppm);
            return 1;
        }
        printf("{\"screensaver\":\"ppm_ok\",\"os\":\"UniCore OS\",\"id\":\"%s\",\"width\":%d,\"height\":%d,\"frame\":%d}\n",
               kScreensavers[idx].id, render_w, render_h, render_frame);
        return 0;
    }

    signal(SIGTERM, on_posix_sig);
    signal(SIGINT, on_posix_sig);
    signal(SIGHUP, on_posix_sig);

    char pid_path[128] = {0};
    enforce_single_instance(pid_path, sizeof(pid_path));
    setenv("GDK_BACKEND", "wayland", 0);
    gtk_init(&argc, &argv);

    if (!gtk_layer_is_supported()) {
        fprintf(stderr, "unicore-screensaver: wlr-layer-shell unavailable, exiting cleanly.\n");
        if (pid_path[0]) unlink(pid_path);
        return 0;
    }

    AppState st = {0};
    st.idx = idx;
    st.show_clock = show_clock;
    st.preview_mode = preview_mode;
    st.duration_sec = duration_sec;
    clock_gettime(CLOCK_MONOTONIC, &st.start_ts);

    st.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(st.window), "UniCore Screensaver");
    gtk_window_set_decorated(GTK_WINDOW(st.window), FALSE);
    gtk_widget_add_events(st.window,
                          GDK_KEY_PRESS_MASK | GDK_BUTTON_PRESS_MASK | GDK_POINTER_MOTION_MASK | GDK_TOUCH_MASK);

    gtk_layer_init_for_window(GTK_WINDOW(st.window));
    gtk_layer_set_layer(GTK_WINDOW(st.window), GTK_LAYER_SHELL_LAYER_OVERLAY);
    gtk_layer_set_namespace(GTK_WINDOW(st.window), "unicore-screensaver");
    gtk_layer_set_exclusive_zone(GTK_WINDOW(st.window), -1);
    gtk_layer_set_keyboard_mode(GTK_WINDOW(st.window), GTK_LAYER_SHELL_KEYBOARD_MODE_EXCLUSIVE);
    gtk_layer_set_anchor(GTK_WINDOW(st.window), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(st.window), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(st.window), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(st.window), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);

    st.area = gtk_drawing_area_new();
    gtk_container_add(GTK_CONTAINER(st.window), st.area);
    g_signal_connect(st.area, "draw", G_CALLBACK(on_draw_area), &st);
    g_signal_connect(st.window, "realize", G_CALLBACK(on_realize_hide_cursor), NULL);
    g_signal_connect(st.window, "key-press-event", G_CALLBACK(on_input_exit), &st);
    g_signal_connect(st.window, "button-press-event", G_CALLBACK(on_input_exit), &st);
    g_signal_connect(st.window, "motion-notify-event", G_CALLBACK(on_input_exit), &st);
    g_signal_connect(st.window, "touch-event", G_CALLBACK(on_input_exit), &st);
    g_signal_connect(st.window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    guint timer_id = g_timeout_add(42, on_tick, &st);
    gtk_widget_show_all(st.window);
    gtk_main();
    g_source_remove(timer_id);
    if (pid_path[0]) unlink(pid_path);
    return 0;
}
