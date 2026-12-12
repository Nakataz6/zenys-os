/* Zenys – графичен десктоп: тапет, лента на задачите, меню „Старт“, прозорци, терминал */
#include "kernel.h"
#include "gfx.h"
#include "assets.h"
#include "sched.h"
#include "uwin.h"
#include "net.h"
#include "usb.h"
#include "install.h"
#include "fs.h"
#include "user.h"
#include "update.h"

/* ---------- цветове от дизайна ---------- */
#define C_TEXT    HEX(0xe9eefc)
#define C_MUTED   HEX(0x9aa8cc)
#define C_LINE    HEXA(0x96b4ff, 38)
#define C_GLASS   HEXA(0x0d1634, 190)
#define C_GLASS2  HEXA(0x0d1634, 215)
#define C_BLUE    HEX(0x2f7bff)
#define C_ORANGE  HEX(0xf39a3c)
#define C_HOVER   HEXA(0xffffff, 18)

static struct surface wall, blur;
static int W, H, mx, my, mbtn;
static int menu_open, dirty = 1;
static int last_min = -1;

/* ---------- програми ---------- */
enum { K_SOON, K_TERM, K_MONITOR, K_FILES, K_NOTES, K_PROG, K_PROC, K_INSTALL, K_SETTINGS };   /* K_PROG: програма от диска с прозорец */
struct app { const char *name; const uint32_t *i52, *i38, *i26; int kind; const char *prog; };
static const struct app apps[] = {
    { "Файлове",       ICON_FILES_52, ICON_FILES_38, ICON_FILES_26, K_FILES, 0 },
    { "Браузър",       ICON_BROWSER_52, ICON_BROWSER_38, ICON_BROWSER_26, K_SOON, 0 },
    { "Терминал",      ICON_TERMINAL_52, ICON_TERMINAL_38, ICON_TERMINAL_26, K_TERM, 0 },
    { "Бележник",      ICON_NOTES_52, ICON_NOTES_38, ICON_NOTES_26, K_NOTES, 0 },
    { "Магазин",       ICON_STORE_52, ICON_STORE_38, ICON_STORE_26, K_SOON, 0 },
    { "Снимки",        ICON_PHOTOS_52, ICON_PHOTOS_38, ICON_PHOTOS_26, K_SOON, 0 },
    { "Музика",        ICON_MUSIC_52, ICON_MUSIC_38, ICON_MUSIC_26, K_SOON, 0 },
    { "Видео",         ICON_VIDEO_52, ICON_VIDEO_38, ICON_VIDEO_26, K_SOON, 0 },
    { "Калкулатор",    ICON_CALC_52, ICON_CALC_38, ICON_CALC_26, K_PROG, "calc" },
    { "Монитор",       ICON_MONITOR_52, ICON_MONITOR_38, ICON_MONITOR_26, K_MONITOR, 0 },
    { "Помощник Зени", ICON_ZENI_52, ICON_ZENI_38, ICON_ZENI_26, K_SOON, 0 },
    { "Настройки",     ICON_SETTINGS_52, ICON_SETTINGS_38, ICON_SETTINGS_26, K_SETTINGS, 0 },
    { "Часовник",      ICON_CLOCK_52, ICON_CLOCK_38, ICON_CLOCK_26, K_PROG, "clock" },
    { "Рисуване",      ICON_PAINT_52, ICON_PAINT_38, ICON_PAINT_26, K_PROG, "paint" },
    { "Змийче",        ICON_SNAKE_52, ICON_SNAKE_38, ICON_SNAKE_26, K_PROG, "snake" },
    { "Инсталиране",   ICON_INSTALL_52, ICON_INSTALL_38, ICON_INSTALL_26, K_INSTALL, 0 },
    { "Програма",      ICON_TERMINAL_52, ICON_TERMINAL_38, ICON_TERMINAL_26, K_PROC, 0 },   /* скрита: прозорец на друга програма */
};
#define NAPPS (int)(sizeof(apps) / sizeof(apps[0]))
#define NMENU (NAPPS - 1)
#define APP_PROC (NAPPS - 1)
static const int dock_apps[] = { 0, 1, 2, 6, 4, 9 };
#define NDOCK 6

/* ---------- прозорци ---------- */
#define MAXWIN 8
#define TITLE_H 44
struct win { int app, x, y, w, h; int min, max, rx, ry, rw, rh; int pwi; };   /* pwi: прозорец на програма (индекс + 1) */
static struct win wins[MAXWIN];      /* подредени отдолу нагоре; последният е отгоре (активен) */
static int nwin;
static int drag = -1, drag_dx, drag_dy;
static int resize = -1, rs_mx, rs_my, rs_w, rs_h, rs_mode;   /* 1 = дясно, 2 = долу, 3 = ъгъл */
static uint64_t title_click_t; static int title_click_app = -1;

/* ---------- терминал ---------- */
#define TLINES 200
#define TCOLS  70
static char tbuf[TLINES][TCOLS * 2 + 1];          /* байтове (кирилицата е 2 байта) */
static int tcount = 1, tcol, tchars;
static char tinput[TCOLS]; static int tlen;

static void term_putc(char c) {
    int cont = ((unsigned char)c & 0xC0) == 0x80;   /* продължение на UTF-8 символ */
    if (c == '\f') { tcount = 1; tcol = tchars = 0; tbuf[0][0] = 0; dirty = 1; return; }
    if (c == '\n' || (tchars >= TCOLS && !cont)) {
        if (tcount == TLINES) { memcpy(tbuf[0], tbuf[1], sizeof(tbuf) - sizeof(tbuf[0])); tcount--; }
        tbuf[tcount][0] = 0; tcount++; tcol = tchars = 0;
        if (c == '\n') { dirty = 1; return; }
    }
    if (c == '\b' || (unsigned char)c < 32 || tcol >= TCOLS * 2) return;
    char *l = tbuf[tcount - 1];
    l[tcol++] = c; l[tcol] = 0;
    if (!cont) tchars++;
    dirty = 1;
}

/* ---------- помощни ---------- */
static int inside(int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && y >= ry && x < rx + rw && y < ry + rh; }
static void text_c(const struct font *f, int cx, int y, const char *s, uint32_t c) { gfx_text(&screen, f, cx - gfx_text_width(f, s) / 2, y, s, c); }

static const char *wdays[] = { "неделя", "понеделник", "вторник", "сряда", "четвъртък", "петък", "събота" };
static const char *months[] = { "януари", "февруари", "март", "април", "май", "юни", "юли",
                                "август", "септември", "октомври", "ноември", "декември" };
static int weekday(int d, int m, int y) {   /* алгоритъм на Сакамото */
    static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3) y--;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

static char cpu_name[49];
static void read_cpu_name(void) {
    uint32_t r[12];
    for (int i = 0; i < 3; i++)
        __asm__ volatile("cpuid" : "=a"(r[i*4]), "=b"(r[i*4+1]), "=c"(r[i*4+2]), "=d"(r[i*4+3]) : "a"(0x80000002 + i));
    memcpy(cpu_name, r, 48); cpu_name[48] = 0;
    char *p = cpu_name; while (*p == ' ') p++;
    if (p != cpu_name) memcpy(cpu_name, p, kstrlen(p) + 1);
}

/* ---------- оформление (общо за рисуване и щракане) ---------- */
#define DOCK_SLOT 50
#define DOCK_H    60
/* допълнителни места в лентата: прозорци на програми, които не са закачени */
static int dock_extra(int *list) {
    int n = 0;
    for (int i = 0; i < nwin; i++) {
        if (!wins[i].pwi) continue;
        int pinned = 0;
        for (int k = 0; k < NDOCK; k++) if (dock_apps[k] == wins[i].app) pinned = 1;
        if (!pinned && list) list[n] = i;
        if (!pinned) n++;
    }
    return n;
}
static int dock_w(void) { int e = dock_extra(0); return 24 + 2 * DOCK_SLOT + 13 + NDOCK * DOCK_SLOT + (e ? 13 + e * DOCK_SLOT : 0); }
static int dock_x(void) { return (W - dock_w()) / 2; }
static int dock_y(void) { return H - 12 - DOCK_H; }
static int dock_item_x(int i) { return dock_x() + 12 + (i < 2 ? i * DOCK_SLOT : 2 * DOCK_SLOT + 13 + (i - 2) * DOCK_SLOT + (i >= 2 + NDOCK ? 13 : 0)); }

#define MENU_W 560
#define MENU_H 440
#define CELL_W 86
#define CELL_H 84
static int menu_x(void) { return (W - MENU_W) / 2; }
static int menu_y(void) { return dock_y() - 12 - MENU_H; }
static int grid_y(void) { return menu_y() + 116; }

static void win_buttons(struct win *w, int *bx, int *by) { *bx = w->x + w->w - 8 - 36 * 3; *by = w->y + 8; }

/* ---------- прозорци: отваряне, затваряне, фокус ---------- */
static int find_win(int app) { for (int i = 0; i < nwin; i++) if (wins[i].app == app) return i; return -1; }

static void raise_win(int i) {
    struct win w = wins[i];
    for (int j = i; j < nwin - 1; j++) wins[j] = wins[j + 1];
    wins[nwin - 1] = w;
}

static void close_win(int i) {
    for (int j = i; j < nwin - 1; j++) wins[j] = wins[j + 1];
    nwin--;
}

/* активният прозорец: най-горният, ако не е минимизиран (минимизираните са най-отдолу) */
static int top_win(void) { return nwin && !wins[nwin - 1].min ? nwin - 1 : -1; }

static void minimize_win(int i) {
    struct win w = wins[i];
    w.min = 1;
    for (int j = i; j > 0; j--) wins[j] = wins[j - 1];
    wins[0] = w;
}

/* ---------- прозорци на програмите ---------- */
static struct { int pid, app; } launched[8];      /* коя програма от менюто с кой PID е пусната */
static int pdown_pwi;                              /* натиснат бутон на мишката в прозорец на програма */

static int task_alive(int pid) {
    for (int i = 0; i < MAXTASK; i++)
        if (tasks[i].pid == pid && tasks[i].state != T_UNUSED && tasks[i].state != T_ZOMBIE) return 1;
    return 0;
}
static int launch_pending(int app) {
    for (int i = 0; i < 8; i++) if (launched[i].pid && launched[i].app == app && task_alive(launched[i].pid)) return 1;
    return 0;
}
static void pw_content(struct win *w, int *x, int *y) { *x = w->x + 8; *y = w->y + TITLE_H + 1; }

/* отваря прозорци за нови програми и затваря тези на приключилите */
static void uwin_sync(void) {
    for (int i = 0; i < nwin; i++) {
        struct pwin *p = wins[i].pwi ? &pwins[wins[i].pwi - 1] : 0;
        if (p && (!p->used || !task_alive(p->pid))) {
            if (pdown_pwi == wins[i].pwi) pdown_pwi = 0;
            if (p->used) uwin_free(p);
            close_win(i); i--; dirty = 1;
        }
    }
    for (int k = 0; k < MAXPW; k++) {
        struct pwin *p = &pwins[k];
        if (!p->used) continue;
        if (!task_alive(p->pid)) { uwin_free(p); continue; }
        int has = 0;
        for (int i = 0; i < nwin; i++) if (wins[i].pwi == k + 1) has = 1;
        if (has) continue;
        if (nwin == MAXWIN) close_win(0);
        int app = APP_PROC;
        for (int i = 0; i < 8; i++) if (launched[i].pid == p->pid) { app = launched[i].app; launched[i].pid = 0; }
        if (app == APP_PROC)                       /* пусната от терминала: търсим по името */
            for (int t = 0; t < MAXTASK; t++)
                if (tasks[t].pid == p->pid)
                    for (int k2 = 0; k2 < NMENU; k2++)
                        if (apps[k2].prog && !kstrncmp(tasks[t].name, apps[k2].prog, kstrlen(apps[k2].prog)) &&
                            (!tasks[t].name[kstrlen(apps[k2].prog)] || tasks[t].name[kstrlen(apps[k2].prog)] == '.')) app = k2;
        struct win w = { app, 0, 0, p->w + 16, p->h + TITLE_H + 11, 0, 0, 0, 0, 0, 0, k + 1 };
        w.x = (W - w.w) / 2 + nwin * 20 - 60; w.y = (dock_y() - w.h) / 2 + nwin * 16 - 40;
        if (w.x < 8) w.x = 8;
        if (w.y < 8) w.y = 8;
        wins[nwin++] = w;
        dirty = 1;
    }
}

