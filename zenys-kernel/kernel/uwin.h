/* Прозорци на потребителските програми */
#pragma once
#include "kernel.h"
#include "gfx.h"

#define MAXPW 6
#define PW_MAXW 900
#define PW_MAXH 560

enum { EV_NONE, EV_KEY, EV_DOWN, EV_UP, EV_MOVE };
struct zevent { int type, x, y, key; };

struct pwin {
    int used, pid, w, h;
    char title[48];
    struct surface back, front;      /* програмата рисува в back; FLIP го копира във front */
    struct zevent q[64];
    int qh, qt;
};
extern struct pwin pwins[MAXPW];
extern volatile int uwin_dirty;      /* десктопът трябва да прерисува */

void uwin_push(struct pwin *p, int type, int x, int y, int key);
void uwin_free(struct pwin *p);
struct regs *uwin_syscall(struct regs *r, int pid);
