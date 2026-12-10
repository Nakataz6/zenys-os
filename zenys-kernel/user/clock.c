/* Часовник – аналогов часовник с дата на български */
#include "zenys.h"

#define WW 360
#define WH 436
#define PI 3.14159265358979

static double fsin(double x) {                     /* синус с ред на Тейлър */
    while (x > PI) x -= 2 * PI;
    while (x < -PI) x += 2 * PI;
    double t = x, s = x, x2 = x * x;
    for (int i = 1; i < 10; i++) { t *= -x2 / ((2 * i) * (2 * i + 1)); s += t; }
    return s;
}
static double fcos(double x) { return fsin(x + PI / 2); }

static const char *wdays[] = { "неделя", "понеделник", "вторник", "сряда", "четвъртък", "петък", "събота" };
static const char *months[] = { "януари", "февруари", "март", "април", "май", "юни", "юли", "август",
                                "септември", "октомври", "ноември", "декември" };

static void hand(int cx, int cy, double ang, int len, int back, int th, unsigned c) {
    double s = fsin(ang), co = fcos(ang);
    line(cx - (int)(s * back), cy + (int)(co * back), cx + (int)(s * len), cy - (int)(co * len), th, c);
}

static void two(char *o, int v) { o[0] = '0' + v / 10; o[1] = '0' + v % 10; o[2] = 0; }

static void draw(struct ztime *t) {
    int cx = WW / 2, cy = 168, R = 140;
    clear(0xFF0f1733);
    circle(cx, cy + 4, R + 6, 0x50000000);
    circle(cx, cy, R + 4, 0xFF2f7bff);
    circle(cx, cy, R, 0xFF151f45);
    circle(cx, cy, R - 10, 0xFF101834);
    for (int i = 0; i < 60; i++) {
        double a = i * PI / 30, s = fsin(a), c = fcos(a);
        int big = i % 5 == 0, r1 = R - (big ? 26 : 16), r2 = R - 12;
        line(cx + (int)(s * r1), cy - (int)(c * r1), cx + (int)(s * r2), cy - (int)(c * r2), big ? 3 : 1, big ? 0xFFe9eefc : 0x709aa8cc);
    }
    for (int h = 1; h <= 12; h++) {
        char n[4]; fmt_int(n, h);
        double a = h * PI / 6;
        int r = R - 46;
        int tx = cx + (int)(fsin(a) * r), ty = cy - (int)(fcos(a) * r);
        text_center(tx, ty - 11, n, F_BOLD, 0xFFcfd8f3);
    }
    double sec = t->sec, mn = t->min + sec / 60, hr = (t->hour % 12) + mn / 60;
    hand(cx, cy, hr * PI / 6, 64, 12, 7, 0xFFe9eefc);
    hand(cx, cy, mn * PI / 30, 100, 14, 5, 0xFFe9eefc);
    hand(cx, cy, sec * PI / 30, 112, 22, 2, 0xFFf39a3c);
    circle(cx, cy, 8, 0xFFf39a3c);
    circle(cx, cy, 3, 0xFF151f45);

    char s[64] = "", b[4];
    two(b, t->hour); str_cat(s, b); str_cat(s, ":");
    two(b, t->min);  str_cat(s, b); str_cat(s, ":");
    two(b, t->sec);  str_cat(s, b);
    text_center(cx, 312, s, F_BIG, 0xFFffffff);
    char d[64] = ""; char n[8];
    str_cat(d, wdays[t->wday % 7]); str_cat(d, ", ");
    fmt_int(n, t->day); str_cat(d, n); str_cat(d, " ");
    str_cat(d, months[(t->mon + 11) % 12]); str_cat(d, " ");
    fmt_int(n, t->year); str_cat(d, n);
    text_center(cx, 398, d, F_UI, 0xFF9aa8cc);
    flip();
}

int main(void) {
    if (win_create(WW, WH, "Часовник")) return 1;
    struct ztime t; int last = -1;
    struct zevent e;
    for (;;) {
        while (poll_event(&e)) {}
        get_time(&t);
        if (t.sec != last) { last = t.sec; draw(&t); }
        sleep_ms(100);
    }
}
