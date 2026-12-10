/* Графика: буфери, изгладени (antialiased) фигури, прозрачност, размазване, текст */
#include "kernel.h"
#include "gfx.h"

struct surface screen;
static uint32_t *fb;
static uint32_t fb_pitch;

static inline int min(int a, int b) { return a < b ? a : b; }
static inline int max(int a, int b) { return a > b ? a : b; }

/* смесване на цвят c с прозрачност a (0..255) върху пиксел d */
static inline uint32_t mix(uint32_t d, uint32_t c, uint32_t a) {
    if (a >= 255) return c | 0xFF000000u;
    if (a == 0) return d;
    uint32_t ia = 255 - a;
    uint32_t rb = ((c & 0xFF00FF) * a + (d & 0xFF00FF) * ia + 0x800080) >> 8 & 0xFF00FF;
    uint32_t g  = ((c & 0x00FF00) * a + (d & 0x00FF00) * ia + 0x008000) >> 8 & 0x00FF00;
    return 0xFF000000u | rb | g;
}

struct surface gfx_new_surface(int w, int h) {
    struct surface s = { kmalloc((size_t)w * h * 4), w, h };
    if (s.px) memset(s.px, 0, (size_t)w * h * 4);
    return s;
}

int gfx_init(void) {
    if (!boot.fb_addr || boot.fb_bpp != 32 || boot.fb_type != 1) return 0;
    uint64_t size = (uint64_t)boot.fb_pitch * boot.fb_h;
    if (boot.fb_addr + size > (4ULL << 30)) fb = mmio_map(boot.fb_addr, size);   /* екранът е над 4 GiB */
    else fb = (uint32_t *)boot.fb_addr;
    if (!fb) return 0;
    fb_pitch = boot.fb_pitch;
    screen = gfx_new_surface(boot.fb_w, boot.fb_h);
    return screen.px != 0;
}

void gfx_copy(struct surface *dst, const struct surface *src) {
    memcpy(dst->px, src->px, (size_t)dst->w * dst->h * 4);
}

void gfx_present(void) {
    if (fb_pitch == (uint32_t)screen.w * 4) { memcpy(fb, screen.px, (size_t)screen.w * screen.h * 4); return; }
    for (int y = 0; y < screen.h; y++)
        memcpy((uint8_t *)fb + (size_t)y * fb_pitch, screen.px + (size_t)y * screen.w, screen.w * 4);
}

void gfx_pixel(struct surface *s, int x, int y, uint32_t c) {
    if ((unsigned)x < (unsigned)s->w && (unsigned)y < (unsigned)s->h)
        s->px[y * s->w + x] = mix(s->px[y * s->w + x], c, c >> 24);
}

void gfx_rect(struct surface *s, int x, int y, int w, int h, uint32_t c) {
    int x0 = max(x, 0), y0 = max(y, 0), x1 = min(x + w, s->w), y1 = min(y + h, s->h);
    uint32_t a = c >> 24;
    for (int j = y0; j < y1; j++) {
        uint32_t *row = s->px + j * s->w;
        for (int i = x0; i < x1; i++) row[i] = mix(row[i], c, a);
    }
}

/* Покритие 0..16 на пиксел (px,py) от заоблен правоъгълник w x h с радиус r (4x4 подпиксела) */
static int cov(int px, int py, int w, int h, int r) {
    if (px < 0 || py < 0 || px >= w || py >= h) return 0;
    if (r <= 0 || (px >= r && px < w - r) || (py >= r && py < h - r)) return 16;
    int cx = (px < r ? r : w - r) * 8, cy = (py < r ? r : h - r) * 8, rr = r * 8 * r * 8, n = 0;
    for (int j = 0; j < 4; j++) {
        int sy = py * 8 + 1 + 2 * j, dy = (py < r) ? max(cy - sy, 0) : max(sy - cy, 0);
        for (int i = 0; i < 4; i++) {
            int sx = px * 8 + 1 + 2 * i, dx = (px < r) ? max(cx - sx, 0) : max(sx - cx, 0);
            if (dx * dx + dy * dy <= rr) n++;
        }
    }
    return n;
}