static void maximize_toggle(struct win *w) {
    if (w->pwi) return;                            /* програмите имат фиксиран размер */
    if (w->max) { w->x = w->rx; w->y = w->ry; w->w = w->rw; w->h = w->rh; w->max = 0; }
    else {
        w->rx = w->x; w->ry = w->y; w->rw = w->w; w->rh = w->h;
        w->x = 8; w->y = 8; w->w = W - 16; w->h = dock_y() - 16; w->max = 1;
    }
}

static char *ntext;
static void notes_open(const char *path);
static void files_load(void);
static int find_app_win_kind(int kind) { for (int i = 0; i < nwin; i++) if (apps[wins[i].app].kind == kind) return i; return -1; }

static void open_app(int a) {
    if (apps[a].kind == K_PROG) {
        int i = find_win(a);
        if (i >= 0) { wins[i].min = 0; raise_win(i); return; }
        if (launch_pending(a)) return;
        int pid = process_spawn(apps[a].prog);
        if (pid < 0) { kprintf("Cannot start %s (missing /Програми/%s.elf?)\n", apps[a].name, apps[a].prog); open_app(2); return; }
        for (int k = 0; k < 8; k++) if (!launched[k].pid || !task_alive(launched[k].pid)) { launched[k].pid = pid; launched[k].app = a; break; }
        return;
    }
    if (apps[a].kind == K_NOTES && !ntext) { notes_open("/Документи/Бележки.txt"); return; }
    int i = find_win(a);
    if (i >= 0) { wins[i].min = 0; raise_win(i); return; }
    if (nwin == MAXWIN) close_win(0);
    struct win w = { a, 0, 0, 440, 230, 0, 0, 0, 0, 0, 0, 0 };
    if (apps[a].kind == K_TERM)    { w.w = 640; w.h = 400; }
    if (apps[a].kind == K_MONITOR) { w.w = 540; w.h = 558; }
    if (apps[a].kind == K_FILES)   { w.w = 740; w.h = 480; files_load(); }
    if (apps[a].kind == K_NOTES)   { w.w = 640; w.h = 440; }
    if (apps[a].kind == K_INSTALL) { w.w = 600; w.h = 430; }
    if (apps[a].kind == K_SETTINGS) { w.w = 600; w.h = 420; }
    w.x = 90 + nwin * 34; w.y = 60 + nwin * 30;
    if (w.x + w.w > W - 20) w.x = W - 20 - w.w;
    if (w.y + w.h > dock_y() - 10) w.y = dock_y() - 10 - w.h;
    wins[nwin++] = w;
}

/* ---------- общи помощни за приложенията ---------- */
static int is_cont(char c) { return ((unsigned char)c & 0xC0) == 0x80; }
static int utf8_put(char *o, int cp) {
    if (cp < 0x80) { o[0] = cp; return 1; }
    if (cp < 0x800) { o[0] = 0xC0 | cp >> 6; o[1] = 0x80 | (cp & 63); return 2; }
    o[0] = 0xE0 | cp >> 12; o[1] = 0x80 | ((cp >> 6) & 63); o[2] = 0x80 | (cp & 63); return 3;
}
/* съкращава текста с „…“, ако е по-широк от maxw */
static void fit_text(const struct font *f, const char *src, int maxw, char *out, int outsz) {
    int n = kstrlen(src); if (n > outsz - 4) n = outsz - 4;
    memcpy(out, src, n); out[n] = 0;
    while (n > 0 && gfx_text_width(f, out) > maxw) {
        do n--; while (n > 0 && is_cont(out[n]));
        memcpy(out + n, "…", 4);
    }
}
static void fmt_size(char *o, uint32_t b) {
    if (b < 1024) ksprintf(o, "%u B", b);
    else if (b < 1048576) ksprintf(o, "%u KB", (b + 1023) / 1024);
    else ksprintf(o, "%u.%u MB", b / 1048576, (b % 1048576) * 10 / 1048576);
}
static const char *ext_of(const char *n) { const char *e = ""; for (; *n; n++) if (*n == '.') e = n + 1; return e; }
static int ext_is(const char *n, const char *e) {
    const char *x = ext_of(n); int i = 0;
    for (; x[i] && e[i]; i++) { char a = x[i]; if (a >= 'A' && a <= 'Z') a += 32; if (a != e[i]) return 0; }
    return !x[i] && !e[i];
}
static const char *base_name(const char *p) { const char *b = p; for (; *p; p++) if (*p == '/') b = p + 1; return b; }

/* ---------- Бележник ---------- */
#define NMAX 65536
static char npath[200], nstatus[64];
static int nlen, ncur, nscroll, nmod, nfollow;
static void files_load(void);
static int find_app_win_kind(int kind);

static void notes_open(const char *path) {
    if (!ntext) ntext = kmalloc(NMAX);
    if (!ntext) return;
    nlen = ncur = nscroll = nmod = 0; nstatus[0] = 0; npath[0] = 0;
    struct fat_entry e;
    if (path && fat_mounted() && !fat_stat(path, &e) && !e.is_dir) {
        nlen = fat_read(&e, ntext, NMAX - 1);
        if (nlen < 0) nlen = 0;
        int n = kstrlen(path);
        if (n < (int)sizeof(npath)) memcpy(npath, path, n + 1);
    }
    int o = 0;
    for (int i = 0; i < nlen; i++) if (ntext[i] != '\r') ntext[o++] = ntext[i];
    nlen = o; ntext[nlen] = 0;
    nfollow = 1;
    open_app(3);
}

static int line_start(int p) { while (p > 0 && ntext[p - 1] != '\n') p--; return p; }
static int line_end(int p) { while (p < nlen && ntext[p] != '\n') p++; return p; }
static int chars_between(int a, int b) { int n = 0; for (int i = a; i < b; i++) if (!is_cont(ntext[i])) n++; return n; }
static int advance_chars(int a, int n, int lim) {
    while (a < lim && n-- > 0) { a++; while (a < lim && is_cont(ntext[a])) a++; }
    return a;
}

static void notes_key(int c) {
    nstatus[0] = 0;
    if (c == KEY_CTRL_S) {
        if (!npath[0]) ksprintf(nstatus, "Няма файл, в който да се запише");
        else if (fat_write(npath, ntext, nlen) >= 0) {
            nmod = 0; ksprintf(nstatus, "Записано на диска");
            if (find_app_win_kind(K_FILES) >= 0) files_load();
        } else ksprintf(nstatus, "Грешка при запис");
    } else if (c == KEY_LEFT) {
        if (ncur > 0) { ncur--; while (ncur > 0 && is_cont(ntext[ncur])) ncur--; }
    } else if (c == KEY_RIGHT) {
        if (ncur < nlen) { ncur++; while (ncur < nlen && is_cont(ntext[ncur])) ncur++; }
    } else if (c == KEY_UP || c == KEY_DOWN) {
        int ls = line_start(ncur), col = chars_between(ls, ncur);
        if (c == KEY_UP) { if (ls > 0) ncur = advance_chars(line_start(ls - 1), col, ls - 1); }
        else { int le = line_end(ncur); if (le < nlen) ncur = advance_chars(le + 1, col, line_end(le + 1)); }
    } else if (c == KEY_HOME) ncur = line_start(ncur);
    else if (c == KEY_END) ncur = line_end(ncur);
    else if (c == '\b' || c == KEY_DEL) {
        int a = ncur, b = ncur;
        if (c == '\b') { if (!a) return; a--; while (a > 0 && is_cont(ntext[a])) a--; }
        else { if (b >= nlen) return; b++; while (b < nlen && is_cont(ntext[b])) b++; }
        memmove(ntext + a, ntext + b, nlen - b);
        nlen -= b - a; ncur = a; nmod = 1;
    } else if (c == '\n' || c == '\t' || (c >= 32 && c < 127) || c >= 0x400) {
        char u[4]; int n = c == '\t' ? (u[0] = u[1] = u[2] = u[3] = ' ', 4) : utf8_put(u, c);
        if (nlen + n >= NMAX) return;
        memmove(ntext + ncur + n, ntext + ncur, nlen - ncur);
        memcpy(ntext + ncur, u, n);
        nlen += n; ncur += n; nmod = 1;
    }
    ntext[nlen] = 0;
    nfollow = 1;
}

static void draw_notes(struct win *w, int focused) {
    int x = w->x + 18, y = w->y + TITLE_H + 12, bottom = w->y + w->h - 36;
    int lh = 19, rows = (bottom - y - 4) / lh, cw = gfx_text_width(&font_mono, "M");
    int cl = 0;
    for (int i = 0; i < ncur; i++) if (ntext[i] == '\n') cl++;
    if (nfollow) {
        if (cl < nscroll) nscroll = cl;
        if (cl >= nscroll + rows) nscroll = cl - rows + 1;
        nfollow = 0;
    }
    gfx_clip(w->x + 10, y, w->w - 20, rows * lh);
    int line = 0, pos = 0;
    while (pos <= nlen && line < nscroll + rows) {
        int e = line_end(pos);
        if (line >= nscroll) {
            int ly = y + (line - nscroll) * lh;
            char tmp[400]; int n = e - pos; if (n > 399) n = 399;
            memcpy(tmp, ntext + pos, n); tmp[n] = 0;
            gfx_text(&screen, &font_mono, x, ly, tmp, HEX(0xdfe6f8));
            if (line == cl && focused && (timer_ticks() / 50) % 2 == 0)
                gfx_rect(&screen, x + chars_between(pos, ncur) * cw, ly + 1, 2, 17, HEX(0x7fb0ff));
        }
        pos = e + 1; line++;
    }
    gfx_noclip();
    gfx_rect(&screen, w->x + 1, bottom, w->w - 2, 1, C_LINE);
    char s[64];
    ksprintf(s, "Ред %d, колона %d", cl + 1, chars_between(line_start(ncur), ncur) + 1);
    gfx_text(&screen, &font_small, w->x + 18, bottom + 10, s, C_MUTED);
    const char *r = nstatus[0] ? nstatus : !npath[0] ? "Нов текст (без файл)" :
                    nmod ? "● Незаписани промени · Ctrl+S" : "UTF-8 · Ctrl+S записва";
    gfx_text(&screen, &font_small, w->x + w->w - 18 - gfx_text_width(&font_small, r), bottom + 10, r,
             nmod && !nstatus[0] ? HEX(0xf3c75c) : C_MUTED);
}

/* ---------- Файлове ---------- */
#define FMAX 128
#define SIDE_W 180
#define FCELL_W 104
#define FCELL_H 100
static char fpath[200] = "/";
static struct fat_entry *fents;
static int fcount = -1, fscroll;
static const struct { const char *name, *path; const uint32_t *g; } places[] = {
    { "Начало", "/", ICON_G_HOME }, { "Документи", "/Документи", ICON_G_NOTE }, { "Програми", "/Програми", ICON_G_TERM },
};

static int fsel = -1, fclick_i = -1;               /* избран елемент; за двойно щракване */
static uint64_t fclick_t;
/* диалог: 1 нова папка, 2 нов файл, 3 преименуване, 4 потвърждение за изтриване */
static int fdlg, fdlen;
static char fdin[128], fderr[64];
static const char *tb_labels[] = { "Нова папка", "Нов файл", "Преименувай", "Изтрий" };

static int is_usb_path(const char *p) {
    return p[0] == '/' && p[1] == 'U' && p[2] == 'S' && p[3] == 'B' && (p[4] == 0 || p[4] == '/');
}
static void files_load(void) {
    if (!fents) fents = kmalloc(sizeof(struct fat_entry) * FMAX);
    fcount = (fents && (fat_mounted() || fat_usb_mounted())) ? fat_list(fpath, fents, FMAX) : -1;
    fscroll = 0; fsel = -1; fclick_i = -1;
}
static void files_go(const char *p) { int n = kstrlen(p); if (n < (int)sizeof(fpath)) { memcpy(fpath, p, n + 1); files_load(); } }
static void files_up(void) {
    int n = kstrlen(fpath);
    while (n > 1 && fpath[n - 1] != '/') n--;
    if (n > 1) n--;
    fpath[n] = 0;
    files_load();
}
static void path_join(char *out, const char *name) {
    if (kstrlen(fpath) + kstrlen(name) + 2 >= 200) { out[0] = 0; return; }
    if (fpath[1]) ksprintf(out, "%s/%s", fpath, name); else ksprintf(out, "/%s", name);
}
static void files_geom(struct win *w, int *gx, int *gy, int *cols, int *rows) {
    *gx = w->x + SIDE_W + 14;
    *gy = w->y + TITLE_H + 11 + 98;
    *cols = (w->w - SIDE_W - 28) / FCELL_W;
    *rows = (w->y + w->h - 8 - *gy) / FCELL_H;
}

