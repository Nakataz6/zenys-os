/* Zenys – графичен десктоп: тапет, лента на задачите, меню „Старт“, прозорци, терминал */
#include "kernel.h"
#include "gfx.h"
#include "assets.h"
#include "sched.h"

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
enum { K_SOON, K_TERM, K_MONITOR };
struct app { const char *name; const uint32_t *i52, *i38, *i26; int kind; };
static const struct app apps[] = {
    { "Файлове",       ICON_FILES_52, ICON_FILES_38, ICON_FILES_26, K_SOON },
    { "Браузър",       ICON_BROWSER_52, ICON_BROWSER_38, ICON_BROWSER_26, K_SOON },
    { "Терминал",      ICON_TERMINAL_52, ICON_TERMINAL_38, ICON_TERMINAL_26, K_TERM },
    { "Бележник",      ICON_NOTES_52, ICON_NOTES_38, ICON_NOTES_26, K_SOON },
    { "Магазин",       ICON_STORE_52, ICON_STORE_38, ICON_STORE_26, K_SOON },
    { "Снимки",        ICON_PHOTOS_52, ICON_PHOTOS_38, ICON_PHOTOS_26, K_SOON },
    { "Музика",        ICON_MUSIC_52, ICON_MUSIC_38, ICON_MUSIC_26, K_SOON },
    { "Видео",         ICON_VIDEO_52, ICON_VIDEO_38, ICON_VIDEO_26, K_SOON },
    { "Калкулатор",    ICON_CALC_52, ICON_CALC_38, ICON_CALC_26, K_SOON },
    { "Монитор",       ICON_MONITOR_52, ICON_MONITOR_38, ICON_MONITOR_26, K_MONITOR },
    { "Помощник Зени", ICON_ZENI_52, ICON_ZENI_38, ICON_ZENI_26, K_SOON },
    { "Настройки",     ICON_SETTINGS_52, ICON_SETTINGS_38, ICON_SETTINGS_26, K_SOON },
};
#define NAPPS (int)(sizeof(apps) / sizeof(apps[0]))
static const int dock_apps[] = { 0, 1, 2, 6, 4, 9 };
#define NDOCK 6

/* ---------- прозорци ---------- */
#define MAXWIN 8
#define TITLE_H 44
struct win { int app, x, y, w, h; };
static struct win wins[MAXWIN];      /* подредени отдолу нагоре; последният е отгоре (активен) */
static int nwin;
static int drag = -1, drag_dx, drag_dy;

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
static int dock_w(void) { return 24 + 2 * DOCK_SLOT + 13 + NDOCK * DOCK_SLOT; }
static int dock_x(void) { return (W - dock_w()) / 2; }
static int dock_y(void) { return H - 12 - DOCK_H; }
static int dock_item_x(int i) { return dock_x() + 12 + (i < 2 ? i * DOCK_SLOT : 2 * DOCK_SLOT + 13 + (i - 2) * DOCK_SLOT); }

#define MENU_W 560
#define MENU_H 356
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

static void open_app(int a) {
    int i = find_win(a);
    if (i >= 0) { raise_win(i); return; }
    if (nwin == MAXWIN) close_win(0);
    struct win w = { a, 0, 0, 440, 230 };
    if (apps[a].kind == K_TERM)    { w.w = 640; w.h = 400; }
    if (apps[a].kind == K_MONITOR) { w.w = 540; w.h = 500; }
    w.x = 90 + nwin * 34; w.y = 60 + nwin * 30;
    if (w.x + w.w > W - 20) w.x = W - 20 - w.w;
    if (w.y + w.h > dock_y() - 10) w.y = dock_y() - 10 - w.h;
    wins[nwin++] = w;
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
    int top = nwin ? wins[nwin - 1].app : -1;
    for (int i = 0; i < NDOCK; i++) {
        int a = dock_apps[i], ix = dock_item_x(i + 2);
        if (a == top || inside(mx, my, ix, y, DOCK_SLOT, DOCK_H)) gfx_rrect(&screen, ix + 2, y + 5, 46, 50, 13, C_HOVER, 0);
        gfx_image(&screen, ix + 6, y + 10, 38, 38, apps[a].i38, 1);
        if (a == top) gfx_rrect_grad(&screen, ix + 16, y + 53, 18, 4, 2, C_BLUE, C_ORANGE);
        else if (find_win(a) >= 0) gfx_rrect(&screen, ix + 22, y + 53, 6, 4, 2, HEX(0x7fb0ff), 0);
    }
}