void gfx_rrect(struct surface *s, int x, int y, int w, int h, int r, uint32_t fill, uint32_t border) {
    int fa = fill >> 24, ba = border >> 24;
    for (int j = max(0, -y); j < h && y + j < s->h; j++) {
        uint32_t *row = s->px + (y + j) * s->w;
        for (int i = max(0, -x); i < w && x + i < s->w; i++) {
            int co = cov(i, j, w, h, r);
            if (!co) continue;
            int ci = ba ? cov(i - 1, j - 1, w - 2, h - 2, r - 1) : co;
            uint32_t *d = &row[x + i];
            if (fa) *d = mix(*d, fill, fa * ci / 16);
            if (ba && co > ci) *d = mix(*d, border, ba * (co - ci) / 16);
        }
    }
}

/* заоблен правоъгълник с диагонален преход от c1 (горе вляво) към c2 (долу вдясно) */
void gfx_rrect_grad(struct surface *s, int x, int y, int w, int h, int r, uint32_t c1, uint32_t c2) {
    for (int j = max(0, -y); j < h && y + j < s->h; j++)
        for (int i = max(0, -x); i < w && x + i < s->w; i++) {
            int co = cov(i, j, w, h, r);
            if (!co) continue;
            uint32_t t = (uint32_t)(i + j) * 255 / (uint32_t)(w + h - 2);
            uint32_t c = mix(c1, c2, t);
            uint32_t *d = &s->px[(y + j) * s->w + x + i];
            *d = mix(*d, c, 255 * co / 16);
        }
}

void gfx_circle(struct surface *s, int cx, int cy, int r, uint32_t c) {
    gfx_rrect(s, cx - r, cy - r, 2 * r, 2 * r, r, c, 0);
}

/* „Матово стъкло“: показва размазания тапет под панела и го оцветява */
void gfx_glass(struct surface *s, const struct surface *blur, int x, int y, int w, int h, int r, uint32_t tint, uint32_t border) {
    int ta = tint >> 24, ba = border >> 24;
    for (int j = max(0, -y); j < h && y + j < s->h; j++) {
        uint32_t *row = s->px + (y + j) * s->w;
        const uint32_t *brow = blur->px + (y + j) * blur->w;
        for (int i = max(0, -x); i < w && x + i < s->w; i++) {
            int co = cov(i, j, w, h, r);
            if (!co) continue;
            int ci = cov(i - 1, j - 1, w - 2, h - 2, r - 1);
            uint32_t c = mix(brow[x + i], tint, ta);
            if (ba && co > ci) c = mix(c, border, ba * (co - ci) / 16);
            row[x + i] = mix(row[x + i], c, 255 * co / 16);
        }
    }
}

/* мека сянка около правоъгълник (само отвън – вътрешността се покрива от панела) */
void gfx_shadow(struct surface *s, int x, int y, int w, int h, int r, int size, int alpha) {
    int x0 = x + r / 2, y0 = y + r / 2 + size / 3, x1 = x + w - r / 2, y1 = y + h - r / 2 + size / 3;
    for (int py = max(0, y0 - size); py < min(s->h, y1 + size); py++)
        for (int px = max(0, x0 - size); px < min(s->w, x1 + size); px++) {
            int dx = max(max(x0 - px, px - x1), 0), dy = max(max(y0 - py, py - y1), 0);
            if (!dx && !dy) { if (px >= x && px < x + w && py >= y && py < y + h) continue; }
            int d = max(dx, dy) + min(dx, dy) / 2;
            if (d >= size) continue;
            int a = alpha * (size - d) * (size - d) / (size * size);
            s->px[py * s->w + px] = mix(s->px[py * s->w + px], 0, a);
        }
}