/* бутоните в лентата с инструменти, подредени отдясно */
static void files_tb(struct win *w, int i, int *bx, int *by, int *bw) {
    int x = w->x + w->w - 16;
    for (int k = 3; k >= i; k--) {
        *bw = gfx_text_width(&font_small, tb_labels[k]) + 26;
        x -= *bw + (k < 3 ? 8 : 0);
    }
    *bx = x; *by = w->y + TITLE_H + 1 + 10 + 50;
}
static void dlg_geom(struct win *w, int *x, int *y, int *dw, int *dh) {
    *dw = 380; *dh = 184;
    *x = w->x + (w->w - *dw) / 2; *y = w->y + (w->h - *dh) / 2;
}
static void files_select_name(const char *name) {
    for (int i = 0; i < fcount; i++) if (!kstrcmp(fents[i].name, name)) { fsel = i; return; }
}
static void dlg_open(int kind) {
    if ((kind == 3 || kind == 4) && (fsel < 0 || fsel >= fcount)) return;
    if (!fat_mounted()) return;
    fdlg = kind; fderr[0] = 0;
    const char *init = kind == 1 ? "Нова папка" : kind == 2 ? "Нов файл.txt" : kind == 3 ? fents[fsel].name : "";
    fdlen = kstrlen(init);
    if (fdlen > 120) fdlen = 120;
    memcpy(fdin, init, fdlen); fdin[fdlen] = 0;
}
static void dlg_ok(void) {
    char p[200];
    int r = -1;
    if (fdlg == 4) {
        path_join(p, fents[fsel].name);
        if (p[0]) r = fat_delete(p);
        if (!r) { if (!kstrcmp(p, npath)) npath[0] = 0; files_load(); fdlg = 0; }
        else ksprintf(fderr, "Не можа да се изтрие");
        return;
    }
    fdin[fdlen] = 0;
    while (fdlen && fdin[fdlen - 1] == ' ') fdin[--fdlen] = 0;
    if (!fdlen) { ksprintf(fderr, "Въведете име"); return; }
    if (fdlg == 3) {
        path_join(p, fents[fsel].name);
        if (p[0]) r = fat_rename(p, fdin);
    } else {
        path_join(p, fdin);
        if (p[0]) r = fat_create(p, fdlg == 1);
    }
    if (r == -2) { ksprintf(fderr, "Вече има елемент с това име"); return; }
    if (r) { ksprintf(fderr, "Неуспешно (непозволено име или няма място)"); return; }
    char nm[128]; memcpy(nm, fdin, fdlen + 1);
    files_load();
    files_select_name(nm);
    fdlg = 0;
}
static void draw_dialog(struct win *w) {
    int x, y, dw, dh; dlg_geom(w, &x, &y, &dw, &dh);
    gfx_rrect(&screen, w->x + 1, w->y + TITLE_H + 1, w->w - 2, w->h - TITLE_H - 2, 14, HEXA(0x000000, 90), 0);
    gfx_shadow(&screen, x, y, dw, dh, 16, 20, 120);
    gfx_rrect(&screen, x, y, dw, dh, 16, HEX(0x16204a), HEXA(0x96b4ff, 60));
    static const char *titles[] = { "", "Нова папка", "Нов файл", "Преименуване", "Изтриване" };
    gfx_text(&screen, &font_bold, x + 22, y + 20, titles[fdlg], C_TEXT);
    if (fdlg == 4) {
        char nm[80], q[160];
        fit_text(&font_ui, fents[fsel].name, dw - 60, nm, sizeof(nm));
        ksprintf(q, "Да изтрия ли „%s“?", nm);
        gfx_text(&screen, &font_ui, x + 22, y + 56, q, C_TEXT);
        gfx_text(&screen, &font_small, x + 22, y + 82, fents[fsel].is_dir ? "Папката ще бъде изтрита с цялото съдържание." : "Това не може да бъде отменено.", C_MUTED);
    } else {
        gfx_rrect(&screen, x + 22, y + 54, dw - 44, 38, 10, HEXA(0x000000, 80), HEXA(0x2f7bff, 160));
        fdin[fdlen] = 0;
        gfx_clip(x + 30, y + 54, dw - 60, 38);
        int tw = gfx_text_width(&font_ui, fdin), tx = x + 34;
        if (tw > dw - 76) tx -= tw - (dw - 76);
        gfx_text(&screen, &font_ui, tx, y + 64, fdin, C_TEXT);
        if ((timer_ticks() / 50) % 2 == 0) gfx_rect(&screen, tx + tw + 1, y + 63, 2, 20, HEX(0x7fb0ff));
        gfx_noclip();
        gfx_text(&screen, &font_small, x + 22, y + 100, keyboard_layout_bg() ? "Клавиатура: БГ (Alt+Shift)" : "Клавиатура: EN (Alt+Shift)", C_MUTED);
    }
    if (fderr[0]) gfx_text(&screen, &font_small, x + 22, y + 120, fderr, HEX(0xff8a8a));
    int by = y + dh - 52, okx = x + dw - 22 - 110, cx = okx - 10 - 100;
    gfx_rrect(&screen, cx, by, 100, 36, 10, inside(mx, my, cx, by, 100, 36) ? HEXA(0xffffff, 40) : HEXA(0xffffff, 20), 0);
    text_c(&font_ui, cx + 50, by + 9, "Отказ", C_TEXT);
    if (fdlg == 4) gfx_rrect_grad(&screen, okx, by, 110, 36, 10, HEX(0xf0565b), HEX(0xc0303a));
    else gfx_rrect_grad(&screen, okx, by, 110, 36, 10, HEX(0x4d8dff), HEX(0x2459d6));
    if (inside(mx, my, okx, by, 110, 36)) gfx_rrect(&screen, okx, by, 110, 36, 10, HEXA(0xffffff, 30), 0);
    text_c(&font_bold, okx + 55, by + 9, fdlg == 4 ? "Изтрий" : fdlg == 3 ? "Преименувай" : "Създай", HEX(0xffffff));
}
static int dlg_click(struct win *w) {
    int x, y, dw, dh; dlg_geom(w, &x, &y, &dw, &dh);
    int by = y + dh - 52, okx = x + dw - 22 - 110, cx = okx - 10 - 100;
    if (inside(mx, my, okx, by, 110, 36)) dlg_ok();
    else if (inside(mx, my, cx, by, 100, 36)) fdlg = 0;
    return 1;
}
static void dlg_key(int c) {
    if (c == KEY_ESC) { fdlg = 0; return; }
    if (c == '\n') { dlg_ok(); return; }
    if (fdlg == 4) return;
    if (c == '\b') { while (fdlen && is_cont(fdin[fdlen - 1])) fdlen--; if (fdlen) fdlen--; fderr[0] = 0; return; }
    if (((c >= 32 && c < 127) || c >= 0x400) && fdlen < 116) { fdlen += utf8_put(fdin + fdlen, c); fderr[0] = 0; }
}

static void draw_files(struct win *w) {
    int x = w->x, y = w->y + TITLE_H + 1, h = w->h - TITLE_H - 1;
    gfx_rect(&screen, x + 1, y, SIDE_W - 1, h - 16, HEXA(0x000000, 40));
    gfx_rect(&screen, x + SIDE_W, y, 1, h - 1, C_LINE);
    int sy = y + 14;
    gfx_text(&screen, &font_small, x + 18, sy, "МЕСТА", C_MUTED);
    sy += 22;
    for (int i = 0; i < 3; i++, sy += 36) {
        int on = !kstrcmp(fpath, places[i].path);
        if (on) gfx_rrect_grad(&screen, x + 10, sy, SIDE_W - 20, 32, 9, HEXA(0x2f7bff, 110), HEXA(0x2f7bff, 30));
        else if (inside(mx, my, x + 10, sy, SIDE_W - 20, 32)) gfx_rrect(&screen, x + 10, sy, SIDE_W - 20, 32, 9, C_HOVER, 0);
        gfx_mask(&screen, x + 20, sy + 6, 20, 20, places[i].g, on ? HEX(0x9cc2ff) : C_MUTED);
        gfx_text(&screen, &font_ui, x + 50, sy + 7, places[i].name, on ? HEX(0xffffff) : HEX(0xcfd8f3));
    }
    sy += 12;
    gfx_text(&screen, &font_small, x + 18, sy, "УСТРОЙСТВА", C_MUTED);
    sy += 22;
    gfx_mask(&screen, x + 20, sy + 6, 20, 20, ICON_G_DRIVE, C_MUTED);
    gfx_text(&screen, &font_ui, x + 50, sy + 7, !fat_mounted() ? "Няма диск" : fat_label()[0] ? fat_label() : "Диск", HEX(0xcfd8f3));
    sy += 40;
    if (fat_mounted()) {
        char s[48]; uint64_t total = (uint64_t)disk.sectors * 512, fr = fat_free_bytes();
        ksprintf(s, "%lu MB свободни", fr >> 20);
        gfx_text(&screen, &font_small, x + 18, sy, s, C_MUTED);
        gfx_rrect(&screen, x + 18, sy + 20, SIDE_W - 36, 6, 3, HEXA(0xffffff, 22), 0);
        int bw = total ? (int)((SIDE_W - 36) * (total - fr) / total) : 0;
        if (bw < 6) bw = 6;
        gfx_rrect_grad(&screen, x + 18, sy + 20, bw, 6, 3, C_BLUE, C_ORANGE);
    }
    sy += 40;
    if (fat_usb_mounted()) {                           /* USB флашка */
        int on = is_usb_path(fpath);
        if (on) gfx_rrect_grad(&screen, x + 10, sy, SIDE_W - 20, 32, 9, HEXA(0x2f7bff, 110), HEXA(0x2f7bff, 30));
        else if (inside(mx, my, x + 10, sy, SIDE_W - 20, 32)) gfx_rrect(&screen, x + 10, sy, SIDE_W - 20, 32, 9, C_HOVER, 0);
        gfx_mask(&screen, x + 20, sy + 6, 20, 20, ICON_G_DRIVE, on ? HEX(0x9cc2ff) : C_MUTED);
        gfx_clip(x + 50, sy, SIDE_W - 64, 32);
        gfx_text(&screen, &font_ui, x + 50, sy + 7, fat_usb_label()[0] ? fat_usb_label() : "USB флашка", on ? HEX(0xffffff) : HEX(0xcfd8f3));
        gfx_noclip();
        char s[48]; uint64_t total = fat_usb_total_bytes(), fr = fat_usb_free_bytes();
        ksprintf(s, "USB · %lu MB свободни", fr >> 20);
        gfx_text(&screen, &font_small, x + 18, sy + 40, s, C_MUTED);
        gfx_rrect(&screen, x + 18, sy + 60, SIDE_W - 36, 6, 3, HEXA(0xffffff, 22), 0);
        int bw = total ? (int)((SIDE_W - 36) * (total - fr) / total) : 0;
        if (bw < 6) bw = 6;
        gfx_rrect_grad(&screen, x + 18, sy + 60, bw, 6, 3, C_BLUE, C_ORANGE);
    }
    /* лента с пътя */
    int cx = x + SIDE_W, ty = y + 10, pw = w->w - SIDE_W - 72;
    gfx_rrect(&screen, cx + 14, ty, 34, 32, 9, inside(mx, my, cx + 14, ty, 34, 32) ? HEXA(0xffffff, 32) : HEXA(0xffffff, 14), 0);
    gfx_mask(&screen, cx + 21, ty + 6, 20, 20, ICON_G_BACK, fpath[1] ? C_TEXT : C_MUTED);
    gfx_rrect(&screen, cx + 58, ty, pw, 32, 9, HEXA(0x000000, 60), C_LINE);
    gfx_mask(&screen, cx + 68, ty + 6, 20, 20, ICON_G_HOME, C_MUTED);
    char crumb[300]; int o = 0;
    int usbp = is_usb_path(fpath);
    const char *root = usbp ? "USB флашка" : "Диск";
    memcpy(crumb, root, kstrlen(root)); o = kstrlen(root);
    for (const char *p = fpath + (usbp ? 4 : 0); *p && o < 280; p++) {
        if (*p == '/') { if (p[1]) { memcpy(crumb + o, "  ›  ", 7); o += 7; } }
        else crumb[o++] = *p;
    }
    crumb[o] = 0;
    gfx_clip(cx + 96, ty, pw - 44, 32);
    gfx_text(&screen, &font_ui, cx + 96, ty + 7, crumb, C_TEXT);
    gfx_noclip();
    gfx_text(&screen, &font_title, cx + 20, ty + 48, !kstrcmp(fpath, "/USB") ? "USB флашка" : fpath[1] ? base_name(fpath) : "Начало", C_TEXT);
    char sub[64];
    if (fcount >= 0) ksprintf(sub, "%d елемента", fcount); else ksprintf(sub, "Не е намерен диск с FAT32");
    gfx_text(&screen, &font_small, cx + 21, ty + 77, sub, C_MUTED);
    for (int i = 0; i < 4; i++) {
        int bx, by, bw; files_tb(w, i, &bx, &by, &bw);
        int on = fcount >= 0 && (is_usb_path(fpath) ? fat_usb_mounted() : fat_mounted()) && (i < 2 || (fsel >= 0 && fsel < fcount));
        uint32_t bg = !on ? HEXA(0xffffff, 8) : inside(mx, my, bx, by, bw, 30) ? HEXA(0xffffff, 40) : HEXA(0xffffff, 18);
        if (on && i == 3 && inside(mx, my, bx, by, bw, 30)) bg = HEXA(0xe5484d, 200);
        gfx_rrect(&screen, bx, by, bw, 30, 9, bg, on ? C_LINE : 0);
        text_c(&font_small, bx + bw / 2, by + 7, tb_labels[i], on ? C_TEXT : HEXA(0x9aa8cc, 120));
    }

    int gx, gy, cols, rows;
    files_geom(w, &gx, &gy, &cols, &rows);
    for (int i = fscroll * cols; i < fcount && i < (fscroll + rows) * cols; i++) {
        int k = i - fscroll * cols, ix = gx + (k % cols) * FCELL_W, iy = gy + (k / cols) * FCELL_H;
        struct fat_entry *e = &fents[i];
        int icx = ix + (FCELL_W - 4) / 2;
        if (i == fsel) gfx_rrect(&screen, ix, iy, FCELL_W - 4, FCELL_H - 4, 12, HEXA(0x2f7bff, 70), HEXA(0x6fa3ff, 150));
        else if (inside(mx, my, ix, iy, FCELL_W - 4, FCELL_H - 4)) gfx_rrect(&screen, ix, iy, FCELL_W - 4, FCELL_H - 4, 12, C_HOVER, 0);
        if (e->is_dir) {
            static const uint32_t fc[4][2] = { { 0x5b97ff, 0x2f6ae0 }, { 0xffbf73, 0xe5782d }, { 0x6fdccd, 0x1f8f9e }, { 0xb48cff, 0x6a3fe0 } };
            int c = ((unsigned char)e->name[1] + kstrlen(e->name)) & 3;
            gfx_rrect(&screen, icx - 32, iy + 10, 26, 12, 4, HEX(fc[c][1]), 0);
            gfx_rrect_grad(&screen, icx - 32, iy + 16, 64, 46, 8, HEX(fc[c][0]), HEX(fc[c][1]));
        } else {
            gfx_rrect_grad(&screen, icx - 22, iy + 8, 44, 54, 7, HEX(0xf4f6ff), HEX(0xc3cff0));
            const char *xe = ext_of(e->name); char badge[8]; int n = 0;
            for (; xe[n] && n < 4; n++) badge[n] = xe[n] >= 'a' && xe[n] <= 'z' ? xe[n] - 32 : xe[n];
            badge[n] = 0;
            uint32_t bc = ext_is(e->name, "txt") ? HEX(0x2f7bff) : ext_is(e->name, "elf") ? HEX(0x22985a) : HEX(0x6b7896);
            if (n) { gfx_rrect(&screen, icx - 19, iy + 42, 38, 16, 4, bc, 0); text_c(&font_small, icx, iy + 42, badge, HEX(0xffffff)); }
        }
        char nm[96];
        fit_text(&font_small, e->name, FCELL_W - 10, nm, sizeof(nm));
        text_c(&font_small, icx, iy + 66, nm, HEX(0xe1e7f8));
        if (!e->is_dir) { char sz[24]; fmt_size(sz, e->size); text_c(&font_small, icx, iy + 81, sz, C_MUTED); }
    }
    if (fcount == 0) text_c(&font_ui, cx + (w->w - SIDE_W) / 2, gy + 60, "Папката е празна", C_MUTED);
    if (fdlg) draw_dialog(w);
}

