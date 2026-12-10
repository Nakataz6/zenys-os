/* Прозорци на програмите: програмата иска прозорец, рисува в него
 * през системни извиквания и получава събития от мишката и клавиатурата */
#include "uwin.h"
#include "sched.h"

struct pwin pwins[MAXPW];
volatile int uwin_dirty;

/* какво рисуваме (струкурата идва от програмата) */
struct zdraw { int op, x, y, w, h, r; uint32_t color, color2; uint64_t ptr; };
enum { D_RECT = 1, D_RRECT, D_TEXT, D_CIRCLE, D_LINE, D_BLIT, D_CLEAR, D_RGRAD, D_TEXTW };

static int user_ok(uint64_t p, uint64_t n) { return p >= USER_BASE && n <= USER_END - USER_BASE && p + n <= USER_END && p + n >= p; }

static struct pwin *find(int pid) {
    for (int i = 0; i < MAXPW; i++) if (pwins[i].used && pwins[i].pid == pid) return &pwins[i];
    return 0;
}

void uwin_push(struct pwin *p, int type, int x, int y, int key) {
    uint64_t f = irq_save();
    int prev = (p->qt + 63) % 64;
    if (type == EV_MOVE && p->qt != p->qh && p->q[prev].type == EV_MOVE) {   /* сливаме движенията */
        p->q[prev].x = x; p->q[prev].y = y;
    } else if ((p->qt + 1) % 64 != p->qh) {
        p->q[p->qt] = (struct zevent){ type, x, y, key };
        p->qt = (p->qt + 1) % 64;
    }
    irq_restore(f);
}

void uwin_free(struct pwin *p) {
    uint64_t f = irq_save();
    kfree(p->back.px); kfree(p->front.px);
    memset(p, 0, sizeof(*p));
    irq_restore(f);
}

/* копира низ от паметта на програмата (до 255 байта) */
static int user_str(uint64_t p, char *out, int max) {
    for (int i = 0; i < max - 1; i++) {
        if (!user_ok(p + i, 1)) return -1;
        out[i] = ((const char *)p)[i];
        if (!out[i]) return i;
    }
    out[max - 1] = 0;
    return max - 1;
}

static const struct font *font_of(int f) {
    switch (f) { case 1: return &font_bold; case 2: return &font_title; case 3: return &font_big;
                 case 4: return &font_mono; case 5: return &font_small; default: return &font_ui; }
}

static long draw(struct pwin *p, uint64_t up) {
    if (!user_ok(up, sizeof(struct zdraw))) return -1;
    struct zdraw d = *(struct zdraw *)up;
    struct surface *s = &p->back;
    char txt[256];
    switch (d.op) {
    case D_CLEAR:  for (int i = 0; i < s->w * s->h; i++) s->px[i] = d.color | 0xFF000000u; break;
    case D_RECT:   gfx_rect(s, d.x, d.y, d.w, d.h, d.color); break;
    case D_RRECT:  gfx_rrect(s, d.x, d.y, d.w, d.h, d.r, d.color, d.color2); break;
    case D_RGRAD:  gfx_rrect_grad(s, d.x, d.y, d.w, d.h, d.r, d.color, d.color2); break;
    case D_CIRCLE: gfx_circle(s, d.x, d.y, d.r, d.color); break;
    case D_LINE:   gfx_line(s, d.x, d.y, d.w, d.h, d.r < 1 ? 1 : d.r > 40 ? 40 : d.r, d.color); break;
    case D_TEXT: case D_TEXTW: {
        if (user_str(d.ptr, txt, sizeof(txt)) < 0) return -1;
        if (d.op == D_TEXTW) return gfx_text_width(font_of(d.r), txt);
        int c[4]; gfx_get_clip(c); gfx_noclip();
        long w = gfx_text(s, font_of(d.r), d.x, d.y, txt, d.color);
        gfx_set_clip(c);
        return w;
    }
    case D_BLIT:
        if (d.w <= 0 || d.h <= 0 || d.w > PW_MAXW || d.h > PW_MAXH || !user_ok(d.ptr, (uint64_t)d.w * d.h * 4)) return -1;
        gfx_image(s, d.x, d.y, d.w, d.h, (const uint32_t *)d.ptr, 1);
        break;
    default: return -1;
    }
    return 0;
}

struct ztime { int sec, min, hour, day, mon, year, wday; };

struct regs *uwin_syscall(struct regs *r, int pid) {
    struct pwin *p = find(pid);
    switch (r->rax) {
    case SYS_WIN_CREATE: {
        int w = (int)r->rdi, h = (int)r->rsi;
        char title[48];
        if (p || w < 80 || h < 60 || w > PW_MAXW || h > PW_MAXH || user_str(r->rdx, title, sizeof(title)) < 0) { r->rax = -1; break; }
        for (int i = 0; i < MAXPW && !p; i++) if (!pwins[i].used) p = &pwins[i];
        if (!p) { r->rax = -1; break; }
        struct surface b = gfx_new_surface(w, h), f = gfx_new_surface(w, h);
        if (!b.px || !f.px) { kfree(b.px); kfree(f.px); r->rax = -1; break; }
        memset(p, 0, sizeof(*p));
        p->back = b; p->front = f; p->w = w; p->h = h; p->pid = pid;
        memcpy(p->title, title, sizeof(title));
        for (int i = 0; i < w * h; i++) b.px[i] = f.px[i] = 0xFF101830;
        p->used = 1;                                    /* десктопът ще отвори прозореца */
        uwin_dirty = 1;
        r->rax = 0;
        break;
    }
    case SYS_WIN_DRAW:  r->rax = p ? draw(p, r->rdi) : -1; break;
    case SYS_WIN_FLIP:
        if (!p) { r->rax = -1; break; }
        memcpy(p->front.px, p->back.px, (size_t)p->w * p->h * 4);
        uwin_dirty = 1;
        r->rax = 0;
        break;
    case SYS_WIN_EVENT:
        if (!p || !user_ok(r->rdi, sizeof(struct zevent))) { r->rax = -1; break; }
        if (p->qh == p->qt) { r->rax = 0; break; }
        *(struct zevent *)r->rdi = p->q[p->qh];
        p->qh = (p->qh + 1) % 64;
        r->rax = 1;
        break;
    case SYS_TIME: {
        if (!user_ok(r->rdi, sizeof(struct ztime))) { r->rax = -1; break; }
        struct rtc_time t; rtc_read(&t);
        static const int tb[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
        int y = t.year - (t.mon < 3);
        struct ztime z = { t.sec, t.min, t.hour, t.day, t.mon, t.year, (y + y / 4 - y / 100 + y / 400 + tb[(t.mon - 1) % 12] + t.day) % 7 };
        *(struct ztime *)r->rdi = z;
        r->rax = 0;
        break;
    }
    default: r->rax = -1;
    }
    return r;
}
