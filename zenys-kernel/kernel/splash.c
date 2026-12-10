/* Екранът при стартиране: тапетът, логото на Zenys и въртящ се кръг, че системата зарежда.
 * GRUB показва същата картина (build/splash.png), така че преходът е без черен екран. */
#include "kernel.h"
#include "gfx.h"
#include "assets.h"

static struct surface bg;            /* готовият фон: тапет + лого */
static int ready, spin_y;

/* синус в 1/16384, четвърт период в 64 стъпки (пълен кръг = 256) */
static const short qsin[65] = { 0, 402, 804, 1205, 1606, 2006, 2404, 2801, 3196, 3590, 3981, 4370, 4756, 5139, 5520, 5897, 6270, 6639, 7005, 7366, 7723, 8076, 8423, 8765, 9102, 9434, 9760, 10080, 10394, 10702, 11003, 11297, 11585, 11866, 12140, 12406, 12665, 12916, 13160, 13395, 13623, 13842, 14053, 14256, 14449, 14635, 14811, 14978, 15137, 15286, 15426, 15557, 15679, 15791, 15893, 15986, 16069, 16143, 16207, 16261, 16305, 16340, 16364, 16379, 16384 };
static int isin(int a) { a &= 255; int q = a & 63; switch (a >> 6) { case 0: return qsin[q]; case 1: return qsin[64 - q]; case 2: return -qsin[q]; default: return -qsin[64 - q]; } }
static int icos(int a) { return isin(a + 64); }
static uint64_t started;

int splash_active(void) { return ready; }

void splash_start(void) {
    int W = screen.w, H = screen.h;
    bg = gfx_new_surface(W, H);
    if (!bg.px) return;
    gfx_scale(&bg, wallpaper_data, 1280, 720);
    gfx_rect(&bg, 0, 0, W, H, RGBA(4, 10, 30, 110));
    int ly = H / 2 - 170 * H / 720;
    gfx_image(&bg, (W - SPLASH_LOGO_W) / 2, ly, SPLASH_LOGO_W, SPLASH_LOGO_H, splash_logo_data, 1);
    spin_y = ly + SPLASH_LOGO_H + 70;
    ready = 1;
    started = timer_ticks();
    splash_frame();
}

/* един кадър: дъга от 40 точки с избледняваща опашка, един оборот за ~0,9 секунди */
void splash_frame(void) {
    if (!ready) return;
    gfx_copy(&screen, &bg);
    int cx = screen.w / 2, head = (int)((timer_ticks() - started) * 256 / 90);
    for (int i = 0; i < 40; i++) {
        int ang = head - (39 - i) * 7;
        int x = cx + (22 * isin(ang) + 8192) / 16384, y = spin_y - (22 * icos(ang) - 8192) / 16384;
        gfx_circle(&screen, x, y, 3, RGBA(255, 225, 160, 30 + 225 * i / 39));
    }
    gfx_present();
}

/* показва логото поне ms милисекунди от началото, за да не мигне само за миг */
void splash_hold(int ms) {
    if (!ready) return;
    while ((timer_ticks() - started) * 10 < (uint64_t)ms) {
        splash_frame();
        for (uint64_t t = timer_ticks(); timer_ticks() < t + 3;) __asm__ volatile("hlt");
    }
}

/* фонът (без кръга) – за плавния преход */
const struct surface *splash_surface(void) { return ready ? &bg : 0; }