static void files_open_sel(void);
static void files_click(struct win *w) {
    if (fdlg) { dlg_click(w); return; }
    for (int i = 0; i < 4; i++) {
        int bx, by, bw; files_tb(w, i, &bx, &by, &bw);
        if (inside(mx, my, bx, by, bw, 30)) { dlg_open(i + 1); return; }
    }
    int x = w->x, y = w->y + TITLE_H + 1, sy = y + 36;
    for (int i = 0; i < 3; i++, sy += 36)
        if (inside(mx, my, x + 10, sy, SIDE_W - 20, 32)) { files_go(places[i].path); return; }
    if (fat_usb_mounted() && inside(mx, my, x + 10, sy + 12 + 22 + 80, SIDE_W - 20, 32)) { files_go("/USB"); return; }
    if (inside(mx, my, x + SIDE_W + 14, y + 10, 34, 32)) { files_up(); return; }
    int gx, gy, cols, rows;
    files_geom(w, &gx, &gy, &cols, &rows);
    if (mx < gx || my < gy) { fsel = -1; return; }
    int col = (mx - gx) / FCELL_W, row = (my - gy) / FCELL_H;
    int i = (fscroll + row) * cols + col;
    if (col >= cols || row >= rows || i < 0 || i >= fcount || mx - gx - col * FCELL_W >= FCELL_W - 4) { fsel = -1; return; }
    uint64_t now = timer_ticks();
    int dbl = fclick_i == i && now - fclick_t < 45;
    fsel = i; fclick_i = i; fclick_t = now;
    if (dbl) { fclick_i = -1; files_open_sel(); }
}

static void files_open_sel(void) {
    if (fsel < 0 || fsel >= fcount) return;
    struct fat_entry e = fents[fsel];
    char p[200];
    path_join(p, e.name);
    if (!p[0]) return;
    if (e.is_dir) { files_go(p); return; }
    if (ext_is(e.name, "elf")) {
        open_app(2);                                  /* терминалът показва изхода */
        int pid = process_spawn_path(p);
        if (pid < 0) kprintf("Cannot start %s\n", e.name);
        else kprintf("[%d] %s started from disk\n", pid, e.name);
        return;
    }
    notes_open(p);
}

/* ---------- Инсталиране ---------- */
static int inst_page, inst_ok, inst_last_state;

static void inst_button(int x, int y, int w, const char *t, int kind, int enabled) {   /* kind: 0 син, 1 червен, 2 сив */
    uint32_t a = kind == 1 ? HEX(0xf0565b) : kind == 2 ? HEXA(0xffffff, 30) : HEX(0x4d8dff);
    uint32_t b = kind == 1 ? HEX(0xc0303a) : kind == 2 ? HEXA(0xffffff, 20) : HEX(0x2459d6);
    if (!enabled || kind == 2) gfx_rrect(&screen, x, y, w, 40, 11, enabled ? HEXA(0xffffff, 26) : HEXA(0xffffff, 12), enabled ? C_LINE : 0);
    else gfx_rrect_grad(&screen, x, y, w, 40, 11, a, b);
    if (enabled && inside(mx, my, x, y, w, 40)) gfx_rrect(&screen, x, y, w, 40, 11, HEXA(0xffffff, 30), 0);
    text_c(&font_bold, x + w / 2, y + 11, t, enabled ? HEX(0xffffff) : HEXA(0x9aa8cc, 140));
}
static void inst_geom(struct win *w, int *bx, int *by) { *bx = w->x + w->w - 24; *by = w->y + w->h - 24 - 40; }

static void draw_install(struct win *w) {
    int x = w->x + 28, y = w->y + TITLE_H + 22, cw = w->w - 56;
    int bx, by; inst_geom(w, &bx, &by);
    gfx_image(&screen, x, y, 52, 52, ICON_INSTALL_52, 1);
    gfx_text(&screen, &font_title, x + 70, y + 2, "Инсталиране на Zenys", C_TEXT);
    gfx_text(&screen, &font_small, x + 71, y + 32, "Записва системата на твърдия диск на компютъра", C_MUTED);
    y += 80;
    char s[160];
    if (inst.state != inst_last_state) {                 /* след инсталиране: обновяваме „Файлове“ */
        inst_last_state = inst.state;
        if (inst.state == INST_DONE || inst.state == INST_FAILED) files_load();
    }
    if (!install_available() && inst.state == INST_IDLE) {
        gfx_text(&screen, &font_bold, x, y, "Zenys вече работи от твърдия диск", C_TEXT);
        gfx_text(&screen, &font_ui, x, y + 30, "Инсталаторът работи, когато компютърът е стартиран", C_MUTED);
        gfx_text(&screen, &font_ui, x, y + 52, "от инсталационната флашка или DVD с Zenys.", C_MUTED);
        inst_button(bx - 120, by, 120, "Затвори", 2, 1);
        return;
    }
    if (!disk.present) {
        gfx_text(&screen, &font_bold, x, y, "Не е намерен твърд диск", C_TEXT);
        gfx_text(&screen, &font_ui, x, y + 30, "Поддържат се SATA (AHCI) и IDE дискове.", C_MUTED);
        inst_button(bx - 120, by, 120, "Затвори", 2, 1);
        return;
    }
    if (inst.state == INST_IDLE && inst_page == 0) {
        gfx_rrect(&screen, x, y, cw, 74, 14, HEXA(0x000000, 60), C_LINE);
        gfx_mask(&screen, x + 18, y + 27, 20, 20, ICON_G_DRIVE, C_TEXT);
        ksprintf(s, "%s", disk.model);
        gfx_text(&screen, &font_bold, x + 52, y + 14, s, C_TEXT);
        ksprintf(s, "%s · %u MB", disk.bus, (unsigned)(disk.sectors / 2048));
        gfx_text(&screen, &font_small, x + 52, y + 42, s, C_MUTED);
        y += 92;
        ksprintf(s, "Ще бъдат копирани %u файла (%u MB): ядрото, програмите и документите.", install_files(), (unsigned)(install_size() >> 20));
        gfx_text(&screen, &font_ui, x, y, s, C_TEXT);
        gfx_text(&screen, &font_ui, x, y + 26, "Работи на компютри с UEFI и със стар BIOS.", C_MUTED);
        gfx_text(&screen, &font_ui, x, y + 48, "Ако е включен Secure Boot, изключете го в настройките.", C_MUTED);
        inst_button(bx - 130, by, 130, "Напред", 0, 1);
    } else if (inst.state == INST_IDLE) {
        gfx_rrect(&screen, x, y, cw, 92, 14, HEXA(0xe5484d, 40), HEXA(0xff6b6b, 120));
        gfx_text(&screen, &font_bold, x + 18, y + 14, "Внимание: всичко на диска ще бъде изтрито", HEX(0xffd0d0));
        ksprintf(s, "%s (%u MB)", disk.model, (unsigned)(disk.sectors / 2048));
        gfx_text(&screen, &font_ui, x + 18, y + 42, s, HEX(0xffd0d0));
        gfx_text(&screen, &font_small, x + 18, y + 66, "Направете резервно копие на важните файлове преди това.", HEX(0xffb0b0));
        y += 112;
        gfx_rrect(&screen, x, y, 22, 22, 6, inst_ok ? C_BLUE : HEXA(0xffffff, 20), C_LINE);
        if (inst_ok) { gfx_line(&screen, x + 5, y + 11, x + 9, y + 16, 2, HEX(0xffffff)); gfx_line(&screen, x + 9, y + 16, x + 17, y + 6, 2, HEX(0xffffff)); }
        gfx_text(&screen, &font_ui, x + 34, y + 1, "Разбирам, че данните на диска ще бъдат изтрити", C_TEXT);
        inst_button(bx - 150, by, 150, "Инсталирай", 1, inst_ok);
        inst_button(bx - 150 - 12 - 110, by, 110, "Назад", 2, 1);
    } else if (inst.state == INST_RUNNING) {
        gfx_text(&screen, &font_bold, x, y, "Инсталиране...", C_TEXT);
        gfx_rrect(&screen, x, y + 40, cw, 12, 6, HEXA(0xffffff, 22), 0);
        int pw = cw * inst.percent / 100; if (pw < 12) pw = 12;
        gfx_rrect_grad(&screen, x, y + 40, pw, 12, 6, C_BLUE, C_ORANGE);
        char st[128]; fit_text(&font_ui, inst.step, cw - 60, st, sizeof(st));
        gfx_text(&screen, &font_ui, x, y + 66, st, C_MUTED);
        ksprintf(s, "%d%%", inst.percent);
        gfx_text(&screen, &font_ui, x + cw - gfx_text_width(&font_ui, s), y + 66, s, C_TEXT);
        gfx_text(&screen, &font_small, x, y + 104, "Не изключвайте компютъра.", C_MUTED);
    } else if (inst.state == INST_DONE) {
        gfx_circle(&screen, x + 22, y + 22, 22, HEX(0x22985a));
        gfx_line(&screen, x + 12, y + 22, x + 19, y + 30, 3, HEX(0xffffff));
        gfx_line(&screen, x + 19, y + 30, x + 33, y + 14, 3, HEX(0xffffff));
        gfx_text(&screen, &font_title, x + 60, y + 6, "Zenys е инсталиран!", C_TEXT);
        gfx_text(&screen, &font_ui, x, y + 66, "Извадете инсталационната флашка или DVD", C_MUTED);
        gfx_text(&screen, &font_ui, x, y + 88, "и рестартирайте компютъра.", C_MUTED);
        inst_button(bx - 150, by, 150, "Рестартирай", 0, 1);
    } else {
        gfx_text(&screen, &font_bold, x, y, "Инсталирането не успя", HEX(0xff8a8a));
        char st[128]; fit_text(&font_ui, inst.step, cw, st, sizeof(st));
        gfx_text(&screen, &font_ui, x, y + 30, st, C_MUTED);
        inst_button(bx - 120, by, 120, "Затвори", 2, 1);
    }
}

