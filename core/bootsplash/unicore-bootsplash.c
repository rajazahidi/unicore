/*
 * Unicore OS Native 30 FPS Animated Framebuffer Boot Splash (/sbin/unicore-bootsplash)
 * Developed by Raja Zahidi bin Raja Abdullah <rajazahidi@aol.com>
 *
 * Pure C11, zero external libraries beyond -lm (compiles to ~38 KB static musl binary).
 * Works across Legacy BIOS (vesafb), UEFI (efifb/simpledrm), and KMS DRM fbdev emulation
 * at any resolution (640x480 .. 3840x2160) and 16/24/32-bpp pixel format.
 *
 * Original visual design (Sovereign Imperial Golden-Emerald Leaf Crest):
 *   - Deep royal obsidian (#05080b) canvas with breathing emerald & 24k gold aura
 *   - Anti-aliased faceted Imperial Leaf Crest (split emerald/jade crystal blade +
 *     24k gold central midrib & chevron veins + tapered gold stem + crown diamond spark)
 *   - Crisp "UNICORE OS" wordmark and subtle "BY RAJA ZAHIDI" attribution
 *   - Silky 30 FPS luminous emerald-to-gold kinetic aurora progress bar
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

/* Distance to a pointed leaf petal oriented along angle theta from (ox, oy) */
static float sdf_leaf(float x, float y, float ox, float oy, float angle, float len, float wid) {
    float dx = x - ox;
    float dy = y - oy;
    float ca = cosf(angle);
    float sa = sinf(angle);
    /* Local coordinates: lx along leaf axis (0..len), ly perpendicular */
    float lx = dx * ca + dy * sa;
    float ly = -dx * sa + dy * ca;
    if (lx < -3.0f || lx > len + 3.0f) {
        float clx = clampf(lx, 0.0f, len);
        return sqrtf((lx - clx) * (lx - clx) + ly * ly);
    }
    float t = clampf(lx / len, 0.0f, 1.0f);
    /* Pointed botanical leaf profile: widest around t = 0.38, tapered tip at t = 1 */
    float half_w = wid * sinf(powf(t, 0.78f) * (float)M_PI);
    float dy_edge = fabsf(ly) - half_w;
    if (lx < 0.0f) return sqrtf(lx * lx + ly * ly);
    if (lx > len) return sqrtf((lx - len) * (lx - len) + ly * ly);
    return dy_edge;
}

