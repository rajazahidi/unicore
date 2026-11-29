/*
 * UniCore OS Native 30 FPS Animated Framebuffer Boot Splash (/sbin/unicore-bootsplash)
 *
 * Pure C11, zero external libraries beyond -lm (compiles to ~35 KB static musl binary).
 * Works across Legacy BIOS (vesafb), UEFI (efifb/simpledrm), and KMS DRM fbdev emulation
 * at any resolution (640x480 .. 3840x2160) and 16/24/32-bpp pixel format.
 *
 * Visual design:
 *   - Pure sleek obsidian-black (#000000) background
 *   - Anti-aliased luminous 4-pane crystalline UniCore OS emblem centered on screen
 *   - Subtle crisp "UNICORE OS" wordmark
 *   - Smooth 30 FPS accelerating/decelerating 6-dot orbiting spinner ring
 *   - Consumes 0 MB RAM after exit (clean SIGTERM handoff right before Wayland starts)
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

/* Signed distance to an axis-aligned rounded box centered at (cx, cy) with half-extents (hx, hy) and corner radius r */
static inline float sdf_round_box(float x, float y, float cx, float cy, float hx, float hy, float r) {
    float qx = fabsf(x - cx) - (hx - r);
    float qy = fabsf(y - cy) - (hy - r);
    float mx = qx > 0.0f ? qx : 0.0f;
    float my = qy > 0.0f ? qy : 0.0f;
    float outside = sqrtf(mx * mx + my * my);
    float inside = fminf(fmaxf(qx, qy), 0.0f);
    return outside + inside - r;
}

/* Minimal 5x7 crisp bitmap font for "UNICORE OS" */
typedef struct {
    char ch;
    const char *rows[7];
} Glyph5x7;