/* ---------- Настройки: версия, актуализации, потребител ---------- */
static int upd_busy(void) { return upd.state == UPD_CHECKING || upd.state == UPD_DOWNLOADING || upd.state == UPD_INSTALLING; }

static void draw_settings(struct win *w) {
    int x = w->x + 28, y = w->y + TITLE_H + 22, cw = w->w - 56;
    int bx, by; inst_geom(w, &bx, &by);
    char s[200];
    gfx_image(&screen, x, y, 52, 52, ICON_SETTINGS_52, 1);
    ksprintf(s, "Zenys %s", ZENYS_VERSION);
    gfx_text(&screen, &font_title, x + 70, y + 2, s, C_TEXT);
    gfx_text(&screen, &font_small, x + 71, y + 32, "Операционна система, написана от нулата", C_MUTED);
    y += 78;
    gfx_text(&screen, &font_bold, x, y, "Актуализации", C_TEXT);
    y += 30;
    gfx_rrect(&screen, x, y, cw, 118, 14, HEXA(0x000000, 60), C_LINE);
    const char *m = upd.msg[0] ? upd.msg : update_supported() ? "Zenys проверява сам при всяко стартиране." :
                    "Актуализациите работят, след като Zenys е инсталиран на диска.";
    char st[200]; fit_text(&font_ui, m, cw - 36, st, sizeof(st));
    uint32_t col = upd.state == UPD_ERROR ? HEX(0xff9a9a) : upd.state == UPD_AVAILABLE || upd.state == UPD_DONE ? HEX(0x8fe3a8) : C_TEXT;
    gfx_text(&screen, &font_ui, x + 18, y + 16, st, col);
    if (upd.state == UPD_DOWNLOADING || upd.state == UPD_INSTALLING) {
        int pct = upd.state == UPD_DOWNLOADING ? (upd.size ? (int)((uint64_t)net_dl_bytes * 80 / upd.size) : 0) : upd.percent;
        if (pct > 100) pct = 100;
        gfx_rrect(&screen, x + 18, y + 52, cw - 36, 12, 6, HEXA(0xffffff, 22), 0);
        int pw = (cw - 36) * pct / 100; if (pw < 12) pw = 12;
        gfx_rrect_grad(&screen, x + 18, y + 52, pw, 12, 6, C_BLUE, C_ORANGE);
        ksprintf(s, "%d%%", pct);
        gfx_text(&screen, &font_small, x + 18, y + 80, "Не изключвайте компютъра.", C_MUTED);
        gfx_text(&screen, &font_small, x + cw - 18 - gfx_text_width(&font_small, s), y + 80, s, C_TEXT);
    } else if (upd.state == UPD_AVAILABLE) {
        gfx_text(&screen, &font_small, x + 18, y + 48, "Старата версия остава като резервна: ако новата не тръгне,", C_MUTED);
        gfx_text(&screen, &font_small, x + 18, y + 68, "компютърът ще стартира предишната. Файловете ви се запазват.", C_MUTED);
    } else {
        ksprintf(s, "Мрежа: %s", net.configured ? "свързана" : net.has_nic ? "няма връзка" : "няма поддържана мрежова карта");
        gfx_text(&screen, &font_small, x + 18, y + 52, s, C_MUTED);
        if (!net.configured && ehci_present())
            gfx_text(&screen, &font_small, x + 18, y + 72, "Телефон с Android: USB кабел + „USB тетъринг“ в настройките му.", C_MUTED);
    }
    y += 136;
    gfx_text(&screen, &font_bold, x, y, "Потребител", C_TEXT);
    ksprintf(s, "%s · %s", user.name, user.has_pw ? "с парола" : "без парола");
    gfx_text(&screen, &font_ui, x, y + 28, s, C_MUTED);
    gfx_text(&screen, &font_small, x, y + 52, "Смяна в Терминала: user <име>, passwd <парола>", C_MUTED);
    if (upd.state == UPD_AVAILABLE) inst_button(bx - 210, by, 210, "Изтегли и инсталирай", 0, !net_busy());
    else if (upd.state == UPD_DONE) inst_button(bx - 150, by, 150, "Рестартирай", 0, 1);
    else inst_button(bx - 200, by, 200, upd_busy() ? "Моля, изчакайте..." : "Провери за нова версия", 0, !upd_busy() && update_supported() && net.configured && !net_busy());
}

static void settings_click(struct win *w) {
    int bx, by; inst_geom(w, &bx, &by);
    if (upd.state == UPD_AVAILABLE) { if (inside(mx, my, bx - 210, by, 210, 40) && !net_busy()) net_command("update install"); }
    else if (upd.state == UPD_DONE) { if (inside(mx, my, bx - 150, by, 150, 40)) reboot(); }
    else if (inside(mx, my, bx - 200, by, 200, 40) && !upd_busy() && update_supported() && net.configured && !net_busy()) net_command("update");
}

static void install_click(struct win *w) {
    int bx, by; inst_geom(w, &bx, &by);
    int x = w->x + 28, y = w->y + TITLE_H + 22 + 80;
    if ((!install_available() && inst.state == INST_IDLE) || !disk.present || inst.state == INST_FAILED) {
        if (inside(mx, my, bx - 120, by, 120, 40)) { close_win(nwin - 1); if (inst.state == INST_FAILED) inst.state = INST_IDLE; inst_page = 0; }
        return;
    }
    if (inst.state == INST_IDLE && inst_page == 0) { if (inside(mx, my, bx - 130, by, 130, 40)) { inst_page = 1; inst_ok = 0; } return; }
    if (inst.state == INST_IDLE) {
        if (inside(mx, my, x, y + 112, 400, 24)) inst_ok = !inst_ok;
        else if (inside(mx, my, bx - 150 - 12 - 110, by, 110, 40)) inst_page = 0;
        else if (inst_ok && inside(mx, my, bx - 150, by, 150, 40)) {
            int r = install_start();
            if (r == -2) { ksprintf(inst.step, "Дискът е твърде малък (нужни са поне 128 MB)"); inst.state = INST_FAILED; }
            else if (r) { ksprintf(inst.step, "Инсталирането не можа да започне"); inst.state = INST_FAILED; }
        }
        return;
    }
    if (inst.state == INST_DONE && inside(mx, my, bx - 150, by, 150, 40)) reboot();
}

/* ---------- рисуване ---------- */
static void draw_widget(struct rtc_time *t) {
    int x = W - 24 - 260, y = 24, w = 260, h = 168;
    gfx_shadow(&screen, x, y, w, h, 18, 20, 90);
    gfx_glass(&screen, &blur, x, y, w, h, 18, C_GLASS, C_LINE);
    char s[64];
    ksprintf(s, "%u%u:%u%u", t->hour / 10, t->hour % 10, t->min / 10, t->min % 10);
    gfx_text(&screen, &font_big, x + 18, y + 4, s, C_TEXT);
    ksprintf(s, "%s, %u %s", wdays[weekday(t->day, t->mon, t->year)], t->day, months[t->mon - 1]);
    gfx_text(&screen, &font_ui, x + 22, y + 82, s, C_MUTED);
    gfx_rect(&screen, x + 22, y + 112, w - 44, 1, C_LINE);
    uint64_t total = boot.mem_kb ? boot.mem_kb : 1, fr = mm_free_kb();
    if (fr > total) fr = total;
    uint64_t used_pct = (total - fr) * 100 / total;
    ksprintf(s, "Памет: %lu%% заета", used_pct);
    gfx_text(&screen, &font_small, x + 22, y + 124, s, C_MUTED);
    uint64_t up = timer_ticks() / 100;
    ksprintf(s, "%lu:%lu%lu", up / 60, (up % 60) / 10, up % 10);
    gfx_text(&screen, &font_small, x + w - 22 - gfx_text_width(&font_small, s), y + 124, s, C_MUTED);
    gfx_rrect(&screen, x + 22, y + 146, w - 44, 6, 3, HEXA(0xffffff, 22), 0);
    int bw = (int)((w - 44) * used_pct / 100); if (bw < 6) bw = 6;
    gfx_rrect_grad(&screen, x + 22, y + 146, bw, 6, 3, C_BLUE, C_ORANGE);
}

static void draw_dock(void) {
    int x = dock_x(), y = dock_y(), w = dock_w();
    gfx_shadow(&screen, x, y, w, DOCK_H, 20, 18, 90);
    gfx_glass(&screen, &blur, x, y, w, DOCK_H, 20, C_GLASS, C_LINE);
    /* бутон „Старт“ (логото Z) */
    int zx = dock_item_x(0);
    if (menu_open || inside(mx, my, zx, y, DOCK_SLOT, DOCK_H)) gfx_rrect(&screen, zx + 2, y + 5, 46, 50, 13, C_HOVER, 0);
    gfx_circle(&screen, zx + 25, y + 30, 25, HEXA(0x2f7bff, 50));
    gfx_image(&screen, zx + 5, y + 10, 40, 40, logo_data, 1);
    if (menu_open) gfx_rrect_grad(&screen, zx + 16, y + 53, 18, 4, 2, C_BLUE, C_ORANGE);
    /* търсене */
    int sx = dock_item_x(1);
    if (inside(mx, my, sx, y, DOCK_SLOT, DOCK_H)) gfx_rrect(&screen, sx + 2, y + 5, 46, 50, 13, C_HOVER, 0);
    gfx_mask(&screen, sx + 15, y + 20, 20, 20, ICON_G_SEARCH, C_TEXT);
    gfx_rect(&screen, dock_item_x(2) - 7, y + 15, 1, 30, C_LINE);
    /* програми */
    int top = top_win() >= 0 ? wins[top_win()].app : -1;
    for (int i = 0; i < NDOCK; i++) {
        int a = dock_apps[i], ix = dock_item_x(i + 2);
        if (a == top || inside(mx, my, ix, y, DOCK_SLOT, DOCK_H)) gfx_rrect(&screen, ix + 2, y + 5, 46, 50, 13, C_HOVER, 0);
        gfx_image(&screen, ix + 6, y + 10, 38, 38, apps[a].i38, 1);
        if (a == top) gfx_rrect_grad(&screen, ix + 16, y + 53, 18, 4, 2, C_BLUE, C_ORANGE);
        else if (find_win(a) >= 0) gfx_rrect(&screen, ix + 22, y + 53, 6, 4, 2, HEX(0x7fb0ff), 0);
    }
    int ex[MAXWIN], ne = dock_extra(ex);
    if (ne) gfx_rect(&screen, dock_item_x(2 + NDOCK) - 7, y + 15, 1, 30, C_LINE);
    for (int k = 0; k < ne; k++) {
        int wi = ex[k], ix = dock_item_x(2 + NDOCK + k), on = wi == top_win();
        if (on || inside(mx, my, ix, y, DOCK_SLOT, DOCK_H)) gfx_rrect(&screen, ix + 2, y + 5, 46, 50, 13, C_HOVER, 0);
        gfx_image(&screen, ix + 6, y + 10, 38, 38, apps[wins[wi].app].i38, 1);
        if (on) gfx_rrect_grad(&screen, ix + 16, y + 53, 18, 4, 2, C_BLUE, C_ORANGE);
        else gfx_rrect(&screen, ix + 22, y + 53, 6, 4, 2, HEX(0x7fb0ff), 0);
    }
}

