/* Zenys – библиотека за потребителски програми (системни извиквания през int 0x80) */
#pragma once
typedef unsigned long size_t;

static inline long syscall3(long n, long a, long b, long c) {
    long r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "memory");
    return r;
}

static inline size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static inline void exit(int code)        { syscall3(0, code, 0, 0); for (;;) {} }
static inline long write(const char *s, size_t n) { return syscall3(1, (long)s, (long)n, 0); }
static inline void print(const char *s)  { write(s, strlen(s)); }
static inline void sleep_ms(long ms)     { syscall3(2, ms, 0, 0); }
static inline long getpid(void)          { return syscall3(3, 0, 0, 0); }
static inline long uptime_ms(void)       { return syscall3(4, 0, 0, 0); }
static inline void yield(void)           { syscall3(5, 0, 0, 0); }

static inline void print_num(long v) {
    char b[24]; int i = 0, neg = v < 0;
    unsigned long u = neg ? -(unsigned long)v : (unsigned long)v;
    do { b[i++] = '0' + u % 10; u /= 10; } while (u);
    if (neg) b[i++] = '-';
    char o[24]; int k = 0;
    while (i) o[k++] = b[--i];
    write(o, k);
}

int main(void);

/* ---------- прозорци ---------- */
/* цвят: 0xAARRGGBB (AA = непрозрачност, FF = плътен) */
enum { F_UI, F_BOLD, F_TITLE, F_BIG, F_MONO, F_SMALL };           /* шрифтове */
enum { EV_NONE, EV_KEY, EV_DOWN, EV_UP, EV_MOVE };                /* събития */
#define K_UP 0x101
#define K_DOWN 0x102
#define K_LEFT 0x103
#define K_RIGHT 0x104
#define K_DEL 0x107
#define K_ESC 27

struct zevent { int type, x, y, key; };
struct ztime  { int sec, min, hour, day, mon, year, wday; };
struct zdraw  { int op, x, y, w, h, r; unsigned color, color2; unsigned long ptr; };

static inline long win_create(int w, int h, const char *title) { return syscall3(6, w, h, (long)title); }
static inline long zdraw_(int op, int x, int y, int w, int h, int r, unsigned c, unsigned c2, const void *p) {
    struct zdraw d = { op, x, y, w, h, r, c, c2, (unsigned long)p };
    return syscall3(7, (long)&d, 0, 0);
}
static inline void clear(unsigned c)                                  { zdraw_(7, 0, 0, 0, 0, 0, c, 0, 0); }
static inline void fill_rect(int x, int y, int w, int h, unsigned c)  { zdraw_(1, x, y, w, h, 0, c, 0, 0); }
static inline void round_rect(int x, int y, int w, int h, int r, unsigned fill, unsigned border) { zdraw_(2, x, y, w, h, r, fill, border, 0); }
static inline void grad_rect(int x, int y, int w, int h, int r, unsigned top, unsigned bottom) { zdraw_(8, x, y, w, h, r, top, bottom, 0); }
static inline void circle(int cx, int cy, int r, unsigned c)          { zdraw_(4, cx, cy, 0, 0, r, c, 0, 0); }
static inline void line(int x0, int y0, int x1, int y1, int thick, unsigned c) { zdraw_(5, x0, y0, x1, y1, thick, c, 0, 0); }
static inline int  text(int x, int y, const char *s, int font, unsigned c) { return (int)zdraw_(3, x, y, 0, 0, font, c, 0, s); }
static inline int  text_width(const char *s, int font)                { return (int)zdraw_(9, 0, 0, 0, 0, font, 0, 0, s); }
static inline void text_center(int cx, int y, const char *s, int font, unsigned c) { text(cx - text_width(s, font) / 2, y, s, font, c); }
static inline void blit(int x, int y, int w, int h, const unsigned *px) { zdraw_(6, x, y, w, h, 0, 0, 0, px); }
static inline void flip(void)                                         { syscall3(8, 0, 0, 0); }
static inline int  poll_event(struct zevent *e)                       { return (int)syscall3(9, (long)e, 0, 0); }
static inline void get_time(struct ztime *t)                          { syscall3(10, (long)t, 0, 0); }

static inline void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
static inline void *memcpy(void *d, const void *s, size_t n) { unsigned char *a = d; const unsigned char *b = s; while (n--) *a++ = *b++; return d; }

/* малки помощни за текст */
static inline int fmt_int(char *o, long v) {
    char b[24]; int i = 0, n = 0, neg = v < 0;
    unsigned long u = neg ? -(unsigned long)v : (unsigned long)v;
    do { b[i++] = '0' + u % 10; u /= 10; } while (u);
    if (neg) o[n++] = '-';
    while (i) o[n++] = b[--i];
    o[n] = 0;
    return n;
}
static inline int str_cmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
static inline char *str_cat(char *d, const char *s) { char *p = d; while (*p) p++; while ((*p++ = *s++)) {} return d; }
