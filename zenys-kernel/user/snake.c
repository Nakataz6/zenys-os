/* Змийче – игра със стрелките */
#include "zenys.h"

#define CW 24
#define CH 18
#define CELL 20
#define TOP 44
#define WW (CW * CELL)
#define WH (CH * CELL + TOP)

static int sx[CW * CH], sy[CW * CH], len, dir, ndir, fx, fy, score, best, over, paused, started;
static unsigned long seed;
static int rnd(int n) { seed = seed * 6364136223846793005UL + 1442695040888963407UL; return (int)((seed >> 33) % n); }

static void place_food(void) {
    for (;;) {
        fx = rnd(CW); fy = rnd(CH);
        int ok = 1;
        for (int i = 0; i < len; i++) if (sx[i] == fx && sy[i] == fy) ok = 0;
        if (ok) return;
    }
}
static void reset(void) {
    len = 4; dir = ndir = 0; score = 0; over = 0; paused = 0; started = 0;
    for (int i = 0; i < len; i++) { sx[i] = 8 - i; sy[i] = CH / 2; }
    place_food();
}
static const int ddx[] = { 1, 0, -1, 0 }, ddy[] = { 0, 1, 0, -1 };   /* дясно, долу, ляво, горе */

static void step(void) {
    if ((ndir + 2) % 4 != dir) dir = ndir;
    int nx = sx[0] + ddx[dir], ny = sy[0] + ddy[dir];
    if (nx < 0 || ny < 0 || nx >= CW || ny >= CH) { over = 1; return; }
    for (int i = 0; i < len - 1; i++) if (sx[i] == nx && sy[i] == ny) { over = 1; return; }
    int grow = nx == fx && ny == fy;
    if (grow && len < CW * CH) len++;
    for (int i = len - 1; i > 0; i--) { sx[i] = sx[i - 1]; sy[i] = sy[i - 1]; }
    sx[0] = nx; sy[0] = ny;
    if (grow) { score += 10; if (score > best) best = score; place_food(); }
}

static void draw(void) {
    clear(0xFF0f1733);
    char s[48] = "Точки: ", n[16];
    fmt_int(n, score); str_cat(s, n);
    text(14, 12, s, F_BOLD, 0xFFe9eefc);
    char b[48] = "Рекорд: "; fmt_int(n, best); str_cat(b, n);
    text(WW - 14 - text_width(b, F_UI), 12, b, F_UI, 0xFF9aa8cc);
    fill_rect(0, TOP, WW, WH - TOP, 0xFF0b1229);
    for (int y = 0; y < CH; y++) for (int x = (y & 1); x < CW; x += 2) fill_rect(x * CELL, TOP + y * CELL, CELL, CELL, 0xFF0e1630);
    circle(fx * CELL + CELL / 2, TOP + fy * CELL + CELL / 2, 7, 0xFFf39a3c);
    for (int i = len - 1; i >= 0; i--) {
        unsigned c = i == 0 ? 0xFF7ee0a1 : (i & 1) ? 0xFF3fbf73 : 0xFF35a865;
        round_rect(sx[i] * CELL + 1, TOP + sy[i] * CELL + 1, CELL - 2, CELL - 2, 6, c, 0);
    }
    if (over || paused || !started) {
        round_rect(WW / 2 - 160, WH / 2 - 50, 320, 100, 16, 0xE0101834, 0x60ffffff);
        text_center(WW / 2, WH / 2 - 34, over ? "Край на играта" : paused ? "Пауза" : "Змийче", F_TITLE, 0xFFffffff);
        text_center(WW / 2, WH / 2 + 8, over ? "Enter – нова игра" : paused ? "Интервал – продължи" : "Натиснете стрелка за старт", F_UI, 0xFF9aa8cc);
    }
    flip();
}

int main(void) {
    if (win_create(WW, WH, "Змийче")) return 1;
    seed = (unsigned long)uptime_ms() * 2654435761UL + 1;
    reset();
    long next = uptime_ms();
    struct zevent e;
    int dirty = 1;
    for (;;) {
        while (poll_event(&e)) {
            if (e.type != EV_KEY) continue;
            int k = e.key;
            if (!over && (k == K_RIGHT || k == K_DOWN || k == K_UP || k == 'd' || k == 's' || k == 'w')) started = 1;
            if (k == K_RIGHT || k == 'd') ndir = 0;
            else if (k == K_DOWN || k == 's') ndir = 1;
            else if (k == K_LEFT || k == 'a') ndir = 2;
            else if (k == K_UP || k == 'w') ndir = 3;
            else if (k == '\n' && over) reset();
            else if (k == ' ' && !over) paused = !paused;
            dirty = 1;
        }
        long now = uptime_ms();
        if (now >= next) {
            next = now + 110;
            if (!over && !paused && started) { step(); dirty = 1; }
        }
        if (dirty) { draw(); dirty = 0; }
        sleep_ms(10);
    }
}