static void draw_tray(struct rtc_time *t) {
    int w = 186, x = W - 16 - w, y = dock_y();
    gfx_shadow(&screen, x, y, w, DOCK_H, 20, 18, 90);
    gfx_glass(&screen, &blur, x, y, w, DOCK_H, 20, C_GLASS, C_LINE);
    gfx_rrect(&screen, x + 18, y + 19, 32, 22, 6, 0, C_LINE);
    text_c(&font_bold, x + 34, y + 21, keyboard_layout_bg() ? "БГ" : "EN", C_TEXT);
    /* мрежа: ярко = има адрес, бледо = няма */
    gfx_mask(&screen, x + 62, y + 20, 20, 20, ICON_G_WIFI, net.configured ? C_TEXT : HEXA(0x9aa8cc, 90));
    if (net.has_nic && !net.configured) gfx_rect(&screen, x + 64, y + 38, 16, 2, HEXA(0xf39a3c, 200));
    char s[32];
    ksprintf(s, "%u%u:%u%u", t->hour / 10, t->hour % 10, t->min / 10, t->min % 10);
    gfx_text(&screen, &font_ui, x + w - 18 - gfx_text_width(&font_ui, s), y + 11, s, C_TEXT);
    ksprintf(s, "%u%u.%u%u.%u", t->day / 10, t->day % 10, t->mon / 10, t->mon % 10, t->year);
    gfx_text(&screen, &font_small, x + w - 18 - gfx_text_width(&font_small, s), y + 31, s, C_MUTED);
}

static void draw_hint(void) {
    int x = 16, y = dock_y(), w = 300;
    gfx_shadow(&screen, x, y, w, DOCK_H, 20, 18, 90);
    gfx_glass(&screen, &blur, x, y, w, DOCK_H, 20, C_GLASS, C_LINE);
    if (install_available() && inst.state != INST_DONE) {      /* стартирано от инсталационна флашка */
        if (inside(mx, my, x, y, w, DOCK_H)) gfx_rrect(&screen, x, y, w, DOCK_H, 20, C_HOVER, 0);
        gfx_image(&screen, x + 11, y + 11, 38, 38, ICON_INSTALL_38, 1);
        gfx_text(&screen, &font_bold, x + 60, y + 11, "Инсталирайте Zenys", C_TEXT);
        gfx_text(&screen, &font_small, x + 60, y + 32, "Щракнете тук, за да започнете", C_MUTED);
        return;
    }
    if (upd.state == UPD_AVAILABLE || upd.state == UPD_DONE) {   /* има нова версия */
        if (inside(mx, my, x, y, w, DOCK_H)) gfx_rrect(&screen, x, y, w, DOCK_H, 20, C_HOVER, 0);
        gfx_image(&screen, x + 11, y + 11, 38, 38, ICON_BELL_38, 1);
        gfx_circle(&screen, x + 45, y + 15, 5, HEX(0xff5a5f));
        char s[80]; ksprintf(s, upd.state == UPD_DONE ? "Рестартирайте за Zenys %s" : "Нова версия: Zenys %s", upd.latest_ver);
        gfx_text(&screen, &font_bold, x + 60, y + 11, s, C_TEXT);
        gfx_text(&screen, &font_small, x + 60, y + 32, upd.state == UPD_DONE ? "Щракнете тук" : "Щракнете, за да я инсталирате", C_MUTED);
        return;
    }
    gfx_image(&screen, x + 11, y + 11, 38, 38, ICON_BELL_38, 1);
    gfx_text(&screen, &font_bold, x + 60, y + 11, "Добре дошли в Zenys", C_TEXT);
    gfx_text(&screen, &font_small, x + 60, y + 32, "Натиснете Z или клавиша Win", C_MUTED);
}

static void draw_menu(void) {
    int x = menu_x(), y = menu_y();
    gfx_shadow(&screen, x, y, MENU_W, MENU_H, 24, 30, 130);
    gfx_glass(&screen, &blur, x, y, MENU_W, MENU_H, 24, C_GLASS2, C_LINE);
    /* търсене */
    gfx_rrect(&screen, x + 22, y + 22, MENU_W - 44, 42, 12, HEXA(0x000000, 70), C_LINE);
    gfx_mask(&screen, x + 36, y + 33, 20, 20, ICON_G_SEARCH, C_MUTED);
    gfx_text(&screen, &font_ui, x + 66, y + 33, "Търси програми, файлове и настройки", C_MUTED);
    /* закачени програми */
    gfx_text(&screen, &font_bold, x + 26, y + 84, "Закачени", C_TEXT);
    const char *all = "Всички програми ›";
    int aw = gfx_text_width(&font_small, all);
    gfx_rrect(&screen, x + MENU_W - 22 - aw - 20, y + 82, aw + 20, 24, 7, HEXA(0xffffff, 15), 0);
    gfx_text(&screen, &font_small, x + MENU_W - 22 - aw - 10, y + 86, all, C_MUTED);
    for (int i = 0; i < NMENU; i++) {
        int cx = x + 22 + (i % 6) * CELL_W, cy = grid_y() + (i / 6) * CELL_H;
        if (inside(mx, my, cx, cy, CELL_W, CELL_H)) gfx_rrect(&screen, cx + 2, cy, CELL_W - 4, CELL_H - 2, 12, C_HOVER, 0);
        gfx_image(&screen, cx + (CELL_W - 52) / 2, cy + 8, 52, 52, apps[i].i52, 1);
        const char *n = apps[i].name;
        if (gfx_text_width(&font_small, n) > CELL_W - 4) n = (i == 10) ? "Зени" : n;
        text_c(&font_small, cx + CELL_W / 2, cy + 64, n, HEX(0xd7def5));
    }
    /* долна лента: потребител и изключване */
    int fy = y + MENU_H - 60;
    gfx_rect(&screen, x + 1, fy, MENU_W - 2, 1, C_LINE);
    gfx_rrect_grad(&screen, x + 24, fy + 12, 36, 36, 18, C_BLUE, C_ORANGE);
    text_c(&font_bold, x + 42, fy + 21, "П", C_TEXT);
    gfx_text(&screen, &font_ui, x + 72, fy + 21, "Потребител", C_TEXT);
    int px = x + MENU_W - 22 - 40;
    gfx_rrect(&screen, px, fy + 10, 40, 40, 11, inside(mx, my, px, fy + 10, 40, 40) ? HEXA(0xff5a5a, 90) : HEXA(0xffffff, 14), 0);
    gfx_mask(&screen, px + 10, fy + 20, 20, 20, ICON_G_POWER, C_TEXT);
    int rx = px - 108;
    gfx_rrect(&screen, rx, fy + 10, 100, 40, 11, inside(mx, my, rx, fy + 10, 100, 40) ? HEXA(0xffffff, 30) : HEXA(0xffffff, 14), 0);
    text_c(&font_ui, rx + 50, fy + 21, "Рестарт", C_TEXT);
}

static void draw_window(struct win *w, int focused) {
    const struct app *a = &apps[w->app];
    gfx_shadow(&screen, w->x, w->y, w->w, w->h, 16, 26, focused ? 140 : 90);
    gfx_glass(&screen, &blur, w->x, w->y, w->w, w->h, 16, focused ? C_GLASS2 : HEXA(0x0d1634, 225), C_LINE);
    /* заглавна лента */
    gfx_image(&screen, w->x + 12, w->y + 9, 26, 26, a->i26, 1);
    char title[128];
    if (w->pwi) ksprintf(title, "%s", pwins[w->pwi - 1].title);
    else if (a->kind == K_NOTES && npath[0]) ksprintf(title, "Бележник · %s%s", base_name(npath), nmod ? " ●" : "");
    else ksprintf(title, "%s", a->name);
    gfx_text(&screen, &font_bold, w->x + 48, w->y + 13, title, focused ? C_TEXT : C_MUTED);
    gfx_rect(&screen, w->x + 1, w->y + TITLE_H, w->w - 2, 1, C_LINE);
    int bx, by; win_buttons(w, &bx, &by);
    for (int i = 0; i < 3; i++) {
        int x = bx + i * 36;
        if (inside(mx, my, x, by, 34, 28)) gfx_rrect(&screen, x, by, 34, 28, 8, i == 2 ? HEX(0xe5484d) : C_HOVER, 0);
    }
    uint32_t ic = focused ? C_TEXT : C_MUTED;
    gfx_rect(&screen, bx + 11, by + 14, 12, 1, ic);
    if (w->max) {                                    /* „възстанови“: два квадрата */
        gfx_rrect(&screen, bx + 36 + 14, by + 6, 10, 10, 2, 0, ic);
        gfx_rrect(&screen, bx + 36 + 10, by + 10, 10, 10, 2, HEX(0x101a3a), ic);
    } else gfx_rrect(&screen, bx + 36 + 11, by + 8, 12, 12, 2, 0, ic);
    if (!w->max && focused && !w->pwi) {             /* дръжка за смяна на размера */
        int gx = w->x + w->w - 5, gy = w->y + w->h - 5;
        gfx_line(&screen, gx - 10, gy, gx, gy - 10, 1, HEXA(0xffffff, 70));
        gfx_line(&screen, gx - 5, gy, gx, gy - 5, 1, HEXA(0xffffff, 70));
    }
    gfx_line(&screen, bx + 72 + 12, by + 9, bx + 72 + 22, by + 19, 1, ic);
    gfx_line(&screen, bx + 72 + 22, by + 9, bx + 72 + 12, by + 19, 1, ic);

    int cx = w->x + 20, cy = w->y + TITLE_H + 14;
    if (w->pwi) {
        struct pwin *p = &pwins[w->pwi - 1];
        int px, py; pw_content(w, &px, &py);
        gfx_image(&screen, px, py, p->w, p->h, p->front.px, 0);
    } else if (a->kind == K_FILES) draw_files(w);
    else if (a->kind == K_INSTALL) draw_install(w);
    else if (a->kind == K_SETTINGS) draw_settings(w);
    else if (a->kind == K_NOTES) draw_notes(w, focused);
    else if (a->kind == K_TERM) {
        int lh = 18, rows = (w->h - TITLE_H - 28) / lh;
        int first = tcount - rows + 1; if (first < 0) first = 0;
        int y = cy;
        for (int i = first; i < tcount - 1; i++, y += lh) gfx_text(&screen, &font_mono, cx, y, tbuf[i], HEX(0xcfd8f3));
        /* последният ред (ако не е празен) + подканата */
        if (tbuf[tcount - 1][0]) { gfx_text(&screen, &font_mono, cx, y, tbuf[tcount - 1], HEX(0xcfd8f3)); y += lh; }
        int px = cx + gfx_text(&screen, &font_mono, cx, y, "zenys> ", HEX(0x7ee0a1));
        tinput[tlen] = 0;
        px += gfx_text(&screen, &font_mono, px, y, tinput, C_TEXT);
        if (focused && (timer_ticks() / 50) % 2 == 0) gfx_rect(&screen, px + 1, y + 2, 8, 15, HEXA(0x7fb0ff, 220));
    } else if (a->kind == K_MONITOR) {
        gfx_image(&screen, cx, cy + 4, 40, 40, logo_data, 1);
        gfx_text(&screen, &font_title, cx + 54, cy, "Zenys " ZENYS_VERSION, C_TEXT);
        gfx_text(&screen, &font_small, cx + 55, cy + 30, "x86_64 · написано от нулата · без Linux", C_MUTED);
        uint64_t up = timer_ticks() / 100, total = boot.mem_kb, fr = mm_free_kb();
        const char *labels[] = { "Процесор", "Памет", "Свободна", "Екран", "Работи от", "Диск", "Мрежа" };
        char vals[7][64];
        ksprintf(vals[0], "%s", cpu_name[0] ? cpu_name : "—");
        ksprintf(vals[1], "%lu MiB", total / 1024);
        ksprintf(vals[2], "%lu MiB", (fr > total ? total : fr) / 1024);
        ksprintf(vals[3], "%u x %u, 32 бита", (unsigned)W, (unsigned)H);
        ksprintf(vals[4], "%lu мин %lu сек", up / 60, up % 60);
        if (disk.present) ksprintf(vals[5], "%s, %u MB%s", disk.model, (unsigned)(disk.sectors / 2048), fat_mounted() ? ", FAT32" : "");
        else ksprintf(vals[5], "няма");
        if (!net.has_nic) ksprintf(vals[6], "няма мрежова карта");
        else if (!net.configured) ksprintf(vals[6], "%s, без адрес", net.nic);
        else { char a[16]; ip_to_str(net.ip, a); ksprintf(vals[6], "%s, %s", a, net.nic); }
        for (int i = 0; i < 7; i++) {
            int y = cy + 60 + i * 28;
            gfx_text(&screen, &font_ui, cx, y, labels[i], C_MUTED);
            gfx_text(&screen, &font_ui, cx + 120, y, vals[i], C_TEXT);
            gfx_rect(&screen, cx, y + 23, w->w - 40, 1, HEXA(0x96b4ff, 18));
        }
        /* процеси */
        int y = cy + 60 + 7 * 28 + 14;
        gfx_text(&screen, &font_bold, cx, y, "Процеси", C_TEXT);
        y += 28;
        static const char *st[] = { "-", "готов", "работи", "спи", "приключи" };
        const int col[] = { 0, 50, 210, 330 };
        const char *hdr[] = { "PID", "Име", "Състояние", "Процесор" };
        for (int k = 0; k < 4; k++) gfx_text(&screen, &font_small, cx + col[k], y, hdr[k], C_MUTED);
        y += 22;
        int shown = 0;
        for (int i = 0; i < MAXTASK && shown < 6; i++) {
            struct task *t = &tasks[i];
            if (t->state == T_UNUSED) continue;
            char v[32];
            if (t->state == T_RUNNING || t->state == T_READY)
                gfx_rrect(&screen, cx - 8, y - 3, w->w - 24, 24, 7, HEXA(0x2f7bff, 28), 0);
            ksprintf(v, "%d", t->pid);              gfx_text(&screen, &font_ui, cx + col[0], y, v, C_TEXT);
            gfx_text(&screen, &font_ui, cx + col[1], y, t->name, C_TEXT);
            gfx_text(&screen, &font_ui, cx + col[2], y, st[t->state], t->state == T_SLEEP ? C_MUTED : C_TEXT);
            ksprintf(v, "%lu.%lu s", t->ticks / 100, (t->ticks / 10) % 10);
            gfx_text(&screen, &font_ui, cx + col[3], y, v, C_TEXT);
            y += 26; shown++;
        }
    } else {
        gfx_image(&screen, cx + 4, cy + 10, 52, 52, a->i52, 1);
        gfx_text(&screen, &font_title, cx + 76, cy + 10, a->name, C_TEXT);
        gfx_text(&screen, &font_ui, cx + 77, cy + 42, "Тази програма идва в следваща", C_MUTED);
        gfx_text(&screen, &font_ui, cx + 77, cy + 62, "версия на Zenys.", C_MUTED);
        int bx2 = w->x + w->w - 20 - 100, by2 = w->y + w->h - 20 - 38;
        gfx_rrect_grad(&screen, bx2, by2, 100, 38, 11, HEX(0x4d8dff), HEX(0x2459d6));
        if (inside(mx, my, bx2, by2, 100, 38)) gfx_rrect(&screen, bx2, by2, 100, 38, 11, HEXA(0xffffff, 30), 0);
        text_c(&font_bold, bx2 + 50, by2 + 10, "Добре", HEX(0xffffff));
    }
}

