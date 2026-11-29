/*
 * UniCore OS Native 30 FPS Animated Framebuffer Boot Splash (/sbin/unicore-bootsplash)
 * Developed by Raja Zahidi bin Raja Abdullah <rajazahidi@aol.com>
 *
 * Pure C11, zero external libraries beyond -lm (compiles to ~42 KB static musl binary).
 * Works across Legacy BIOS (vesafb), UEFI (efifb/simpledrm), and KMS DRM fbdev emulation
 * at any resolution (640x480 .. 3840x2160) and 16/24/32-bpp pixel format.
 *
 * Original Visual Identity (#4 Solar Eclipse Corona — Sovereign Edition):
 *   - Deep royal obsidian (#05080b) canvas with warm golden solar halo
 *   - Luminous 24k golden corona ring + orbiting progress comet arc
 *   - Smooth-sliding obsidian eclipse disc revealing totality & etched gold 'U' crest
 *   - Sparkling 1-o'clock 4-point diamond ring star flare
 *   - Crisp "UniCore OS" wordmark and subtle "BY RAJA ZAHIDI" attribution
 *   - Supports --mode update --progress <0..100> --label <text> for OS upgrade splash
 *   - Silky 30 FPS molten amber-to-champagne-gold kinetic aurora progress bar
 *   - Consumes 0 MB RAM after exit (clean SIGTERM handoff right before compositor starts)
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifdef __linux__
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static volatile sig_atomic_t g_stop = 0;

static void handle_sig(int sig) {
    (void)sig;
    g_stop = 1;
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline uint8_t to_u8(float v) {
    int iv = (int)(v + 0.5f);
    return (uint8_t)(iv < 0 ? 0 : (iv > 255 ? 255 : iv));
}

static inline float sdf_round_box(float x, float y, float cx, float cy, float hx, float hy, float r) {
    float qx = fabsf(x - cx) - (hx - r);
    float qy = fabsf(y - cy) - (hy - r);
    float mx = qx > 0.0f ? qx : 0.0f;
    float my = qy > 0.0f ? qy : 0.0f;
    float outside = sqrtf(mx * mx + my * my);
    float inside = fminf(fmaxf(qx, qy), 0.0f);
    return outside + inside - r;
}

/* Distance to a line segment (used for the etched champagne-gold 'U' monogram) */
static float sdf_segment(float x, float y, float ax, float ay, float bx, float by, float rad) {
    float pax = x - ax, pay = y - ay;
    float bax = bx - ax, bay = by - ay;
    float denom = bax * bax + bay * bay;
    float h = denom > 1e-6f ? clampf((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
    float dx = pax - bax * h;
    float dy = pay - bay * h;
    return sqrtf(dx * dx + dy * dy) - rad;
}

/* Crisp 5x7 bitmap font for "UniCore OS", update status labels & "BY RAJA ZAHIDI" */
typedef struct {
    char ch;
    const char *rows[7];
} Glyph5x7;

static const Glyph5x7 kFont[] = {
    {'A', {"01110", "10001", "10001", "11111", "10001", "10001", "10001"}},
    {'B', {"11110", "10001", "10001", "11110", "10001", "10001", "11110"}},
    {'C', {"01111", "10000", "10000", "10000", "10000", "10000", "01111"}},
    {'D', {"11110", "10001", "10001", "10001", "10001", "10001", "11110"}},
    {'E', {"11111", "10000", "10000", "11110", "10000", "10000", "11111"}},
    {'F', {"11111", "10000", "10000", "11110", "10000", "10000", "10000"}},
    {'G', {"01111", "10000", "10000", "10111", "10001", "10001", "01110"}},
    {'H', {"10001", "10001", "10001", "11111", "10001", "10001", "10001"}},
    {'I', {"01110", "00100", "00100", "00100", "00100", "00100", "01110"}},
    {'J', {"00111", "00010", "00010", "00010", "10010", "10010", "01100"}},
    {'K', {"10001", "10010", "10100", "11000", "10100", "10010", "10001"}},
    {'L', {"10000", "10000", "10000", "10000", "10000", "10000", "11111"}},
    {'M', {"10001", "11011", "10101", "10101", "10001", "10001", "10001"}},
    {'N', {"10001", "11001", "10101", "10011", "10001", "10001", "10001"}},
    {'O', {"01110", "10001", "10001", "10001", "10001", "10001", "01110"}},
    {'P', {"11110", "10001", "10001", "11110", "10000", "10000", "10000"}},
    {'R', {"11110", "10001", "10001", "11110", "10100", "10010", "10001"}},
    {'S', {"01111", "10000", "10000", "01110", "00001", "00001", "11110"}},
    {'T', {"11111", "00100", "00100", "00100", "00100", "00100", "00100"}},
    {'U', {"10001", "10001", "10001", "10001", "10001", "10001", "01110"}},
    {'V', {"10001", "10001", "10001", "10001", "10001", "01010", "00100"}},
    {'W', {"10001", "10001", "10001", "10101", "10101", "11011", "10001"}},
    {'X', {"10001", "10001", "01010", "00100", "01010", "10001", "10001"}},
    {'Y', {"10001", "10001", "01010", "00100", "00100", "00100", "00100"}},
    {'Z', {"11111", "00001", "00010", "00100", "01000", "10000", "11111"}},
    {'a', {"00000", "00000", "01110", "00001", "01111", "10001", "01111"}},
    {'b', {"10000", "10000", "11110", "10001", "10001", "10001", "11110"}},
    {'c', {"00000", "00000", "01110", "10000", "10000", "10000", "01110"}},
    {'d', {"00001", "00001", "01111", "10001", "10001", "10001", "01111"}},
    {'e', {"00000", "00000", "01110", "10001", "11111", "10000", "01110"}},
    {'f', {"00110", "01001", "01000", "11100", "01000", "01000", "01000"}},
    {'g', {"00000", "01111", "10001", "01111", "00001", "10001", "01110"}},
    {'h', {"10000", "10000", "11110", "10001", "10001", "10001", "10001"}},
    {'i', {"00100", "00000", "01100", "00100", "00100", "00100", "01110"}},
    {'k', {"10000", "10000", "10010", "10100", "11000", "10100", "10010"}},
    {'l', {"01100", "00100", "00100", "00100", "00100", "00100", "01110"}},
    {'m', {"00000", "00000", "11010", "10101", "10101", "10001", "10001"}},
    {'n', {"00000", "00000", "11110", "10001", "10001", "10001", "10001"}},
    {'o', {"00000", "00000", "01110", "10001", "10001", "10001", "01110"}},
    {'p', {"00000", "11110", "10001", "11110", "10000", "10000", "10000"}},
    {'r', {"00000", "00000", "10110", "11001", "10000", "10000", "10000"}},
    {'s', {"00000", "00000", "01111", "10000", "01110", "00001", "11110"}},
    {'t', {"00100", "00100", "01110", "00100", "00100", "00101", "00010"}},
    {'u', {"00000", "00000", "10001", "10001", "10001", "10011", "01101"}},
    {'v', {"00000", "00000", "10001", "10001", "10001", "01010", "00100"}},
    {'w', {"00000", "00000", "10001", "10001", "10101", "10101", "01010"}},
    {'y', {"00000", "10001", "10001", "01111", "00001", "10001", "01110"}},
    {'0', {"01110", "10011", "10101", "10101", "11001", "10001", "01110"}},
    {'1', {"00100", "01100", "00100", "00100", "00100", "00100", "01110"}},
    {'2', {"01110", "10001", "00001", "00110", "01000", "10000", "11111"}},
    {'3', {"11110", "00001", "00001", "01110", "00001", "00001", "11110"}},
    {'4', {"00010", "00110", "01010", "10010", "11111", "00010", "00010"}},
    {'5', {"11111", "10000", "11110", "00001", "00001", "10001", "01110"}},
    {'6', {"01110", "10000", "10000", "11110", "10001", "10001", "01110"}},
    {'7', {"11111", "00001", "00010", "00100", "01000", "01000", "01000"}},
    {'8', {"01110", "10001", "10001", "01110", "10001", "10001", "01110"}},
    {'9', {"01110", "10001", "10001", "01111", "00001", "00001", "01110"}},
    {'.', {"00000", "00000", "00000", "00000", "00000", "01100", "01100"}},
    {'%', {"11001", "11010", "00010", "00100", "01000", "01011", "10011"}},
    {'-', {"00000", "00000", "00000", "11111", "00000", "00000", "00000"}},
    {'/', {"00001", "00010", "00010", "00100", "01000", "01000", "10000"}},
    {':', {"00000", "01100", "01100", "00000", "01100", "01100", "00000"}},
    {'!', {"00100", "00100", "00100", "00100", "00100", "00000", "00100"}},
    {' ', {"00000", "00000", "00000", "00000", "00000", "00000", "00000"}},
};

enum SplashMode {
    SPLASH_BOOT = 0,
    SPLASH_UPDATE = 1,
};

typedef struct {
    int mode;
    int progress;
    const char *label;
} SplashOpts;

static const Glyph5x7 *find_glyph(char c) {
    for (size_t i = 0; i < sizeof(kFont) / sizeof(kFont[0]); ++i) {
        if (kFont[i].ch == c) return &kFont[i];
    }
    return &kFont[sizeof(kFont) / sizeof(kFont[0]) - 1];
}

typedef struct {
    int w;
    int h;
    uint8_t *rgb;
} Canvas;

static void canvas_blend_px(Canvas *c, int x, int y, uint8_t r, uint8_t g, uint8_t b, float a) {
    if (x < 0 || x >= c->w || y < 0 || y >= c->h || a <= 0.001f) return;
    uint8_t *p = c->rgb + ((size_t)y * (size_t)c->w + (size_t)x) * 3u;
    if (a >= 0.999f) {
        p[0] = r; p[1] = g; p[2] = b;
    } else {
        float inv = 1.0f - a;
        p[0] = to_u8((float)p[0] * inv + (float)r * a);
        p[1] = to_u8((float)p[1] * inv + (float)g * a);
        p[2] = to_u8((float)p[2] * inv + (float)b * a);
    }
}

/* Signed distance to etched 'U' monogram centered around (ux, uy) */
static float sdf_etched_u(float x, float y, float ux, float uy, float scale) {
    float hw = 15.5f * scale;
    float top_y = uy - 14.5f * scale;
    float arc_y = uy + 3.5f * scale;
    float rad = 2.1f * scale;

    float d_left = sdf_segment(x, y, ux - hw, top_y, ux - hw, arc_y, rad);
    float d_right = sdf_segment(x, y, ux + hw, top_y, ux + hw, arc_y, rad);
    float d = d_left < d_right ? d_left : d_right;

    if (y >= arc_y) {
        float adx = x - ux;
        float ady = y - arc_y;
        float d_arc = fabsf(sqrtf(adx * adx + ady * ady) - hw) - rad;
        if (d_arc < d) d = d_arc;
    }
    return d;
}

/* Draw the #4 Solar Eclipse Corona (Sovereign Golden Eclipse + Diamond Flare + Etched U) */
static void draw_unicore_emblem(Canvas *c, float cx, float cy, float scale, float t_sec, const SplashOpts *opts) {
    float glow_rad = 195.0f * scale;
    int x0 = (int)(cx - glow_rad); if (x0 < 0) x0 = 0;
    int x1 = (int)(cx + glow_rad); if (x1 >= c->w) x1 = c->w - 1;
    int y0 = (int)(cy - glow_rad); if (y0 < 0) y0 = 0;
    int y1 = (int)(cy + glow_rad); if (y1 >= c->h) y1 = c->h - 1;

    float slide = clampf(t_sec / 0.70f, 0.0f, 1.0f);
    float ease = (opts && opts->mode == SPLASH_UPDATE) ? 1.0f : (1.0f - powf(1.0f - slide, 3.0f));
    float pulse = 0.5f + 0.5f * sinf(t_sec * 2.5f);

    float R_ring = 54.0f * scale;
    float R_eff = R_ring * (1.0f + 0.025f * sinf(t_sec * 2.5f));
    float R_arc = 63.0f * scale;
    float R_disc = 51.5f * scale;
    float disc_cx = cx - 34.0f * scale * (1.0f - ease);

    /* Orbiting luminous progress comet arc angle [0 .. 2*PI) */
    float arc_head = fmodf(t_sec * 1.55f + 0.9f, 2.0f * (float)M_PI);
    float arc_len = 2.05f; /* ~117 degrees */
    float upd_frac = (opts && opts->mode == SPLASH_UPDATE)
        ? clampf((float)opts->progress / 100.0f, 0.0f, 1.0f)
        : 0.0f;

    /* 1-o'clock Diamond Ring Star Flare coordinates */
    float fx_star = cx + R_eff * 0.72f;
    float fy_star = cy - R_eff * 0.69f;
    float flare_amp = (0.82f + 0.18f * sinf(t_sec * 3.4f)) * ease;

    for (int y = y0; y <= y1; ++y) {
        float fy = (float)y;
        uint8_t *row = c->rgb + (size_t)y * (size_t)c->w * 3u;
        for (int x = x0; x <= x1; ++x) {
            float fx = (float)x;
            float dx = fx - cx;
            float dy = fy - cy;
            float dist = sqrtf(dx * dx + dy * dy);

            /* 1. Royal obsidian void (#05080b) + warm golden solar halo */
            float r = 5.0f, g = 8.0f, b = 11.0f;
            if (dist < glow_rad) {
                float u = 1.0f - dist / glow_rad;
                float g3 = u * u * u * (0.80f + 0.20f * pulse);
                /* Boost glow smoothly near the golden corona ring & 1-o'clock diamond */
                float ring_dist = fabsf(dist - R_eff);
                float ring_aura = expf(-(ring_dist * ring_dist) / (260.0f * scale * scale));
                r += 110.0f * g3 + 125.0f * ring_aura * ease;
                g += 72.0f  * g3 + 82.0f  * ring_aura * ease;
                b += 16.0f  * g3 + 14.0f  * ring_aura * ease;
            }

            /* 2. Luminous 24k Golden Corona Ring */
            float d_ring = fabsf(dist - R_eff) - 2.2f * scale;
            if (d_ring < 1.5f) {
                float a = clampf(0.55f - d_ring * 0.75f, 0.0f, 1.0f);
                float rim_g = expf(-fabsf(dist - R_eff) / (4.5f * scale));
                float cr = 248.0f + 7.0f * rim_g;
                float cg = 190.0f + 50.0f * rim_g;
                float cb = 44.0f  + 110.0f * rim_g;
                r = r * (1.0f - a) + cr * a;
                g = g * (1.0f - a) + cg * a;
                b = b * (1.0f - a) + cb * a;
            }

            /* 3. Orbiting Champagne-Gold Progress Comet Arc (or deterministic update progress ring) */
            float d_orbit = fabsf(dist - R_arc) - 1.9f * scale;
            if (d_orbit < 6.0f * scale) {
                if (opts && opts->mode == SPLASH_UPDATE && upd_frac > 0.001f) {
                    float ang = atan2f(dy, dx) + 0.5f * (float)M_PI; /* 0 at 12 o'clock clockwise */
                    if (ang < 0.0f) ang += 2.0f * (float)M_PI;
                    if (ang <= upd_frac * 2.0f * (float)M_PI) {
                        float t_pos = ang / (upd_frac * 2.0f * (float)M_PI);
                        float a = clampf(0.55f - d_orbit * 0.8f, 0.0f, 1.0f);
                        float cr = 235.0f + 20.0f * t_pos;
                        float cg = 175.0f + 72.0f * t_pos;
                        float cb = 45.0f + 160.0f * t_pos;
                        r = r * (1.0f - a) + cr * a;
                        g = g * (1.0f - a) + cg * a;
                        b = b * (1.0f - a) + cb * a;
                    }
                } else {
                    float ang = atan2f(dy, dx);
                    if (ang < 0.0f) ang += 2.0f * (float)M_PI;
                    /* Angular distance behind arc_head in [0 .. 2*PI) */
                    float behind = arc_head - ang;
                    if (behind < 0.0f) behind += 2.0f * (float)M_PI;
                    if (behind <= arc_len) {
                        float t_trail = 1.0f - (behind / arc_len);
                        float intensity = powf(t_trail, 1.65f);
                        float a = clampf(0.55f - d_orbit * 0.8f, 0.0f, 1.0f) * intensity;
                        float cr = 245.0f + 10.0f * t_trail;
                        float cg = 180.0f + 72.0f * t_trail;
                        float cb = 48.0f  + 195.0f * t_trail;
                        r = r * (1.0f - a) + cr * a;
                        g = g * (1.0f - a) + cg * a;
                        b = b * (1.0f - a) + cb * a;
                    }
                }
            }

            /* 4. Sliding Obsidian Eclipse Disc masking center */
            float ddx = fx - disc_cx;
            float d_disc = sqrtf(ddx * ddx + dy * dy) - R_disc;
            if (d_disc < 1.2f) {
                float mask_a = clampf(0.5f - d_disc * 0.85f, 0.0f, 1.0f);
                /* Obsidian void inside eclipse with ultra-faint warm amber inner rim */
                float inner_rim = expf(-fmaxf(-d_disc, 0.0f) / (3.2f * scale)) * 0.14f;
                float dr = 5.0f + 110.0f * inner_rim;
                float dg = 8.0f + 76.0f  * inner_rim;
                float db = 11.0f + 14.0f * inner_rim;

                /* Etched Champagne-Gold 'U' Monogram inside totality */
                float d_u = sdf_etched_u(fx, fy, disc_cx, cy, scale);
                if (d_u < 1.2f) {
                    float ua = clampf(0.5f - d_u * 0.85f, 0.0f, 1.0f) * (0.28f + 0.72f * ease);
                    dr = dr * (1.0f - ua) + 252.0f * ua;
                    dg = dg * (1.0f - ua) + 211.0f * ua;
                    db = db * (1.0f - ua) + 92.0f  * ua;
                }

                r = r * (1.0f - mask_a) + dr * mask_a;
                g = g * (1.0f - mask_a) + dg * mask_a;
                b = b * (1.0f - mask_a) + db * mask_a;
            }

            /* 5. Sparkling 1-o'clock Diamond Ring Star Flare (additive glow + crisp 4-point rays) */
            float sx = fx - fx_star;
            float sy = fy - fy_star;
            float sd = sqrtf(sx * sx + sy * sy);
            if (sd < 34.0f * scale && flare_amp > 0.01f) {
                float nsx = sx / scale;
                float nsy = sy / scale;
                float core = expf(-(sd * sd) / (24.0f * scale * scale));
                float ray_h = expf(-fabsf(nsy) * 0.85f) * expf(-fabsf(nsx) * 0.13f);
                float ray_v = expf(-fabsf(nsx) * 0.85f) * expf(-fabsf(nsy) * 0.13f);
                float d1 = fabsf(nsx - nsy) * 0.707f;
                float d2 = fabsf(nsx + nsy) * 0.707f;
                float ray_d = (expf(-d1 * 1.15f) + expf(-d2 * 1.15f)) * expf(-sd / (11.0f * scale)) * 0.45f;
                float star = clampf((core + (ray_h + ray_v) * 0.88f + ray_d) * flare_amp, 0.0f, 1.35f);
                r = clampf(r + 255.0f * star, 0.0f, 255.0f);
                g = clampf(g + 244.0f * star, 0.0f, 255.0f);
                b = clampf(b + 195.0f * star, 0.0f, 255.0f);
            }

            uint8_t *px = row + (size_t)x * 3u;
            px[0] = to_u8(r);
            px[1] = to_u8(g);
            px[2] = to_u8(b);
        }
    }
}

static void draw_wordmark(Canvas *c, const char *text, int cx, int y0, int px_scale, uint8_t r, uint8_t g, uint8_t b) {
    if (px_scale < 1) px_scale = 1;
    int len = (int)strlen(text);
    int gw = 5 * px_scale;
    int gap = 2 * px_scale;
    int total_w = len * gw + (len > 1 ? (len - 1) * gap : 0);
    int x0 = cx - total_w / 2;

    for (int i = 0; i < len; ++i) {
        const Glyph5x7 *gl = find_glyph(text[i]);
        int gx = x0 + i * (gw + gap);
        for (int ry = 0; ry < 7; ++ry) {
            for (int rx = 0; rx < 5; ++rx) {
                if (gl->rows[ry][rx] != '1') continue;
                for (int dy = 0; dy < px_scale; ++dy) {
                    for (int dx = 0; dx < px_scale; ++dx) {
                        canvas_blend_px(c, gx + rx * px_scale + dx, y0 + ry * px_scale + dy, r, g, b, 1.0f);
                    }
                }
            }
        }
    }
}

/* Molten amber-to-champagne-gold kinetic aurora progress bar (or deterministic fill in update mode) */
static void draw_progress_wave(Canvas *c, float cx, float cy, float bar_w, float bar_h, float t_sec, const SplashOpts *opts) {
    float hx = bar_w * 0.5f;
    float hy = bar_h * 0.5f;
    float rad = hy;
    int pad = 10;
    int x0 = (int)(cx - hx - (float)pad); if (x0 < 0) x0 = 0;
    int x1 = (int)(cx + hx + (float)pad); if (x1 >= c->w) x1 = c->w - 1;
    int y0 = (int)(cy - hy - (float)pad); if (y0 < 0) y0 = 0;
    int y1 = (int)(cy + hy + (float)pad); if (y1 >= c->h) y1 = c->h - 1;

    int is_upd = (opts && opts->mode == SPLASH_UPDATE && opts->progress >= 0);
    float upd_frac = is_upd ? clampf((float)opts->progress / 100.0f, 0.0f, 1.0f) : 0.0f;
    float sweep = is_upd ? upd_frac : (0.5f + 0.42f * sinf(t_sec * 2.2f));
    float comet_x = (cx - hx) + sweep * bar_w;
    float comet_sigma = bar_w * 0.24f;

    for (int y = y0; y <= y1; ++y) {
        float fy = (float)y;
        uint8_t *row = c->rgb + (size_t)y * (size_t)c->w * 3u;
        for (int x = x0; x <= x1; ++x) {
            float fx = (float)x;
            float r = 5.0f, g = 8.0f, b = 11.0f;

            float gdx = (fx - comet_x) / (comet_sigma * 1.25f);
            float gdy = (fy - cy) / (hy + 7.0f);
            float halo = expf(-(gdx * gdx + gdy * gdy) * 1.8f);
            r += 72.0f * halo;
            g += 52.0f * halo;
            b += 14.0f * halo;

            float d = sdf_round_box(fx, fy, cx, cy, hx, hy, rad);
            if (d < 1.2f) {
                float a = clampf(0.5f - d * 0.85f, 0.0f, 1.0f);
                /* Dark obsidian-amber track */
                float tr = 31.0f, tg = 26.0f, tb = 18.0f;
                /* Molten amber -> 24k gold -> champagne-white highlight */
                float gold_tip = clampf((fx - (cx - hx)) / bar_w, 0.0f, 1.0f);
                float inten;
                if (is_upd) {
                    float edge_aa = clampf((comet_x - fx) * 0.5f + 0.5f, 0.0f, 1.0f);
                    float pulse = 0.88f + 0.12f * sinf(t_sec * 3.0f - gold_tip * 6.0f);
                    inten = edge_aa * pulse;
                } else {
                    float cd = (fx - comet_x) / comet_sigma;
                    inten = expf(-cd * cd * 2.2f);
                }
                float cr = 217.0f * (1.0f - gold_tip) + 254.0f * gold_tip;
                float cg = 119.0f * (1.0f - gold_tip) + 240.0f * gold_tip;
                float cb = 6.0f   * (1.0f - gold_tip) + 138.0f * gold_tip;
                float fr = tr * (1.0f - inten) + cr * inten;
                float fg = tg * (1.0f - inten) + cg * inten;
                float fb = tb * (1.0f - inten) + cb * inten;
                r = r * (1.0f - a) + fr * a;
                g = g * (1.0f - a) + fg * a;
                b = b * (1.0f - a) + fb * a;
            }

            uint8_t *px = row + (size_t)x * 3u;
            px[0] = to_u8(r);
            px[1] = to_u8(g);
            px[2] = to_u8(b);
        }
    }
}

static void draw_labels(Canvas *c, float cx, float scale, float emblem_cy, float bar_cy, const SplashOpts *opts) {
    int text_scale = (int)(2.8f * scale + 0.5f);
    if (text_scale < 2) text_scale = 2;
    int text_y = (int)(emblem_cy + 88.0f * scale);
    draw_wordmark(c, "UniCore OS", (int)cx, text_y, text_scale, 248, 250, 252);

    if (opts && opts->mode == SPLASH_UPDATE) {
        char upd_buf[128];
        const char *lbl = (opts->label && opts->label[0]) ? opts->label : "Updating System...";
        snprintf(upd_buf, sizeof(upd_buf), "%s %d%%", lbl, opts->progress);
        int lbl_scale = (int)(1.5f * scale + 0.5f);
        if (lbl_scale < 1) lbl_scale = 1;
        int lbl_y = (int)(bar_cy + 18.0f * scale);
        draw_wordmark(c, upd_buf, (int)cx, lbl_y, lbl_scale, 254, 240, 138);
    }

    int sub_scale = (int)(1.4f * scale + 0.5f);
    if (sub_scale < 1) sub_scale = 1;
    int sub_y = (int)((float)c->h * 0.88f);
    draw_wordmark(c, "BY RAJA ZAHIDI", (int)cx, sub_y, sub_scale, 252, 211, 77);
}

static void render_full_frame(Canvas *c, float t_sec, const SplashOpts *opts) {
    /* Fill deep royal obsidian background (#05080b) */
    size_t total = (size_t)c->w * (size_t)c->h;
    for (size_t i = 0; i < total; ++i) {
        c->rgb[i * 3 + 0] = 5;
        c->rgb[i * 3 + 1] = 8;
        c->rgb[i * 3 + 2] = 11;
    }

    float min_dim = (float)(c->w < c->h ? c->w : c->h);
    float scale = clampf(min_dim / 680.0f, 0.65f, 2.2f);
    float cx = (float)c->w * 0.5f;
    float emblem_cy = (float)c->h * 0.39f;

    draw_unicore_emblem(c, cx, emblem_cy, scale, t_sec, opts);

    float bar_cy = (float)c->h * 0.72f;
    float bar_w = 224.0f * scale;
    float bar_h = 6.5f * scale;
    if (bar_h < 5.0f) bar_h = 5.0f;
    draw_progress_wave(c, cx, bar_cy, bar_w, bar_h, t_sec, opts);
    draw_labels(c, cx, scale, emblem_cy, bar_cy, opts);
}

static int write_ppm(const Canvas *c, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", c->w, c->h);
    size_t n = (size_t)c->w * (size_t)c->h * 3u;
    int ok = (fwrite(c->rgb, 1, n, f) == n) ? 0 : -1;
    fclose(f);
    return ok;
}

#ifdef __linux__
static void blit_to_fb(
    uint8_t *fb_mem,
    const struct fb_fix_screeninfo *finfo,
    const struct fb_var_screeninfo *vinfo,
    const Canvas *c,
    int y_start,
    int y_end
) {
    if (y_start < 0) y_start = 0;
    if (y_end >= c->h) y_end = c->h - 1;
    uint32_t bpp = vinfo->bits_per_pixel;
    uint32_t bytes_pp = bpp / 8u;
    uint32_t r_off = vinfo->red.offset;
    uint32_t g_off = vinfo->green.offset;
    uint32_t b_off = vinfo->blue.offset;
    uint32_t r_len = vinfo->red.length ? vinfo->red.length : 8u;
    uint32_t g_len = vinfo->green.length ? vinfo->green.length : 8u;
    uint32_t b_len = vinfo->blue.length ? vinfo->blue.length : 8u;

    for (int y = y_start; y <= y_end; ++y) {
        uint8_t *dst_row = fb_mem + ((size_t)y + vinfo->yoffset) * finfo->line_length
                         + (size_t)vinfo->xoffset * bytes_pp;
        const uint8_t *src_row = c->rgb + (size_t)y * (size_t)c->w * 3u;
        if (bpp == 32u && r_off == 16u && g_off == 8u && b_off == 0u) {
            uint32_t *d32 = (uint32_t *)dst_row;
            for (int x = 0; x < c->w; ++x) {
                uint32_t r = src_row[x * 3 + 0];
                uint32_t g = src_row[x * 3 + 1];
                uint32_t b = src_row[x * 3 + 2];
                d32[x] = (0xFFu << 24) | (r << 16) | (g << 8) | b;
            }
        } else if (bpp == 32u) {
            uint32_t *d32 = (uint32_t *)dst_row;
            for (int x = 0; x < c->w; ++x) {
                uint32_t r = src_row[x * 3 + 0] >> (8u - r_len);
                uint32_t g = src_row[x * 3 + 1] >> (8u - g_len);
                uint32_t b = src_row[x * 3 + 2] >> (8u - b_len);
                d32[x] = (r << r_off) | (g << g_off) | (b << b_off);
            }
        } else if (bpp == 24u) {
            for (int x = 0; x < c->w; ++x) {
                if (r_off == 16u) {
                    dst_row[x * 3 + 0] = src_row[x * 3 + 2];
                    dst_row[x * 3 + 1] = src_row[x * 3 + 1];
                    dst_row[x * 3 + 2] = src_row[x * 3 + 0];
                } else {
                    dst_row[x * 3 + 0] = src_row[x * 3 + 0];
                    dst_row[x * 3 + 1] = src_row[x * 3 + 1];
                    dst_row[x * 3 + 2] = src_row[x * 3 + 2];
                }
            }
        } else if (bpp == 16u) {
            uint16_t *d16 = (uint16_t *)dst_row;
            for (int x = 0; x < c->w; ++x) {
                uint16_t r = (uint16_t)(src_row[x * 3 + 0] >> (8u - r_len));
                uint16_t g = (uint16_t)(src_row[x * 3 + 1] >> (8u - g_len));
                uint16_t b = (uint16_t)(src_row[x * 3 + 2] >> (8u - b_len));
                d16[x] = (uint16_t)((r << r_off) | (g << g_off) | (b << b_off));
            }
        }
    }
}

static void tty_cursor(int visible) {
    int fd = open("/dev/tty1", O_WRONLY | O_NOCTTY);
    if (fd >= 0) {
        const char *seq = visible ? "\033[?25h" : "\033[?25l\033[2J\033[H";
        ssize_t _ign = write(fd, seq, strlen(seq));
        (void)_ign;
        close(fd);
    }
}
#endif

static void write_pidfile(const char *path) {
    if (!path || !path[0]) return;
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "%ld\n", (long)getpid());
        fclose(f);
    }
}