void gfx_image(struct surface *s, int x, int y, int w, int h, const uint32_t *img, int blend) {
    for (int j = max(0, -y); j < h && y + j < s->h; j++)
        for (int i = max(0, -x); i < w && x + i < s->w; i++) {
            uint32_t c = img[j * w + i], *d = &s->px[(y + j) * s->w + x + i];
            *d = blend ? mix(*d, c, c >> 24) : (c | 0xFF000000u);
        }
}

/* рисува картинка като маска (използва само прозрачността ѝ) в даден цвят */
void gfx_mask(struct surface *s, int x, int y, int w, int h, const uint32_t *img, uint32_t color) {
    uint32_t ca = color >> 24;
    for (int j = max(0, -y); j < h && y + j < s->h; j++)
        for (int i = max(0, -x); i < w && x + i < s->w; i++) {
            uint32_t a = img[j * w + i] >> 24, *d = &s->px[(y + j) * s->w + x + i];
            if (a) *d = mix(*d, color, a * ca / 255);
        }
}

/* мащабиране на картинка до размера на повърхността (билинейно) */
void gfx_scale(struct surface *dst, const uint32_t *src, int sw, int sh) {
    for (int y = 0; y < dst->h; y++) {
        int fy = y * (sh - 1) * 256 / max(dst->h - 1, 1), y0 = fy >> 8, wy = fy & 255, y1 = min(y0 + 1, sh - 1);
        for (int x = 0; x < dst->w; x++) {
            int fx = x * (sw - 1) * 256 / max(dst->w - 1, 1), x0 = fx >> 8, wx = fx & 255, x1 = min(x0 + 1, sw - 1);
            uint32_t a = mix(src[y0 * sw + x0], src[y0 * sw + x1], wx);
            uint32_t b = mix(src[y1 * sw + x0], src[y1 * sw + x1], wx);
            dst->px[y * dst->w + x] = mix(a, b, wy);
        }
    }
}

/* бързо размазване (няколко минавания на box blur по редове и колони) */
static void blur_line(uint32_t *p, int n, int stride, int r, uint32_t *tmp) {
    for (int i = 0; i < n; i++) tmp[i] = p[i * stride];
    uint32_t sr = 0, sg = 0, sb = 0, win = 2 * r + 1;
    for (int k = -r; k <= r; k++) {
        uint32_t c = tmp[min(max(k, 0), n - 1)];
        sr += c >> 16 & 255; sg += c >> 8 & 255; sb += c & 255;
    }
    for (int i = 0; i < n; i++) {
        p[i * stride] = 0xFF000000u | (sr / win) << 16 | (sg / win) << 8 | (sb / win);
        uint32_t add = tmp[min(i + r + 1, n - 1)], sub = tmp[max(i - r, 0)];
        sr += (add >> 16 & 255) - (sub >> 16 & 255);
        sg += (add >> 8 & 255) - (sub >> 8 & 255);
        sb += (add & 255) - (sub & 255);
    }
}

void gfx_blur(struct surface *s, int radius, int passes) {
    uint32_t *tmp = kmalloc((size_t)max(s->w, s->h) * 4);
    for (int p = 0; p < passes; p++) {
        for (int y = 0; y < s->h; y++) blur_line(s->px + y * s->w, s->w, 1, radius, tmp);
        for (int x = 0; x < s->w; x++) blur_line(s->px + x, s->h, s->w, radius, tmp);
    }
    kfree(tmp);
}

/* дебела изгладена линия (за иконки като ×) */
void gfx_line(struct surface *s, int x0, int y0, int x1, int y1, int thick, uint32_t c) {
    int64_t ax = x0 * 8, ay = y0 * 8, bx = x1 * 8, by = y1 * 8, vx = bx - ax, vy = by - ay;
    int64_t len2 = vx * vx + vy * vy, t2 = (int64_t)thick * 4 * thick * 4;
    if (!len2) len2 = 1;
    for (int py = min(y0, y1) - thick; py <= max(y0, y1) + thick; py++)
        for (int px = min(x0, x1) - thick; px <= max(x0, x1) + thick; px++) {
            int n = 0;
            for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
                int64_t sx = px * 8 + 1 + 2 * i - ax, sy = py * 8 + 1 + 2 * j - ay;
                int64_t t = sx * vx + sy * vy;
                t = t < 0 ? 0 : t > len2 ? len2 : t;
                int64_t dx = sx * len2 - t * vx, dy = sy * len2 - t * vy;
                /* разстояние^2 * len2^2 <= (thick/2)^2 * len2^2 */
                if ((dx / len2) * (dx / len2) + (dy / len2) * (dy / len2) <= t2) n++;
            }
            if (n) gfx_pixel(s, px, py, (c & 0xFFFFFF) | (uint32_t)((c >> 24) * n / 16) << 24);
        }
}