static const char *cursor_shape[] = {
    "X           ", "XX          ", "X.X         ", "X..X        ", "X...X       ", "X....X      ",
    "X.....X     ", "X......X    ", "X.......X   ", "X........X  ", "X.........X ", "X..........X",
    "X......XXXXX", "X...X..X    ", "X..XX..X    ", "X.X  X..X   ", "XX   X..X   ", "X     X..X  ",
    "      X..X  ", "       XX   ",
};
static void draw_cursor(void) {
    for (int j = 0; j < 20; j++)
        for (int i = 0; cursor_shape[j][i]; i++) {
            char c = cursor_shape[j][i];
            if (c == 'X') gfx_pixel(&screen, mx + i, my + j, HEX(0x0a1230));
            else if (c == '.') gfx_pixel(&screen, mx + i, my + j, HEX(0xffffff));
        }
}

static void compose_draw(void) {
    struct rtc_time t; rtc_read(&t);
    gfx_copy(&screen, &wall);
    draw_widget(&t);
    for (int i = 0; i < nwin; i++) if (!wins[i].min) draw_window(&wins[i], i == top_win() && !menu_open);
    draw_hint();
    draw_tray(&t);
    if (menu_open) draw_menu();
    draw_dock();
    draw_cursor();
}
static void compose(void) { compose_draw(); gfx_present(); }

/* ---------- екран за вход ---------- */
static char lpw[64]; static int lpw_n, lerr;

static void login_button(int x, int y, int w, const uint32_t *icon, const char *s, int hover) {
    gfx_glass(&screen, &blur, x, y, w, 40, 20, hover ? HEXA(0xffffff, 60) : HEXA(0x0a1230, 90), HEXA(0xffffff, 60));
    int tw = gfx_text_width(&font_ui, s), tx = x + (w - tw - (icon ? 26 : 0)) / 2;
    if (icon) { gfx_mask(&screen, tx, y + 10, 20, 20, icon, HEX(0xffffff)); tx += 26; }
    gfx_text(&screen, &font_ui, tx, y + 11, s, HEX(0xffffff));
}

/* разположение: общо за рисуването и за щракането */
#define L_AY   (H * 46 / 100)
#define L_FY   (L_AY + 118)
#define L_BY   (H - 64)

static void login_draw(void) {
    struct rtc_time t; rtc_read(&t);
    char s[64];
    gfx_copy(&screen, &blur);
    gfx_rect(&screen, 0, 0, W, H, HEXA(0x040a1e, 110));
    int cx = W / 2;
    ksprintf(s, "%02u:%02u", t.hour, t.min);
    text_c(&font_big, cx, H * 13 / 100, s, HEX(0xffffff));
    ksprintf(s, "%s, %u %s", wdays[weekday(t.day, t.mon, t.year)], t.day, months[t.mon - 1]);
    text_c(&font_title, cx, H * 13 / 100 + 88, s, HEXA(0xffffff, 220));
    int ay = L_AY;                                     /* аватар */
    gfx_circle(&screen, cx, ay, 56, HEXA(0xffffff, 50));
    gfx_circle(&screen, cx, ay, 52, HEX(0x3d6fd6));
    gfx_circle(&screen, cx, ay - 12, 17, HEX(0xe8f0ff));
    gfx_rrect(&screen, cx - 28, ay + 10, 56, 30, 15, HEX(0xe8f0ff), 0);
    text_c(&font_title, cx, ay + 66, user.name, HEX(0xffffff));
    int fx = cx - 150, fy = L_FY;
    if (user.has_pw) {
        gfx_glass(&screen, &blur, fx, fy, 300, 42, 21, HEXA(0x0a1230, 120), HEXA(0xffffff, 90));
        if (!lpw_n) gfx_text(&screen, &font_ui, fx + 20, fy + 12, "Парола", HEXA(0xffffff, 120));
        for (int i = 0; i < lpw_n && i < 20; i++) gfx_circle(&screen, fx + 24 + i * 12, fy + 21, 4, HEX(0xffffff));
        if (lpw_n < 20 && (timer_ticks() / 50) % 2 == 0) gfx_rect(&screen, fx + 20 + lpw_n * 12 + (lpw_n ? 4 : 0), fy + 11, 2, 20, HEX(0xffffff));
        gfx_circle(&screen, fx + 279, fy + 21, 16, inside(mx, my, fx + 263, fy + 5, 32, 32) ? HEX(0x5b8cf0) : HEX(0x3d6fd6));
        gfx_line(&screen, fx + 272, fy + 21, fx + 286, fy + 21, 2, HEX(0xffffff));
        gfx_line(&screen, fx + 281, fy + 15, fx + 287, fy + 21, 2, HEX(0xffffff));
        gfx_line(&screen, fx + 281, fy + 27, fx + 287, fy + 21, 2, HEX(0xffffff));
        if (lerr) text_c(&font_ui, cx, fy + 56, "Грешна парола. Опитайте отново.", HEX(0xffb4b4));
        else text_c(&font_small, cx, fy + 58, keyboard_layout_bg() ? "Клавиатура: БГ (Alt+Shift)" : "Клавиатура: EN (Alt+Shift)", HEXA(0xffffff, 150));
    } else login_button(cx - 80, fy, 160, 0, "Влизане", inside(mx, my, cx - 80, fy, 160, 40));
    login_button(24, L_BY, 70, 0, keyboard_layout_bg() ? "БГ" : "EN", inside(mx, my, 24, L_BY, 70, 40));
    login_button(W - 380, L_BY, 180, 0, "Рестартиране", inside(mx, my, W - 380, L_BY, 180, 40));
    login_button(W - 190, L_BY, 166, ICON_G_POWER, "Изключване", inside(mx, my, W - 190, L_BY, 166, 40));
    draw_cursor();
}

/* плавен преход между два кадъра за ~0,4 с */
static void fade_to(struct surface *from, struct surface *to) {
    uint64_t t0 = timer_ticks();
    for (;;) {
        int a = (int)((timer_ticks() - t0) * 255 / 40);
        if (a > 255) a = 255;
        gfx_fade(from, to, a);
        gfx_present();
        if (a == 255) return;
        __asm__ volatile("hlt");
    }
}

static int login_try(void) {
    lpw[lpw_n] = 0;
    int ok = user_check(lpw);
    memset(lpw, 0, sizeof(lpw)); lpw_n = 0;
    lerr = !ok;
    return ok;
}

static void login_run(void) {
    user_load();
    my = H * 80 / 100;                                /* мишката – под полето, не върху аватара */
    struct surface a = gfx_new_surface(W, H), b = gfx_new_surface(W, H);
    splash_hold(2200);
    if (a.px && b.px && splash_surface()) {           /* от логото към екрана за вход */
        login_draw(); gfx_copy(&b, &screen);
        gfx_copy(&a, splash_surface());
        fade_to(&a, &b);
    }
    int mb = 0, dirty = 1;
    uint64_t last = 0;
    for (;;) {
        int dx, dy, dz, bt, c, go = 0;
        if (mouse_poll(&dx, &dy, &dz, &bt)) {
            mx += dx; my += dy;
            mx = mx < 0 ? 0 : mx >= W ? W - 1 : mx;
            my = my < 0 ? 0 : my >= H ? H - 1 : my;
            if ((bt & 1) && !(mb & 1)) {
                int cx = W / 2, fx = cx - 150;
                if (user.has_pw ? inside(mx, my, fx + 263, L_FY + 5, 32, 32) : inside(mx, my, cx - 80, L_FY, 160, 40)) go = 1;
                else if (inside(mx, my, 24, L_BY, 70, 40)) keyboard_toggle_layout();
                else if (inside(mx, my, W - 380, L_BY, 180, 40)) reboot();
                else if (inside(mx, my, W - 190, L_BY, 166, 40)) power_off();
            }
            mb = bt; dirty = 1;
        }
        while ((c = keyboard_getchar()) >= 0) {
            dirty = 1;
            if (c == '\n') go = 1;
            else if (!user.has_pw) continue;
            else if (c == '\b') { if (lpw_n) lpw_n--; }
            else if (c == KEY_ESC) lpw_n = 0;
            else if (c >= 32 && c < 256 && lpw_n < 63) { lpw[lpw_n++] = (char)c; lerr = 0; }
        }
        if (go) {
            if (login_try()) break;
            dirty = 1;
        }
        usb_poll(); net_poll();
        uint64_t now = timer_ticks();
        if (now - last >= 50) dirty = 1;              /* часовник и мигащ курсор */
        if (dirty) { login_draw(); gfx_present(); dirty = 0; last = now; }
        __asm__ volatile("hlt");
    }
    if (a.px && b.px) {                                /* от екрана за вход към работния плот */
        login_draw(); gfx_copy(&a, &screen);
        compose_draw(); gfx_copy(&b, &screen);
        fade_to(&a, &b);
    }
    kfree(a.px); kfree(b.px);
}