int main(int argc, char **argv) {
    const char *render_ppm = NULL;
    const char *pidfile = NULL;
    int render_frame = 26;
    int render_w = 1280;
    int render_h = 800;
    int max_secs = 45;
    int daemonize = 0;
    SplashOpts opts = {SPLASH_BOOT, 0, NULL};

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--render-ppm") == 0 && i + 1 < argc) {
            render_ppm = argv[++i];
        } else if (strcmp(argv[i], "--frame") == 0 && i + 1 < argc) {
            render_frame = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
            render_w = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
            render_h = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--pidfile") == 0 && i + 1 < argc) {
            pidfile = argv[++i];
        } else if (strcmp(argv[i], "--max-secs") == 0 && i + 1 < argc) {
            max_secs = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--daemon") == 0) {
            daemonize = 1;
        } else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            const char *m = argv[++i];
            opts.mode = (strcmp(m, "update") == 0) ? SPLASH_UPDATE : SPLASH_BOOT;
        } else if (strcmp(argv[i], "--progress") == 0 && i + 1 < argc) {
            opts.progress = atoi(argv[++i]);
            if (opts.progress < 0) opts.progress = 0;
            if (opts.progress > 100) opts.progress = 100;
        } else if (strcmp(argv[i], "--label") == 0 && i + 1 < argc) {
            opts.label = argv[++i];
        }
    }

    if (render_ppm) {
        if (render_w < 320 || render_w > 4096) render_w = 1280;
        if (render_h < 240 || render_h > 2160) render_h = 800;
        Canvas c = {render_w, render_h, (uint8_t *)calloc((size_t)render_w * (size_t)render_h * 3u, 1u)};
        if (!c.rgb) return 1;
        render_full_frame(&c, (float)render_frame / 30.0f, &opts);
        int rc = write_ppm(&c, render_ppm);
        free(c.rgb);
        if (rc != 0) {
            fprintf(stderr, "Failed writing splash PPM: %s\n", render_ppm);
            return 1;
        }
        printf("{\"bootsplash\":\"ok\",\"os\":\"UniCore OS\",\"mode\":\"%s\",\"progress\":%d,\"width\":%d,\"height\":%d,\"frame\":%d,\"path\":\"%s\"}\n",
               opts.mode == SPLASH_UPDATE ? "update" : "boot", opts.progress,
               render_w, render_h, render_frame, render_ppm);
        return 0;
    }