static void draw_tray(struct rtc_time *t) {
    int w = 150, x = W - 16 - w, y = dock_y();
    gfx_shadow(&screen, x, y, w, DOCK_H, 20, 18, 90);
    gfx_glass(&screen, &blur, x, y, w, DOCK_H, 20, C_GLASS, C_LINE);
    gfx_rrect(&screen, x + 18, y + 19, 32, 22, 6, 0, C_LINE);
    text_c(&font_bold, x + 34, y + 21, "EN", C_TEXT);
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
    for (int i = 0; i < NAPPS; i++) {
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
    gfx_text(&screen, &font_bold, w->x + 48, w->y + 13, a->name, focused ? C_TEXT : C_MUTED);
    gfx_rect(&screen, w->x + 1, w->y + TITLE_H, w->w - 2, 1, C_LINE);
    int bx, by; win_buttons(w, &bx, &by);
    for (int i = 0; i < 3; i++) {
        int x = bx + i * 36;
        if (inside(mx, my, x, by, 34, 28)) gfx_rrect(&screen, x, by, 34, 28, 8, i == 2 ? HEX(0xe5484d) : C_HOVER, 0);
    }
    uint32_t ic = focused ? C_TEXT : C_MUTED;
    gfx_rect(&screen, bx + 11, by + 14, 12, 1, ic);
    gfx_rrect(&screen, bx + 36 + 11, by + 8, 12, 12, 2, 0, ic);
    gfx_line(&screen, bx + 72 + 12, by + 9, bx + 72 + 22, by + 19, 1, ic);
    gfx_line(&screen, bx + 72 + 22, by + 9, bx + 72 + 12, by + 19, 1, ic);

    int cx = w->x + 20, cy = w->y + TITLE_H + 14;
    if (a->kind == K_TERM) {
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
        gfx_text(&screen, &font_title, cx + 54, cy, "Zenys Kernel 0.3", C_TEXT);
        gfx_text(&screen, &font_small, cx + 55, cy + 30, "x86_64 · написано от нулата · без Linux", C_MUTED);
        uint64_t up = timer_ticks() / 100, total = boot.mem_kb, fr = mm_free_kb();
        const char *labels[] = { "Процесор", "Памет", "Свободна", "Екран", "Работи от" };
        char vals[5][64];
        ksprintf(vals[0], "%s", cpu_name[0] ? cpu_name : "—");
        ksprintf(vals[1], "%lu MiB", total / 1024);
        ksprintf(vals[2], "%lu MiB", (fr > total ? total : fr) / 1024);
        ksprintf(vals[3], "%u x %u, 32 бита", (unsigned)W, (unsigned)H);
        ksprintf(vals[4], "%lu мин %lu сек", up / 60, up % 60);
        for (int i = 0; i < 5; i++) {
            int y = cy + 60 + i * 28;
            gfx_text(&screen, &font_ui, cx, y, labels[i], C_MUTED);
            gfx_text(&screen, &font_ui, cx + 120, y, vals[i], C_TEXT);
            gfx_rect(&screen, cx, y + 23, w->w - 40, 1, HEXA(0x96b4ff, 18));
        }
        /* процеси */
        int y = cy + 60 + 5 * 28 + 14;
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

static void compose(void) {
    struct rtc_time t; rtc_read(&t);
    gfx_copy(&screen, &wall);
    draw_widget(&t);
    for (int i = 0; i < nwin; i++) draw_window(&wins[i], i == nwin - 1 && !menu_open);
    draw_hint();
    draw_tray(&t);
    if (menu_open) draw_menu();
    draw_dock();
    draw_cursor();
    gfx_present();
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
            for (int i = 0; i < NAPPS; i++)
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
    /* лента на задачите */
    if (inside(mx, my, dock_x(), dy, dock_w(), DOCK_H)) {
        if (inside(mx, my, dock_item_x(0), dy, 2 * DOCK_SLOT, DOCK_H)) { menu_open = 1; return; }
        for (int i = 0; i < NDOCK; i++)
            if (inside(mx, my, dock_item_x(i + 2), dy, DOCK_SLOT, DOCK_H)) { open_app(dock_apps[i]); return; }
        return;
    }
    /* прозорци – отгоре надолу */
    for (int i = nwin - 1; i >= 0; i--) {
        struct win *w = &wins[i];
        if (!inside(mx, my, w->x, w->y, w->w, w->h)) continue;
        raise_win(i); w = &wins[nwin - 1];
        int bx, by; win_buttons(w, &bx, &by);
        if (inside(mx, my, bx + 72, by, 34, 28) || inside(mx, my, bx, by, 34, 28)) { close_win(nwin - 1); return; }
        if (apps[w->app].kind == K_SOON &&
            inside(mx, my, w->x + w->w - 120, w->y + w->h - 58, 100, 38)) { close_win(nwin - 1); return; }
        if (my < w->y + TITLE_H) { drag = nwin - 1; drag_dx = mx - w->x; drag_dy = my - w->y; }
        return;
    }
}

static void on_key(int c) {
    if (c == KEY_WIN) { menu_open = !menu_open; return; }
    if (c == KEY_ESC) { menu_open = 0; return; }
    if (!nwin || apps[wins[nwin - 1].app].kind != K_TERM || menu_open) return;
    if (c == '\n') {
        tinput[tlen] = 0;
        kprintf("zenys> %s\n", tinput);
        char line[TCOLS]; memcpy(line, tinput, tlen + 1);
        tlen = 0;
        shell_exec(line);
    } else if (c == '\b') { if (tlen) tlen--; }
    else if (c >= 32 && c < 127 && tlen < TCOLS - 10) tinput[tlen++] = (char)c;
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
    kprintf("Zenys Kernel 0.3 - type 'help' for commands.\n");
    kprintf("Try: programs, run hello, run counter, ps\n");

    uint64_t last_frame = 0, last_check = 0;
    for (;;) {
        int dx, dy, b, c;
        if (mouse_poll(&dx, &dy, &b)) {
            mx += dx; my += dy;
            mx = mx < 0 ? 0 : mx >= W ? W - 1 : mx;
            my = my < 0 ? 0 : my >= H ? H - 1 : my;
            if ((b & 1) && !(mbtn & 1)) on_click();
            if (!(b & 1)) drag = -1;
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
        sched_reap();
        if (dirty && now != last_frame) { compose(); dirty = 0; last_frame = now; }
        if (sched_others_ready()) sched_yield();     /* даваме време на програмите */
        else __asm__ volatile("hlt");
    }
}