/* ---- текст (UTF-8, изгладен) ---- */
static int cx0 = 0, cy0 = 0, cx1 = 1 << 30, cy1 = 1 << 30;
void gfx_clip(int x, int y, int w, int h) { cx0 = x; cy0 = y; cx1 = x + w; cy1 = y + h; }
void gfx_noclip(void) { cx0 = cy0 = 0; cx1 = cy1 = 1 << 30; }
void gfx_get_clip(int c[4]) { c[0] = cx0; c[1] = cy0; c[2] = cx1; c[3] = cy1; }
void gfx_set_clip(const int c[4]) { cx0 = c[0]; cy0 = c[1]; cx1 = c[2]; cy1 = c[3]; }

static uint32_t utf8_next(const char **p) {
    const uint8_t *s = (const uint8_t *)*p;
    uint32_t c = *s++;
    if (c >= 0xF0)      { c = (c & 7) << 18 | (s[0] & 63) << 12 | (s[1] & 63) << 6 | (s[2] & 63); s += 3; }
    else if (c >= 0xE0) { c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63); s += 2; }
    else if (c >= 0xC0) { c = (c & 31) << 6 | (s[0] & 63); s += 1; }
    *p = (const char *)s;
    return c;
}

static const struct glyph *find_glyph(const struct font *f, uint32_t cp) {
    int lo = 0, hi = f->n - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (f->g[m].cp == cp) return &f->g[m];
        if (f->g[m].cp < cp) lo = m + 1; else hi = m - 1;
    }
    return cp == '?' ? 0 : find_glyph(f, '?');
}

int gfx_text_width(const struct font *f, const char *s) {
    int w = 0;
    while (*s) { const struct glyph *g = find_glyph(f, utf8_next(&s)); if (g) w += g->adv; }
    return w;
}

/* y е горният ръб на реда; връща ширината на текста */
int gfx_text(struct surface *s, const struct font *f, int x, int y, const char *str, uint32_t c) {
    int start = x, ca = c >> 24;
    while (*str) {
        const struct glyph *g = find_glyph(f, utf8_next(&str));
        if (!g) continue;
        const uint8_t *bits = f->bits + g->off;
        for (int j = 0; j < f->h; j++) {
            int py = y + j;
            if ((unsigned)py >= (unsigned)s->h || py < cy0 || py >= cy1) continue;
            for (int i = 0; i < g->w; i++) {
                int px = x + g->xoff + i;
                uint32_t a = bits[j * g->w + i];
                if (!a || (unsigned)px >= (unsigned)s->w || px < cx0 || px >= cx1) continue;
                uint32_t *d = &s->px[py * s->w + px];
                *d = mix(*d, c, a * ca / 255);
            }
        }
        x += g->adv;
    }
    return x - start;
}

void gfx_fade(const struct surface *from, const struct surface *to, int a) {
    size_t n = (size_t)screen.w * screen.h;
    uint32_t b = 255 - a;
    for (size_t i = 0; i < n; i++) {
        uint32_t x = from->px[i], y = to->px[i];
        uint32_t rb = (((x & 0xFF00FF) * b + (y & 0xFF00FF) * a) >> 8) & 0xFF00FF;
        uint32_t g = (((x & 0x00FF00) * b + (y & 0x00FF00) * a) >> 8) & 0x00FF00;
        screen.px[i] = 0xFF000000u | rb | g;
    }
}
