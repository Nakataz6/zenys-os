/* Калкулатор – програма със собствен прозорец */
#include "zenys.h"

#define WW 320
#define WH 452
static const char *keys[5][4] = {
    { "C", "±", "%", "÷" }, { "7", "8", "9", "×" }, { "4", "5", "6", "−" }, { "1", "2", "3", "+" }, { "0", "", ".", "=" },
};
static char cur[32] = "0", hist[64];
static double acc;
static int op, fresh = 1, err, pressed_r = -1, pressed_c = -1;

/* число към текст: до 12 значещи цифри, без излишни нули */
static void fmt_num(double v, char *o) {
    if (v != v || v > 1e15 || v < -1e15) { str_cat(o, "Грешка"); err = 1; return; }
    int n = 0;
    if (v < 0) { o[n++] = '-'; v = -v; }
    long ip = (long)v;
    double fr = v - ip;
    n += fmt_int(o + n, ip);
    int digits = n - (o[0] == '-'), dec = 12 - digits;
    if (dec > 9) dec = 9;
    long scale = 1; for (int i = 0; i < dec; i++) scale *= 10;
    long f = (long)(fr * scale + 0.5);
    if (f >= scale) { /* закръгляне нагоре */
        n = 0; if (o[0] == '-') n = 1;
        n += fmt_int(o + n, ip + 1); f = 0;
    }
    if (f && dec > 0) {
        char d[16]; int k = 0;
        for (int i = 0; i < dec; i++) { d[dec - 1 - i] = '0' + f % 10; f /= 10; }
        k = dec; while (k && d[k - 1] == '0') k--;
        if (k) { o[n++] = '.'; for (int i = 0; i < k; i++) o[n++] = d[i]; }
    }
    o[n] = 0;
}
static double parse(const char *s) {
    double v = 0, sc = 0; int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    for (; *s; s++) {
        if (*s == '.') { sc = 1; continue; }
        v = v * 10 + (*s - '0');
        if (sc) sc *= 10;
    }
    if (sc) v /= sc;
    return neg ? -v : v;
}
static const char *op_sym(int o) { return o == 1 ? " + " : o == 2 ? " − " : o == 3 ? " × " : o == 4 ? " ÷ " : ""; }

static void apply(void) {
    double b = parse(cur);
    if (op == 1) acc += b; else if (op == 2) acc -= b; else if (op == 3) acc *= b;
    else if (op == 4) { if (b == 0) { cur[0] = 0; str_cat(cur, "Делене на 0"); err = 1; op = 0; return; } acc /= b; }
    else acc = b;
    cur[0] = 0; fmt_num(acc, cur);
}

static void press(const char *k) {
    if (err && *k != 'C') return;
    int len = strlen(cur);
    if (*k >= '0' && *k <= '9') {
        if (fresh) { cur[0] = 0; len = 0; fresh = 0; }
        if (len == 1 && cur[0] == '0') len = 0;
        if (len < 14) { cur[len] = *k; cur[len + 1] = 0; }
    } else if (*k == '.') {
        if (fresh) { cur[0] = '0'; cur[1] = 0; len = 1; fresh = 0; }
        for (int i = 0; i < len; i++) if (cur[i] == '.') return;
        cur[len] = '.'; cur[len + 1] = 0;
    } else if (*k == 'C') {
        cur[0] = '0'; cur[1] = 0; acc = 0; op = 0; fresh = 1; err = 0; hist[0] = 0;
    } else if (!str_cmp(k, "±")) {
        if (cur[0] == '-') memcpy(cur, cur + 1, len); else if (!(len == 1 && cur[0] == '0')) { for (int i = len; i >= 0; i--) cur[i + 1] = cur[i]; cur[0] = '-'; }
    } else if (*k == '%') {
        double v = parse(cur) / 100; cur[0] = 0; fmt_num(v, cur); fresh = 1;
    } else if (*k == '=') {
        if (op) {
            hist[0] = 0; char a[32] = ""; fmt_num(acc, a);
            str_cat(hist, a); str_cat(hist, op_sym(op)); str_cat(hist, cur); str_cat(hist, " =");
            apply(); op = 0; fresh = 1;
        }
    } else if (*k == 8) {                                            /* Backspace */
        if (!fresh && len > 0) { cur[--len] = 0; if (!len || (len == 1 && cur[0] == '-')) { cur[0] = '0'; cur[1] = 0; fresh = 1; } }
    } else {                                                         /* + − × ÷ */
        int o = !str_cmp(k, "+") ? 1 : !str_cmp(k, "−") ? 2 : !str_cmp(k, "×") ? 3 : 4;
        if (!fresh || !op) apply();
        op = o; fresh = 1;
        hist[0] = 0; str_cat(hist, cur); str_cat(hist, op_sym(op));
    }
}