#ifdef __linux__
    if (daemonize) {
        pid_t pid = fork();
        if (pid < 0) return 1;
        if (pid > 0) return 0;
        setsid();
        int dn = open("/dev/null", O_RDWR);
        if (dn >= 0) {
            dup2(dn, 0);
            dup2(dn, 1);
            dup2(dn, 2);
            if (dn > 2) close(dn);
        }
    }

    signal(SIGTERM, handle_sig);
    signal(SIGINT, handle_sig);
    signal(SIGHUP, handle_sig);

    int fb_fd = -1;
    for (int tries = 0; tries < 25 && !g_stop; ++tries) {
        fb_fd = open("/dev/fb0", O_RDWR);
        if (fb_fd >= 0) break;
        struct timespec ts = {0, 100000000L};
        nanosleep(&ts, NULL);
    }
    if (fb_fd < 0) return 0;

    struct fb_fix_screeninfo finfo;
    struct fb_var_screeninfo vinfo;
    if (ioctl(fb_fd, FBIOGET_FSCREENINFO, &finfo) != 0 ||
        ioctl(fb_fd, FBIOGET_VSCREENINFO, &vinfo) != 0 ||
        vinfo.xres < 320 || vinfo.yres < 200 ||
        (vinfo.bits_per_pixel != 16 && vinfo.bits_per_pixel != 24 && vinfo.bits_per_pixel != 32)) {
        close(fb_fd);
        return 0;
    }

    size_t fb_size = finfo.smem_len;
    if (fb_size < (size_t)finfo.line_length * vinfo.yres) {
        fb_size = (size_t)finfo.line_length * vinfo.yres;
    }
    uint8_t *fb_mem = (uint8_t *)mmap(NULL, fb_size, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb_mem == MAP_FAILED) {
        close(fb_fd);
        return 0;
    }

    Canvas c = {(int)vinfo.xres, (int)vinfo.yres, (uint8_t *)calloc((size_t)vinfo.xres * (size_t)vinfo.yres * 3u, 1u)};
    if (!c.rgb) {
        munmap(fb_mem, fb_size);
        close(fb_fd);
        return 0;
    }

    write_pidfile(pidfile);
    tty_cursor(0);

    struct timespec start_ts;
    clock_gettime(CLOCK_MONOTONIC, &start_ts);

    render_full_frame(&c, 0.0f, &opts);
    blit_to_fb(fb_mem, &finfo, &vinfo, &c, 0, c.h - 1);

    float min_dim = (float)(c.w < c.h ? c.w : c.h);
    float scale = clampf(min_dim / 680.0f, 0.65f, 2.2f);
    float cx = (float)c.w * 0.5f;
    float emblem_cy = (float)c.h * 0.39f;
    float bar_cy = (float)c.h * 0.72f;
    float bar_w = 224.0f * scale;
    float bar_h = 6.5f * scale;
    if (bar_h < 5.0f) bar_h = 5.0f;

    int emblem_y0 = (int)(emblem_cy - 180.0f * scale);
    int bar_y0 = (int)(bar_cy - bar_h * 0.5f - 12.0f);
    int bar_y1 = (int)(bar_cy + bar_h * 0.5f + 12.0f);

    int frame = 0;
    while (!g_stop) {
        struct timespec now_ts;
        clock_gettime(CLOCK_MONOTONIC, &now_ts);
        float elapsed = (float)(now_ts.tv_sec - start_ts.tv_sec)
                      + (float)(now_ts.tv_nsec - start_ts.tv_nsec) * 1e-9f;
        if (max_secs > 0 && elapsed >= (float)max_secs) break;

        if ((frame % 2) == 0) {
            draw_unicore_emblem(&c, cx, emblem_cy, scale, elapsed, &opts);
            draw_labels(&c, cx, scale, emblem_cy, bar_cy, &opts);
            blit_to_fb(fb_mem, &finfo, &vinfo, &c, emblem_y0, c.h - 1);
        }

        draw_progress_wave(&c, cx, bar_cy, bar_w, bar_h, elapsed, &opts);
        blit_to_fb(fb_mem, &finfo, &vinfo, &c, bar_y0, bar_y1);

        frame++;
        struct timespec sleep_ts = {0, 33000000L}; /* ~30 FPS */
        nanosleep(&sleep_ts, NULL);
    }

    tty_cursor(1);
    if (pidfile && pidfile[0]) unlink(pidfile);
    free(c.rgb);
    munmap(fb_mem, fb_size);
    close(fb_fd);
    return 0;
#else
    (void)daemonize;
    (void)max_secs;
    (void)pidfile;
    return 0;
#endif
}
