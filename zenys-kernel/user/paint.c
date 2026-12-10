/* Рисуване – рисуване с мишката */
#include "zenys.h"

#define WW 680
#define WH 480
#define BAR 56
static const unsigned colors[] = { 0xFF101010, 0xFFffffff, 0xFFe5484d, 0xFFf39a3c, 0xFFf3c75c, 0xFF61d68a,
                                   0xFF2f7bff, 0xFF8b5cf6, 0xFFff7aa2, 0xFF8a5a3c };
#define NCOL 10
static const int sizes[] = { 3, 8, 18 };
static int col = 6, size = 1, down, lx, ly;

static void draw_bar(void) {
    fill_rect(0, 0, WW, BAR, 0xFF141d3e);
    fill_rect(0, BAR - 1, WW, 1, 0x30ffffff);
    for (int i = 0; i < NCOL; i++) {
        int x = 14 + i * 34;
        if (i == col) circle(x + 13, 28, 16, 0xFFe9eefc);
        circle(x + 13, 28, 12, colors[i]);
        if (colors[i] == 0xFF101010) circle(x + 13, 28, 12, 0x40ffffff), circle(x + 13, 28, 11, colors[i]);
    }
    for (int i = 0; i < 3; i++) {
        int x = 372 + i * 40;
        round_rect(x, 10, 34, 36, 9, i == size ? 0x602f7bff : 0x18ffffff, i == size ? 0xFF6fa3ff : 0);
        circle(x + 17, 28, sizes[i] / 2 + 1, 0xFFe9eefc);
    }
    round_rect(WW - 118, 12, 104, 32, 9, 0x26ffffff, 0x30ffffff);
    text_center(WW - 66, 18, "Изчисти", F_UI, 0xFFe9eefc);
}

static void clear_canvas(void) { fill_rect(0, BAR, WW, WH - BAR, 0xFFffffff); }

int main(void) {
    if (win_create(WW, WH, "Рисуване")) return 1;
    draw_bar(); clear_canvas(); flip();
    struct zevent e;
    for (;;) {
        int changed = 0;
        while (poll_event(&e)) {
            if (e.type == EV_DOWN) {
                if (e.y < BAR) {
                    for (int i = 0; i < NCOL; i++) { int x = 14 + i * 34; if (e.x >= x && e.x < x + 28) col = i; }
                    for (int i = 0; i < 3; i++) { int x = 372 + i * 40; if (e.x >= x && e.x < x + 34) size = i; }
                    if (e.x >= WW - 118 && e.x < WW - 14) clear_canvas();
                    draw_bar();
                } else {
                    down = 1; lx = e.x; ly = e.y;
                    circle(e.x, e.y, sizes[size] / 2, colors[col]);
                }
                changed = 1;
            } else if (e.type == EV_MOVE && down) {
                int y = e.y < BAR + sizes[size] / 2 ? BAR + sizes[size] / 2 : e.y;
                line(lx, ly, e.x, y, sizes[size], colors[col]);
                lx = e.x; ly = y; changed = 1;
            } else if (e.type == EV_UP) down = 0;
            else if (e.type == EV_KEY && (e.key == 'c' || e.key == K_DEL)) { clear_canvas(); changed = 1; }
        }
        if (changed) { draw_bar(); flip(); }
        sleep_ms(10);
    }
}