static const Glyph5x7 kFont[] = {
    {'U', {"10001", "10001", "10001", "10001", "10001", "10001", "01110"}},
    {'N', {"10001", "11001", "10101", "10011", "10001", "10001", "10001"}},
    {'I', {"01110", "00100", "00100", "00100", "00100", "00100", "01110"}},
    {'C', {"01110", "10001", "10000", "10000", "10000", "10001", "01110"}},
    {'O', {"01110", "10001", "10001", "10001", "10001", "10001", "01110"}},
    {'R', {"11110", "10001", "10001", "11110", "10100", "10010", "10001"}},
    {'E', {"11111", "10000", "10000", "11110", "10000", "10000", "11111"}},
    {'S', {"01111", "10000", "10000", "01110", "00001", "00001", "11110"}},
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
    uint8_t *rgb; /* w * h * 3 packed RGB888 backbuffer */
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

/* Draw centered 4-pane luminous UniCore crystalline emblem (Windows 11-inspired modern geometry) */
static void draw_emblem(Canvas *c, float cx, float cy, float scale, float pulse) {
    float pane = 36.0f * scale;
    float gap = 5.0f * scale;
    float half = pane * 0.5f;
    float rad = 6.5f * scale;
    float glow_rad = 150.0f * scale;

    int x0 = (int)(cx - glow_rad); if (x0 < 0) x0 = 0;
    int x1 = (int)(cx + glow_rad); if (x1 >= c->w) x1 = c->w - 1;
    int y0 = (int)(cy - glow_rad); if (y0 < 0) y0 = 0;
    int y1 = (int)(cy + glow_rad); if (y1 >= c->h) y1 = c->h - 1;

    /* 4 pane centers */
    const float pcx[4] = {
        cx - gap * 0.5f - half,
        cx + gap * 0.5f + half,
        cx - gap * 0.5f - half,
        cx + gap * 0.5f + half
    };
    const float pcy[4] = {
        cy - gap * 0.5f - half,
        cy - gap * 0.5f - half,
        cy + gap * 0.5f + half,
        cy + gap * 0.5f + half
    };
    /* Subtle multi-tone sapphire-cyan Windows 11 Bloom palette across the 4 panes */
    const float pr[4] = {  56.0f,  96.0f,  14.0f,  38.0f };
    const float pg[4] = { 189.0f, 165.0f, 165.0f, 132.0f };
    const float pb[4] = { 248.0f, 250.0f, 233.0f, 245.0f };

    float glow_boost = 0.85f + 0.15f * pulse;

    for (int y = y0; y <= y1; ++y) {
        float fy = (float)y;
        uint8_t *row = c->rgb + (size_t)y * (size_t)c->w * 3u;
        for (int x = x0; x <= x1; ++x) {
            float fx = (float)x;
            float dx = fx - cx;
            float dy = fy - cy;
            float dist = sqrtf(dx * dx + dy * dy);
            float r = 0.0f, g = 0.0f, b = 0.0f;

            /* Soft ambient sapphire halo on pure black */
            if (dist < glow_rad) {
                float t = 1.0f - dist / glow_rad;
                float g2 = t * t * t * glow_boost;
                r += 10.0f * g2;
                g += 46.0f * g2;
                b += 86.0f * g2;
            }

            /* 4 rounded panes with smooth 1.2px edge anti-aliasing + subtle specular top-left sheen */
            for (int k = 0; k < 4; ++k) {
                float d = sdf_round_box(fx, fy, pcx[k], pcy[k], half, half, rad);
                if (d < 1.2f) {
                    float a = clampf(0.5f - d * 0.85f, 0.0f, 1.0f);
                    float lx = clampf((fx - (pcx[k] - half)) / pane, 0.0f, 1.0f);
                    float ly = clampf((fy - (pcy[k] - half)) / pane, 0.0f, 1.0f);
                    float sheen = (1.0f - 0.55f * (lx * 0.5f + ly * 0.7f)) * (0.94f + 0.06f * pulse);
                    float cr = clampf(pr[k] * sheen + 28.0f * (1.0f - ly) * (1.0f - lx), 0.0f, 255.0f);
                    float cg = clampf(pg[k] * sheen + 32.0f * (1.0f - ly) * (1.0f - lx), 0.0f, 255.0f);
                    float cb = clampf(pb[k] * sheen + 20.0f * (1.0f - ly) * (1.0f - lx), 0.0f, 255.0f);
                    r = r * (1.0f - a) + cr * a;
                    g = g * (1.0f - a) + cg * a;
                    b = b * (1.0f - a) + cb * a;
                }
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

/* Windows 11-style accelerating/decelerating 6-dot orbiting boot spinner */
static void draw_spinner_ring(Canvas *c, float cx, float cy, float radius, float dot_rad, float t_sec) {
    int pad = (int)(radius + dot_rad + 6.0f);
    int x0 = (int)(cx - pad); if (x0 < 0) x0 = 0;
    int x1 = (int)(cx + pad); if (x1 >= c->w) x1 = c->w - 1;
    int y0 = (int)(cy - pad); if (y0 < 0) y0 = 0;
    int y1 = (int)(cy + pad); if (y1 >= c->h) y1 = c->h - 1;

    /* Clear spinner region to pure black cleanly each frame */
    for (int y = y0; y <= y1; ++y) {
        uint8_t *row = c->rgb + ((size_t)y * (size_t)c->w + (size_t)x0) * 3u;
        memset(row, 0, (size_t)(x1 - x0 + 1) * 3u);
    }

    const int kDots = 6;
    const float kCycle = 2.4f; /* seconds per full orbit */
    for (int i = 0; i < kDots; ++i) {
        float phase = fmodf(t_sec - (float)i * 0.165f, kCycle);
        if (phase < 0.0f) phase += kCycle;
        float u = phase / kCycle; /* 0..1 */

        /* Classic Win11 cubic-eased double-revolution bunching & spreading */
        float ease = u < 0.5f
            ? 2.0f * u * u
            : 1.0f - 2.0f * (1.0f - u) * (1.0f - u);
        float angle = (float)(-M_PI * 0.5) + ease * (float)(2.0 * M_PI);

        /* Soft fade-in / fade-out at the top seam */
        float vis = 1.0f;
        if (u < 0.06f) vis = u / 0.06f;
        else if (u > 0.92f) vis = (1.0f - u) / 0.08f;

        float dx_pos = cx + cosf(angle) * radius;
        float dy_pos = cy + sinf(angle) * radius;
        int bx0 = (int)(dx_pos - dot_rad - 2.0f);
        int bx1 = (int)(dx_pos + dot_rad + 2.0f);
        int by0 = (int)(dy_pos - dot_rad - 2.0f);
        int by1 = (int)(dy_pos + dot_rad + 2.0f);

        for (int y = by0; y <= by1; ++y) {
            for (int x = bx0; x <= bx1; ++x) {
                float d = sqrtf(((float)x - dx_pos) * ((float)x - dx_pos) +
                                ((float)y - dy_pos) * ((float)y - dy_pos));
                if (d < dot_rad + 1.2f) {
                    float a = clampf(dot_rad + 0.5f - d, 0.0f, 1.0f) * vis;
                    canvas_blend_px(c, x, y, 240, 248, 255, a);
                }
            }
        }
    }
}

static void render_full_frame(Canvas *c, float t_sec) {
    memset(c->rgb, 0, (size_t)c->w * (size_t)c->h * 3u);
    float min_dim = (float)(c->w < c->h ? c->w : c->h);
    float scale = clampf(min_dim / 680.0f, 0.65f, 2.2f);
    float cx = (float)c->w * 0.5f;
    float emblem_cy = (float)c->h * 0.40f;
    float pulse = 0.5f + 0.5f * sinf(t_sec * 2.1f);

    draw_emblem(c, cx, emblem_cy, scale, pulse);

    int text_scale = (int)(2.6f * scale + 0.5f);
    if (text_scale < 2) text_scale = 2;
    int text_y = (int)(emblem_cy + 62.0f * scale);
    draw_wordmark(c, "UNICORE OS", (int)cx, text_y, text_scale, 226, 232, 240);

    float spin_cy = (float)c->h * 0.72f;
    float spin_r = 24.0f * scale;
    float dot_r = 3.4f * scale;
    if (dot_r < 2.6f) dot_r = 2.6f;
    draw_spinner_ring(c, cx, spin_cy, spin_r, dot_r, t_sec);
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
            /* Fast path: standard XRGB8888 / BGRA */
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

    /* Headless self-test / CI verification mode */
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
        printf("{\"bootsplash\":\"ok\",\"width\":%d,\"height\":%d,\"frame\":%d,\"path\":\"%s\"}\n",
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

    /* Wait briefly for /dev/fb0 (simpledrm / efifb / vesafb) */
    int fb_fd = -1;
    for (int tries = 0; tries < 25 && !g_stop; ++tries) {
        fb_fd = open("/dev/fb0", O_RDWR);
        if (fb_fd >= 0) break;
        struct timespec ts = {0, 100000000L}; /* 100ms */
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

    /* Initial full-screen draw */
    render_full_frame(&c, 0.0f);
    blit_to_fb(fb_mem, &finfo, &vinfo, &c, 0, c.h - 1);

    float min_dim = (float)(c.w < c.h ? c.w : c.h);
    float scale = clampf(min_dim / 680.0f, 0.65f, 2.2f);
    float cx = (float)c.w * 0.5f;
    float emblem_cy = (float)c.h * 0.40f;
    float spin_cy = (float)c.h * 0.72f;
    float spin_r = 24.0f * scale;
    float dot_r = 3.4f * scale;
    if (dot_r < 2.6f) dot_r = 2.6f;

    int text_scale = (int)(2.6f * scale + 0.5f);
    if (text_scale < 2) text_scale = 2;
    int text_y = (int)(emblem_cy + 62.0f * scale);

    int emblem_y0 = (int)(emblem_cy - 150.0f * scale);
    int emblem_y1 = (int)(emblem_cy + 150.0f * scale);
    int spin_y0 = (int)(spin_cy - spin_r - dot_r - 6.0f);
    int spin_y1 = (int)(spin_cy + spin_r + dot_r + 6.0f);

    int frame = 0;
    while (!g_stop) {
        struct timespec now_ts;
        clock_gettime(CLOCK_MONOTONIC, &now_ts);
        float elapsed = (float)(now_ts.tv_sec - start_ts.tv_sec)
                      + (float)(now_ts.tv_nsec - start_ts.tv_nsec) * 1e-9f;
        if (max_secs > 0 && elapsed >= (float)max_secs) break;

        /* Update 30 FPS orbiting ring every frame + gentle emblem pulse every 3rd frame */
        draw_spinner_ring(&c, cx, spin_cy, spin_r, dot_r, elapsed);
        blit_to_fb(fb_mem, &finfo, &vinfo, &c, spin_y0, spin_y1);

        if ((frame % 3) == 0) {
            float pulse = 0.5f + 0.5f * sinf(elapsed * 2.1f);
            draw_emblem(&c, cx, emblem_cy, scale, pulse);
            draw_wordmark(&c, "UNICORE OS", (int)cx, text_y, text_scale, 226, 232, 240);
            blit_to_fb(fb_mem, &finfo, &vinfo, &c, emblem_y0, emblem_y1);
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
