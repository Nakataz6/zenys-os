/* PS/2 мишка (IRQ12) */
#include "kernel.h"

static volatile int acc_dx, acc_dy, acc_dz, btn, moved;
static uint8_t packet[4];
static int idx, psize = 3;

static void wait_write(void) { for (int i = 0; i < 100000 && (inb(0x64) & 2); i++) {} }
static void wait_read(void)  { for (int i = 0; i < 100000 && !(inb(0x64) & 1); i++) {} }
static void mouse_cmd(uint8_t c) {
    wait_write(); outb(0x64, 0xD4);
    wait_write(); outb(0x60, c);
    wait_read();  inb(0x60);                       /* потвърждение (0xFA) */
}

void mouse_init(void) {
    if (inb(0x64) == 0xFF) return;                 /* няма PS/2 контролер */
    wait_write(); outb(0x64, 0xA8);                /* включваме втория PS/2 порт */
    wait_write(); outb(0x64, 0x20);                /* четем конфигурацията */
    wait_read();  uint8_t st = inb(0x60) | 2;      /* разрешаваме IRQ12 */
    st &= ~0x20;                                   /* и часовника на мишката */
    wait_write(); outb(0x64, 0x60);
    wait_write(); outb(0x60, st);
    mouse_cmd(0xF6);                               /* настройки по подразбиране */
    /* включваме колелцето (IntelliMouse): честота 200, 100, 80, после питаме за ID */
    mouse_cmd(0xF3); mouse_cmd(200);
    mouse_cmd(0xF3); mouse_cmd(100);
    mouse_cmd(0xF3); mouse_cmd(80);
    mouse_cmd(0xF2);
    wait_read();
    if (inb(0x60) == 3) psize = 4;
    mouse_cmd(0xF4);                               /* започни да изпращаш данни */
    for (int i = 0; i < 64 && (inb(0x64) & 1); i++) inb(0x60);   /* изчистваме останали байтове */
    idx = 0;
}

void mouse_irq(void) {
    if ((inb(0x64) & 0x21) != 0x21) return;        /* няма данни от мишката */
    uint8_t b = inb(0x60);
    /* първият байт на пакета винаги има бит 3 и няма битове за препълване –
       иначе сме изгубили синхрон (напр. байт 0xFA за потвърждение) */
    if (idx == 0 && ((b & 0x08) == 0 || (b & 0xC0))) return;
    packet[idx++] = b;
    if (idx < psize) return;
    idx = 0;
    if (packet[0] & 0xC0) return;                  /* препълване */
    int dx = packet[1] - ((packet[0] & 0x10) ? 256 : 0);
    int dy = packet[2] - ((packet[0] & 0x20) ? 256 : 0);
    acc_dx += dx; acc_dy -= dy;                    /* при PS/2 оста Y е обърната */
    if (psize == 4) acc_dz += (int8_t)packet[3];
    btn = packet[0] & 7;
    moved = 1;
}

int mouse_poll(int *dx, int *dy, int *wheel, int *buttons) {
    if (!moved) return 0;
    __asm__ volatile("cli");
    *dx = acc_dx; *dy = acc_dy; *wheel = acc_dz; *buttons = btn;
    acc_dx = acc_dy = acc_dz = 0; moved = 0;
    __asm__ volatile("sti");
    return 1;
}

/* движение от USB мишка (Y вече е надолу = положително) */
void mouse_inject(int dx, int dy, int wheel, int buttons) {
    uint64_t f = irq_save();
    acc_dx += dx; acc_dy += dy; acc_dz += wheel; btn = buttons & 7; moved = 1;
    irq_restore(f);
}