/* ---------- екран при грешка в ядрото ---------- */
static void panic_screen(const char *name, uint64_t rip) {
    int w = 560, h = 190, x = (W - w) / 2, y = (H - h) / 2;
    gfx_rect(&screen, 0, 0, W, H, HEXA(0x000000, 140));
    gfx_rrect(&screen, x, y, w, h, 18, HEX(0x3a0f18), HEXA(0xff6b6b, 120));
    gfx_text(&screen, &font_title, x + 28, y + 26, "Zenys спря поради грешка", HEX(0xffffff));
    char s[96];
    ksprintf(s, "Причина: %s", name);
    gfx_text(&screen, &font_ui, x + 28, y + 72, s, HEX(0xffd0d0));
    ksprintf(s, "Адрес: %p", rip);
    gfx_text(&screen, &font_mono, x + 28, y + 98, s, HEX(0xffd0d0));
    gfx_text(&screen, &font_ui, x + 28, y + 136, "Рестартирайте компютъра (Ctrl+Alt+Del).", HEX(0xffffff));
    gfx_present();
}
extern void (*panic_hook)(const char *name, uint64_t rip);

/* ---------- щракане с мишката ---------- */
static void on_click(void) {
    int dy = dock_y();
    if (menu_open) {
        int x = menu_x(), y = menu_y();
        if (inside(mx, my, x, y, MENU_W, MENU_H)) {
            for (int i = 0; i < NMENU; i++)
                if (inside(mx, my, x + 22 + (i % 6) * CELL_W, grid_y() + (i / 6) * CELL_H, CELL_W, CELL_H)) {
                    open_app(i); menu_open = 0; return;
                }
            int fy = y + MENU_H - 60, px = x + MENU_W - 22 - 40;
            if (inside(mx, my, px, fy + 10, 40, 40)) power_off();
            if (inside(mx, my, px - 108, fy + 10, 100, 40)) reboot();
            return;
        }
        menu_open = 0;
        if (inside(mx, my, dock_item_x(0), dy, 2 * DOCK_SLOT, DOCK_H)) return;
    }
    if (inside(mx, my, W - 16 - 186 + 12, dy + 12, 44, 36)) { keyboard_toggle_layout(); return; }   /* EN/БГ */
    if (install_available() && inst.state != INST_DONE && inside(mx, my, 16, dy, 300, DOCK_H)) {    /* подсказка */
        for (int i = 0; i < NMENU; i++) if (apps[i].kind == K_INSTALL) open_app(i);
        return;
    }
    if ((upd.state == UPD_AVAILABLE || upd.state == UPD_DONE) && inside(mx, my, 16, dy, 300, DOCK_H)) {
        for (int i = 0; i < NMENU; i++) if (apps[i].kind == K_SETTINGS) open_app(i);
        return;
    }
    /* лента на задачите */
    if (inside(mx, my, dock_x(), dy, dock_w(), DOCK_H)) {
        if (inside(mx, my, dock_item_x(0), dy, 2 * DOCK_SLOT, DOCK_H)) { menu_open = 1; return; }
        for (int i = 0; i < NDOCK; i++)
            if (inside(mx, my, dock_item_x(i + 2), dy, DOCK_SLOT, DOCK_H)) {
                int t = top_win();
                if (t >= 0 && wins[t].app == dock_apps[i]) minimize_win(t);   /* второ щракване скрива */
                else open_app(dock_apps[i]);
                return;
            }
        int ex[MAXWIN], ne = dock_extra(ex);
        for (int k = 0; k < ne; k++)
            if (inside(mx, my, dock_item_x(2 + NDOCK + k), dy, DOCK_SLOT, DOCK_H)) {
                int wi = ex[k];
                if (wi == top_win()) minimize_win(wi);
                else { wins[wi].min = 0; raise_win(wi); }
                return;
            }
        return;
    }
    /* прозорци – отгоре надолу */
    for (int i = nwin - 1; i >= 0; i--) {
        struct win *w = &wins[i];
        if (w->min || !inside(mx, my, w->x, w->y, w->w, w->h)) continue;
        raise_win(i); w = &wins[nwin - 1];
        int bx, by; win_buttons(w, &bx, &by);
        if (inside(mx, my, bx + 72, by, 34, 28)) {
            if (w->pwi) { process_kill(pwins[w->pwi - 1].pid); uwin_sync(); }   /* затваряне = край на програмата */
            else close_win(nwin - 1);
            return;
        }
        if (inside(mx, my, bx, by, 34, 28)) { minimize_win(nwin - 1); return; }
        if (inside(mx, my, bx + 36, by, 34, 28)) { maximize_toggle(w); return; }
        if (w->pwi && my >= w->y + TITLE_H) {           /* щракване в програмата */
            struct pwin *p = &pwins[w->pwi - 1];
            int px, py; pw_content(w, &px, &py);
            uwin_push(p, EV_DOWN, mx - px, my - py, 1);
            pdown_pwi = w->pwi;
            return;
        }
        if (!w->max && !w->pwi) {                        /* ръбове: смяна на размера */
            int r = mx >= w->x + w->w - 8, b = my >= w->y + w->h - 8;
            if (mx >= w->x + w->w - 18 && my >= w->y + w->h - 18) r = b = 1;
            if (r || b) {
                resize = nwin - 1; rs_mode = r | b << 1;
                rs_mx = mx; rs_my = my; rs_w = w->w; rs_h = w->h;
                return;
            }
        }
        if (my < w->y + TITLE_H) {
            uint64_t now = timer_ticks();
            if (title_click_app == w->app && now - title_click_t < 45) {   /* двойно щракване */
                maximize_toggle(w); title_click_app = -1; return;
            }
            title_click_app = w->app; title_click_t = now;
        }
        if (apps[w->app].kind == K_SOON &&
            inside(mx, my, w->x + w->w - 120, w->y + w->h - 58, 100, 38)) { close_win(nwin - 1); return; }
        if (my < w->y + TITLE_H) {
            if (w->max) {                                /* влачене на увеличен прозорец го възстановява */
                int fx = (mx - w->x) * w->rw / w->w;
                maximize_toggle(w);
                w->x = mx - fx; w->y = my - TITLE_H / 2;
            }
            drag = nwin - 1; drag_dx = mx - w->x; drag_dy = my - w->y; return;
        }
        if (apps[w->app].kind == K_FILES) files_click(w);
        if (apps[w->app].kind == K_INSTALL) install_click(w);
        if (apps[w->app].kind == K_SETTINGS) settings_click(w);
        return;
    }
}

static void on_key(int c) {
    if (c == KEY_WIN) { menu_open = !menu_open; return; }
    if (c == KEY_ESC && (menu_open || !fdlg)) { menu_open = 0; return; }
    if (top_win() < 0 || menu_open) return;
    int kind = apps[wins[nwin - 1].app].kind;
    if (wins[nwin - 1].pwi) { uwin_push(&pwins[wins[nwin - 1].pwi - 1], EV_KEY, 0, 0, c); return; }
    if (kind == K_NOTES) { notes_key(c); return; }
    if (kind == K_FILES) {
        if (fdlg) { dlg_key(c); return; }
        if (c == '\b') files_up();
        else if (c == '\n') files_open_sel();
        else if (c == KEY_DEL) dlg_open(4);
        else if (fcount > 0 && (c == KEY_RIGHT || c == KEY_LEFT)) {
            fsel = fsel < 0 ? 0 : fsel + (c == KEY_RIGHT ? 1 : -1);
            if (fsel < 0) fsel = 0;
            if (fsel >= fcount) fsel = fcount - 1;
        }
        return;
    }
    if (kind != K_TERM) return;
    if (c == '\n') {
        tinput[tlen] = 0;
        kprintf("zenys> %s\n", tinput);
        char line[TCOLS]; memcpy(line, tinput, tlen + 1);
        tlen = 0;
        shell_exec(line);
    } else if (c == '\b') { while (tlen && is_cont(tinput[tlen - 1])) tlen--; if (tlen) tlen--; }
    else if (((c >= 32 && c < 127) || c >= 0x400) && tlen < TCOLS - 10) tlen += utf8_put(tinput + tlen, c);
}

void desktop_run(void) {
    W = screen.w; H = screen.h;
    mx = W / 2; my = H / 2;
    read_cpu_name();

    /* тапет, мащабиран до екрана, и размазано копие за „стъклените“ панели */
    wall = gfx_new_surface(W, H);
    blur = gfx_new_surface(W, H);
    gfx_scale(&wall, wallpaper_data, 1280, 720);
    gfx_copy(&blur, &wall);
    gfx_blur(&blur, 14, 3);

    console_hook = term_putc;
    panic_hook = panic_screen;
    kprintf("Zenys " ZENYS_VERSION " - type 'help' for commands.\n");
    kprintf("Try: programs, run hello, run mandel, ls, ps\n");
    login_run();

    uint64_t last_frame = 0, last_check = 0;
    for (;;) {
        int dx, dy, dz, b, c;
        if (mouse_poll(&dx, &dy, &dz, &b)) {
            for (int i = nwin - 1; dz && i >= 0; i--) {         /* колелце: превъртане */
                struct win *w = &wins[i];
                if (w->min || !inside(mx, my, w->x, w->y, w->w, w->h)) continue;
                int kind = apps[w->app].kind;
                if (kind == K_FILES) {
                    int gx, gy, cols, rows; files_geom(w, &gx, &gy, &cols, &rows);
                    int maxs = cols ? (fcount + cols - 1) / cols - rows : 0;
                    fscroll += dz > 0 ? 1 : -1;
                    if (fscroll > maxs) fscroll = maxs;
                    if (fscroll < 0) fscroll = 0;
                } else if (kind == K_NOTES) {
                    nscroll += dz * 3;
                    if (nscroll < 0) nscroll = 0;
                }
                break;
            }
            mx += dx; my += dy;
            mx = mx < 0 ? 0 : mx >= W ? W - 1 : mx;
            my = my < 0 ? 0 : my >= H ? H - 1 : my;
            if ((b & 1) && !(mbtn & 1)) on_click();
            if (pdown_pwi) {                                /* влачене / пускане в прозорец на програма */
                for (int i = 0; i < nwin; i++) if (wins[i].pwi == pdown_pwi) {
                    int px, py; pw_content(&wins[i], &px, &py);
                    struct pwin *p = &pwins[pdown_pwi - 1];
                    if (dx || dy) uwin_push(p, EV_MOVE, mx - px, my - py, 1);
                    if (!(b & 1)) uwin_push(p, EV_UP, mx - px, my - py, 1);
                }
                if (!(b & 1)) pdown_pwi = 0;
            }
            if (!(b & 1)) drag = resize = -1;
            if (resize >= 0 && resize < nwin) {
                struct win *w = &wins[resize];
                int minw = apps[w->app].kind == K_FILES ? 620 : 360, minh = 240;
                if (rs_mode & 1) { w->w = rs_w + mx - rs_mx; if (w->w < minw) w->w = minw; if (w->x + w->w > W) w->w = W - w->x; }
                if (rs_mode & 2) { w->h = rs_h + my - rs_my; if (w->h < minh) w->h = minh; if (w->y + w->h > H) w->h = H - w->y; }
            }
            if (drag >= 0 && drag < nwin) {
                wins[drag].x = mx - drag_dx;
                wins[drag].y = my - drag_dy;
                if (wins[drag].y < 0) wins[drag].y = 0;
            }
            mbtn = b; dirty = 1;
        }
        while ((c = keyboard_getchar()) >= 0) { on_key(c); dirty = 1; }

        struct rtc_time t;
        uint64_t now = timer_ticks();
        if (now - last_check >= 50) {               /* на всеки 0,5 с: мигащ курсор, часовник */
            last_check = now;
            rtc_read(&t);
            if (t.min != last_min || nwin) { last_min = t.min; dirty = 1; }
        }
        net_poll();
        usb_poll();
        if (usb.changed) {                             /* флашка е свързана или извадена */
            usb.changed = 0;
            if (!usb.storage && is_usb_path(fpath)) memcpy(fpath, "/", 2);
            if (find_app_win_kind(K_FILES) >= 0) files_load();
            dirty = 1;
        }
        sched_reap();
        uwin_sync();
        if (uwin_dirty) { uwin_dirty = 0; dirty = 1; }
        { static int last_upd = -1; if (upd.state != last_upd) { last_upd = upd.state; dirty = 1; } }
        if (dirty && now != last_frame) { compose(); dirty = 0; last_frame = now; }
        if (sched_others_ready()) sched_yield();     /* даваме време на програмите */
        else __asm__ volatile("hlt");
    }
}