static void key_rect(int r, int c, int *x, int *y, int *w, int *h) {
    *x = 16 + c * 74; *y = 150 + r * 58; *w = 66; *h = 50;
    if (r == 4 && c == 0) *w = 66 * 2 + 8;
}

static void draw(void) {
    clear(0xFF0f1733);
    round_rect(12, 12, WW - 24, 120, 14, 0xFF0a1128, 0x30ffffff);
    int hw = text_width(hist, F_UI);
    text(WW - 28 - hw, 28, hist, F_UI, 0xFF9aa8cc);
    int f = F_BIG, cw = text_width(cur, F_BIG);
    if (cw > WW - 56) { f = F_TITLE; cw = text_width(cur, F_TITLE); }
    text(WW - 28 - cw, f == F_BIG ? 64 : 80, cur, f, err ? 0xFFff8a8a : 0xFFffffff);
    for (int r = 0; r < 5; r++)
        for (int c = 0; c < 4; c++) {
            const char *k = keys[r][c];
            if (!*k) continue;
            int x, y, w, h; key_rect(r, c, &x, &y, &w, &h);
            int on = r == pressed_r && c == pressed_c;
            if (c == 3) grad_rect(x, y, w, h, 14, on ? 0xFFffb35c : 0xFFf39a3c, on ? 0xFFe5702a : 0xFFd9772a);
            else if (r == 0) round_rect(x, y, w, h, 14, on ? 0xFF56627e : 0xFF3b4663, 0);
            else round_rect(x, y, w, h, 14, on ? 0xFF3b4a78 : 0xFF222d52, 0x22ffffff);
            if (r == 4 && c == 3) grad_rect(x, y, w, h, 14, on ? 0xFF7aa8ff : 0xFF4d8dff, 0xFF2459d6);
            text_center(x + w / 2, y + 12, k, F_TITLE, 0xFFffffff);
        }
    flip();
}

int main(void) {
    if (win_create(WW, WH, "Калкулатор")) { print("calc: no window\n"); return 1; }
    draw();
    struct zevent e;
    for (;;) {
        int changed = 0;
        while (poll_event(&e)) {
            if (e.type == EV_DOWN) {
                for (int r = 0; r < 5; r++) for (int c = 0; c < 4; c++) {
                    int x, y, w, h; key_rect(r, c, &x, &y, &w, &h);
                    if (*keys[r][c] && e.x >= x && e.x < x + w && e.y >= y && e.y < y + h) { pressed_r = r; pressed_c = c; press(keys[r][c]); }
                }
                changed = 1;
            } else if (e.type == EV_UP) { pressed_r = pressed_c = -1; changed = 1; }
            else if (e.type == EV_KEY) {
                int k = e.key; char s[2] = { (char)k, 0 };
                if ((k >= '0' && k <= '9') || k == '.' || k == '%') press(s);
                else if (k == ',') press(".");
                else if (k == '+') press("+");
                else if (k == '-') press("−");
                else if (k == '*' || k == 'x') press("×");
                else if (k == '/') press("÷");
                else if (k == '\n' || k == '=') press("=");
                else if (k == '\b') { s[0] = 8; press(s); }
                else if (k == K_ESC || k == 'c' || k == K_DEL) press("C");
                changed = 1;
            }
        }
        if (changed) draw();
        sleep_ms(15);
    }
}
