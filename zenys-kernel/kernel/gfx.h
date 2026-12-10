#pragma once
#include <stdint.h>

/* Цвят: 0xAARRGGBB (AA = непрозрачност, FF = плътен) */
#define RGB(r, g, b)      (0xFF000000u | ((uint32_t)(r) << 16) | ((g) << 8) | (b))
#define RGBA(r, g, b, a)  (((uint32_t)(a) << 24) | ((uint32_t)(r) << 16) | ((g) << 8) | (b))
#define HEX(c)            (0xFF000000u | (c))
#define HEXA(c, a)        (((uint32_t)(a) << 24) | (c))

struct surface { uint32_t *px; int w, h; };

struct glyph { uint16_t cp; uint32_t off; int16_t w, xoff, adv; };
struct font  { int h, asc, n; const struct glyph *g; const uint8_t *bits; };
extern const struct font font_ui, font_bold, font_small, font_title, font_big, font_mono;

extern struct surface screen;      /* задният буфер, който после се показва */

int  gfx_init(void);
void gfx_present(void);
struct surface gfx_new_surface(int w, int h);
void gfx_copy(struct surface *dst, const struct surface *src);

void gfx_pixel(struct surface *s, int x, int y, uint32_t c);
void gfx_rect(struct surface *s, int x, int y, int w, int h, uint32_t c);
void gfx_rrect(struct surface *s, int x, int y, int w, int h, int r, uint32_t fill, uint32_t border);
void gfx_rrect_grad(struct surface *s, int x, int y, int w, int h, int r, uint32_t c1, uint32_t c2);
void gfx_circle(struct surface *s, int cx, int cy, int r, uint32_t c);
void gfx_glass(struct surface *s, const struct surface *blur, int x, int y, int w, int h, int r, uint32_t tint, uint32_t border);
void gfx_shadow(struct surface *s, int x, int y, int w, int h, int r, int size, int alpha);
void gfx_mask(struct surface *s, int x, int y, int w, int h, const uint32_t *img, uint32_t color);
void gfx_image(struct surface *s, int x, int y, int w, int h, const uint32_t *bgra, int alpha_blend);
void gfx_blur(struct surface *s, int radius, int passes);
void gfx_scale(struct surface *dst, const uint32_t *src, int sw, int sh);
int  gfx_text(struct surface *s, const struct font *f, int x, int y, const char *utf8, uint32_t c);
int  gfx_text_width(const struct font *f, const char *utf8);
void gfx_clip(int x, int y, int w, int h);   /* ограничава текста до правоъгълник */
void gfx_noclip(void);
void gfx_get_clip(int c[4]);
void gfx_set_clip(const int c[4]);
/* screen = from * (1 - a/255) + to * a/255 */
void gfx_fade(const struct surface *from, const struct surface *to, int a);
/* екранът при стартиране (splash.c) */
void splash_start(void);
void splash_frame(void);
void splash_hold(int ms);
int  splash_active(void);
const struct surface *splash_surface(void);
void gfx_line(struct surface *s, int x0, int y0, int x1, int y1, int thick, uint32_t c);