/* Distance to a line segment (for the curved emerald stem) */
static float sdf_segment(float x, float y, float ax, float ay, float bx, float by, float rad) {
    float pax = x - ax, pay = y - ay;
    float bax = bx - ax, bay = by - ay;
    float denom = bax * bax + bay * bay;
    float h = denom > 1e-6f ? clampf((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
    float dx = pax - bax * h;
    float dy = pay - bay * h;
    return sqrtf(dx * dx + dy * dy) - rad;
}

/* Crisp 5x7 bitmap font for "UNICORE OS" and "BY RAJA ZAHIDI" */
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
    {'H', {"10001", "10001", "10001", "11111", "10001", "10001", "10001"}},
    {'I', {"01110", "00100", "00100", "00100", "00100", "00100", "01110"}},
    {'J', {"00111", "00010", "00010", "00010", "10010", "10010", "01100"}},
    {'N', {"10001", "11001", "10101", "10011", "10001", "10001", "10001"}},
    {'O', {"01110", "10001", "10001", "10001", "10001", "10001", "01110"}},
    {'R', {"11110", "10001", "10001", "11110", "10100", "10010", "10001"}},
    {'S', {"01111", "10000", "10000", "01110", "00001", "00001", "11110"}},
    {'U', {"10001", "10001", "10001", "10001", "10001", "10001", "01110"}},
    {'Y', {"10001", "10001", "01010", "00100", "00100", "00100", "00100"}},
    {'Z', {"11111", "00001", "00010", "00100", "01000", "10000", "11111"}},
    {' ', {"00000", "00000", "00000", "00000", "00000", "00000", "00000"}},
};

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

/* Approximate signed distance to the Sovereign Imperial Leaf blade silhouette */
static float sdf_imperial_leaf(float u, float v, float S) {
    /* Leaf blade spans v in [-0.88 (pointed sovereign tip) .. +0.68 (graceful rounded base)] */
    if (v < -0.88f) {
        float dv = -0.88f - v;
        return sqrtf(u * u + dv * dv) * S;
    }
    if (v > 0.68f) {
        float dv = v - 0.68f;
        return sqrtf(u * u + dv * dv) * S;
    }
    float t = (v + 0.88f) / 1.56f;
    float base_curve = powf(sinf(t * (float)M_PI), 0.78f);
    float swell = 0.62f + 0.56f * powf(t, 0.45f) * (1.12f - 0.30f * t);
    float half_w = 0.68f * base_curve * swell;
    return (fabsf(u) - half_w) * S;
}

/* Draw the 100% original Unicore OS Sovereign Imperial Golden-Emerald Leaf Crest */
static void draw_unicore_emblem(Canvas *c, float cx, float cy, float scale, float pulse) {
    float S = 74.0f * scale;
    float leaf_cy = cy + 2.0f * scale;
    float glow_rad = 190.0f * scale;

    int x0 = (int)(cx - glow_rad); if (x0 < 0) x0 = 0;
    int x1 = (int)(cx + glow_rad); if (x1 >= c->w) x1 = c->w - 1;
    int y0 = (int)(cy - glow_rad); if (y0 < 0) y0 = 0;
    int y1 = (int)(cy + glow_rad); if (y1 >= c->h) y1 = c->h - 1;

    float glow_boost = 0.84f + 0.16f * pulse;

    for (int y = y0; y <= y1; ++y) {
        float fy = (float)y;
        uint8_t *row = c->rgb + (size_t)y * (size_t)c->w * 3u;
        for (int x = x0; x <= x1; ++x) {
            float fx = (float)x;
            float dx = fx - cx;
            float dy = fy - cy;
            float dist = sqrtf(dx * dx + dy * dy);

            /* Royal obsidian base (#05080b) + breathing emerald & 24k gold ambient halo */
            float r = 5.0f, g = 8.0f, b = 11.0f;
            if (dist < glow_rad) {
                float t = 1.0f - dist / glow_rad;
                float g3 = t * t * t * glow_boost;
                float gold_mix = clampf((-dy / (120.0f * scale)) * 0.5f + 0.35f, 0.0f, 1.0f);
                r += (18.0f * (1.0f - gold_mix) + 78.0f * gold_mix) * g3;
                g += (64.0f * (1.0f - gold_mix) + 58.0f * gold_mix) * g3;
                b += (44.0f * (1.0f - gold_mix) + 18.0f * gold_mix) * g3;
            }

            float u = (fx - cx) / S;
            float v = (fy - leaf_cy) / S;

            /* 1. Subtle Crown Diamond Spark hovering cleanly above leaf apex */
            float d_spark = (fabsf(u) * 1.45f + fabsf(v + 1.03f) * 0.95f - 0.105f) * S;
            if (d_spark < 1.2f) {
                float a = clampf(0.5f - d_spark * 0.85f, 0.0f, 1.0f);
                float gl = 0.88f + 0.12f * pulse;
                r = r * (1.0f - a) + (254.0f * gl) * a;
                g = g * (1.0f - a) + (226.0f * gl) * a;
                b = b * (1.0f - a) + (110.0f * gl) * a;
            }

            /* 2. Tapered 24k Gold Stem extending cleanly beneath leaf base */
            float d_stem = sdf_segment(fx, fy, cx, leaf_cy + 0.58f * S, cx, leaf_cy + 0.95f * S, 2.8f * scale);
            if (d_stem < 1.2f) {
                float a = clampf(0.5f - d_stem * 0.85f, 0.0f, 1.0f);
                float sr = 242.0f - 28.0f * clampf(u * 4.0f, 0.0f, 1.0f);
                float sg = 188.0f - 26.0f * clampf(u * 4.0f, 0.0f, 1.0f);
                float sb = 54.0f;
                r = r * (1.0f - a) + sr * a;
                g = g * (1.0f - a) + sg * a;
                b = b * (1.0f - a) + sb * a;
            }

            /* 3. Sovereign Imperial Faceted Leaf Crest Body */
            float d_leaf = sdf_imperial_leaf(u, v, S);
            if (d_leaf < 1.3f) {
                float a = clampf(0.5f - d_leaf * 0.85f, 0.0f, 1.0f);
                float t_blade = clampf((v + 0.88f) / 1.56f, 0.0f, 1.0f);

                /* Split geometric facet shading: bright emerald left facet vs deep imperial jade right facet */
                float is_right = u >= 0.0f ? 1.0f : 0.0f;
                float shade_l = clampf(1.06f - 0.34f * t_blade - 0.18f * fabsf(u), 0.55f, 1.22f);
                float shade_r = clampf(0.76f - 0.24f * t_blade - 0.14f * fabsf(u), 0.38f, 0.95f);
                float br = (0.94f + 0.06f * pulse) * (is_right > 0.5f ? shade_r : shade_l);

                float cr = is_right > 0.5f ? (8.0f * br)  : (18.0f * br);
                float cg = is_right > 0.5f ? (132.0f * br) : (192.0f * br);
                float cb = is_right > 0.5f ? (88.0f * br)  : (128.0f * br);

                /* Upper-left crystal specular highlight */
                if (u < 0.0f) {
                    float hx = (u + 0.20f) * 2.1f;
                    float hy = (v + 0.30f) * 1.4f;
                    float spec = expf(-(hx * hx + hy * hy) * 4.2f) * 0.42f;
                    cr = clampf(cr + 210.0f * spec, 0.0f, 255.0f);
                    cg = clampf(cg + 255.0f * spec, 0.0f, 255.0f);
                    cb = clampf(cb + 225.0f * spec, 0.0f, 255.0f);
                }

                /* Brushed 24k Gold outer royal rim */
                if (d_leaf > -3.4f * scale && d_leaf <= 0.2f) {
                    float rim = clampf(1.0f - fabsf(d_leaf + 0.8f * scale) / (2.8f * scale), 0.0f, 1.0f) * 0.92f;
                    cr = cr * (1.0f - rim) + 248.0f * rim;
                    cg = cg * (1.0f - rim) + 198.0f * rim;
                    cb = cb * (1.0f - rim) + 58.0f  * rim;
                }

                /* Brushed 24k Gold Central Midrib Spine + 3 Chevron Lateral Vein Pairs */
                float vein_alpha = 0.0f;
                float mid_w = 0.015f + 0.022f * t_blade;
                if (v >= -0.72f && v <= 0.66f && fabsf(u) < mid_w + 0.014f) {
                    float va = clampf((mid_w + 0.012f - fabsf(u)) / 0.012f, 0.0f, 1.0f);
                    if (va > vein_alpha) vein_alpha = va;
                }
                static const float kVeinY[3] = {-0.30f, 0.04f, 0.36f};
                static const float kVeinMaxU[3] = {0.26f, 0.42f, 0.38f};
                for (int k = 0; k < 3; ++k) {
                    float au = fabsf(u);
                    if (au >= 0.01f && au <= kVeinMaxU[k]) {
                        float expected_v = kVeinY[k] - au * 0.78f;
                        float dv = fabsf(v - expected_v);
                        if (dv < 0.028f) {
                            float fade_tip = clampf(1.0f - (au / kVeinMaxU[k]) * 0.45f, 0.0f, 1.0f);
                            float va = clampf((0.025f - dv) / 0.012f, 0.0f, 1.0f) * fade_tip;
                            if (va > vein_alpha) vein_alpha = va;
                        }
                    }
                }
                if (vein_alpha > 0.01f) {
                    float gsh = 0.90f + 0.10f * sinf(pulse * (float)M_PI + v * 3.0f);
                    cr = cr * (1.0f - vein_alpha) + (252.0f * gsh) * vein_alpha;
                    cg = cg * (1.0f - vein_alpha) + (206.0f * gsh) * vein_alpha;
                    cb = cb * (1.0f - vein_alpha) + (68.0f * gsh)  * vein_alpha;
                }

                r = r * (1.0f - a) + cr * a;
                g = g * (1.0f - a) + cg * a;
                b = b * (1.0f - a) + cb * a;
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

/* Original Unicore OS luminous emerald-to-gold kinetic aurora progress bar */
static void draw_progress_wave(Canvas *c, float cx, float cy, float bar_w, float bar_h, float t_sec) {
    float hx = bar_w * 0.5f;
    float hy = bar_h * 0.5f;
    float rad = hy;
    int pad = 10;
    int x0 = (int)(cx - hx - (float)pad); if (x0 < 0) x0 = 0;
    int x1 = (int)(cx + hx + (float)pad); if (x1 >= c->w) x1 = c->w - 1;
    int y0 = (int)(cy - hy - (float)pad); if (y0 < 0) y0 = 0;
    int y1 = (int)(cy + hy + (float)pad); if (y1 >= c->h) y1 = c->h - 1;

    /* Smooth sinusoidal ping-pong aurora sweep across track */
    float sweep = 0.5f + 0.42f * sinf(t_sec * 2.2f);
    float comet_x = (cx - hx) + sweep * bar_w;
    float comet_sigma = bar_w * 0.24f;

    for (int y = y0; y <= y1; ++y) {
        float fy = (float)y;
        uint8_t *row = c->rgb + (size_t)y * (size_t)c->w * 3u;
        for (int x = x0; x <= x1; ++x) {
            float fx = (float)x;
            float r = 5.0f, g = 8.0f, b = 11.0f;

            /* Subtle emerald-gold underglow beneath the moving aurora wave */
            float gdx = (fx - comet_x) / (comet_sigma * 1.25f);
            float gdy = (fy - cy) / (hy + 7.0f);
            float halo = expf(-(gdx * gdx + gdy * gdy) * 1.8f);
            r += 48.0f * halo;
            g += 62.0f * halo;
            b += 26.0f * halo;

            float d = sdf_round_box(fx, fy, cx, cy, hx, hy, rad);
            if (d < 1.2f) {
                float a = clampf(0.5f - d * 0.85f, 0.0f, 1.0f);
                /* Dark obsidian-jade track */
                float tr = 16.0f, tg = 28.0f, tb = 26.0f;
                /* Luminous aurora wave: imperial emerald -> 24k gold */
                float cd = (fx - comet_x) / comet_sigma;
                float inten = expf(-cd * cd * 2.2f);
                float gold_tip = clampf((fx - (cx - hx)) / bar_w, 0.0f, 1.0f);
                float cr = 16.0f * (1.0f - gold_tip) + 251.0f * gold_tip;
                float cg = 185.0f * (1.0f - gold_tip) + 191.0f * gold_tip;
                float cb = 129.0f * (1.0f - gold_tip) + 36.0f  * gold_tip;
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

static void render_full_frame(Canvas *c, float t_sec) {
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
    float pulse = 0.5f + 0.5f * sinf(t_sec * 2.1f);

    draw_unicore_emblem(c, cx, emblem_cy, scale, pulse);

    int text_scale = (int)(2.8f * scale + 0.5f);
    if (text_scale < 2) text_scale = 2;
    int text_y = (int)(emblem_cy + 88.0f * scale);
    draw_wordmark(c, "UNICORE OS", (int)cx, text_y, text_scale, 248, 250, 252);

    float bar_cy = (float)c->h * 0.72f;
    float bar_w = 224.0f * scale;
    float bar_h = 6.5f * scale;
    if (bar_h < 5.0f) bar_h = 5.0f;
    draw_progress_wave(c, cx, bar_cy, bar_w, bar_h, t_sec);

    int sub_scale = (int)(1.4f * scale + 0.5f);
    if (sub_scale < 1) sub_scale = 1;
    int sub_y = (int)((float)c->h * 0.88f);
    draw_wordmark(c, "BY RAJA ZAHIDI", (int)cx, sub_y, sub_scale, 180, 168, 128);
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
    int render_frame = 18;
    int render_w = 1280;
    int render_h = 800;
    int max_secs = 45;
    int daemonize = 0;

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
        } else if (strcmp(argv[i], "--timeout") == 0 && i + 1 < argc) {
            max_secs = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--daemon") == 0) {
            daemonize = 1;
        }
    }

    if (render_ppm) {
        if (render_w < 320 || render_w > 4096) render_w = 1280;
        if (render_h < 240 || render_h > 2160) render_h = 800;
        Canvas c = {render_w, render_h, (uint8_t *)calloc((size_t)render_w * (size_t)render_h * 3u, 1u)};
        if (!c.rgb) return 1;
        render_full_frame(&c, (float)render_frame / 30.0f);
        int rc = write_ppm(&c, render_ppm);
        free(c.rgb);
        if (rc != 0) {
            fprintf(stderr, "Failed writing splash PPM: %s\n", render_ppm);
            return 1;
        }
        printf("{\"bootsplash\":\"ok\",\"os\":\"Unicore OS\",\"width\":%d,\"height\":%d,\"frame\":%d,\"path\":\"%s\"}\n",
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

    render_full_frame(&c, 0.0f);
    blit_to_fb(fb_mem, &finfo, &vinfo, &c, 0, c.h - 1);

    float min_dim = (float)(c.w < c.h ? c.w : c.h);
    float scale = clampf(min_dim / 680.0f, 0.65f, 2.2f);
    float cx = (float)c.w * 0.5f;
    float emblem_cy = (float)c.h * 0.39f;
    float bar_cy = (float)c.h * 0.72f;
    float bar_w = 224.0f * scale;
    float bar_h = 6.5f * scale;
    if (bar_h < 5.0f) bar_h = 5.0f;

    int text_scale = (int)(2.8f * scale + 0.5f);
    if (text_scale < 2) text_scale = 2;
    int text_y = (int)(emblem_cy + 88.0f * scale);

    int emblem_y0 = (int)(emblem_cy - 175.0f * scale);
    int emblem_y1 = (int)(emblem_cy + 175.0f * scale);
    int bar_y0 = (int)(bar_cy - bar_h * 0.5f - 12.0f);
    int bar_y1 = (int)(bar_cy + bar_h * 0.5f + 12.0f);

    int frame = 0;
    while (!g_stop) {
        struct timespec now_ts;
        clock_gettime(CLOCK_MONOTONIC, &now_ts);
        float elapsed = (float)(now_ts.tv_sec - start_ts.tv_sec)
                      + (float)(now_ts.tv_nsec - start_ts.tv_nsec) * 1e-9f;
        if (max_secs > 0 && elapsed >= (float)max_secs) break;

        draw_progress_wave(&c, cx, bar_cy, bar_w, bar_h, elapsed);
        blit_to_fb(fb_mem, &finfo, &vinfo, &c, bar_y0, bar_y1);

        if ((frame % 3) == 0) {
            float pulse = 0.5f + 0.5f * sinf(elapsed * 2.1f);
            int sub_scale = (int)(1.4f * scale + 0.5f);
            if (sub_scale < 1) sub_scale = 1;
            int sub_y = (int)((float)c.h * 0.88f);
            draw_unicore_emblem(&c, cx, emblem_cy, scale, pulse);
            draw_wordmark(&c, "UNICORE OS", (int)cx, text_y, text_scale, 248, 250, 252);
            draw_wordmark(&c, "BY RAJA ZAHIDI", (int)cx, sub_y, sub_scale, 180, 168, 128);
            blit_to_fb(fb_mem, &finfo, &vinfo, &c, emblem_y0, c.h - 1);
        }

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
