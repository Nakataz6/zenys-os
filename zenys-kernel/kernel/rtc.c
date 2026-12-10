/* Часовник на компютъра (CMOS RTC) */
#include "kernel.h"

static uint8_t cmos(uint8_t reg) { outb(0x70, reg); return inb(0x71); }
static int bcd(int v) { return (v & 15) + (v >> 4) * 10; }

void rtc_read(struct rtc_time *t) {
    while (cmos(0x0A) & 0x80) {}                   /* изчакваме края на обновяването */
    t->sec = cmos(0x00); t->min = cmos(0x02); t->hour = cmos(0x04);
    t->day = cmos(0x07); t->mon = cmos(0x08); t->year = cmos(0x09);
    uint8_t b = cmos(0x0B);
    if (!(b & 4)) {                                /* стойностите са в BCD */
        t->sec = bcd(t->sec); t->min = bcd(t->min); t->hour = bcd(t->hour & 0x7F) | (t->hour & 0x80);
        t->day = bcd(t->day); t->mon = bcd(t->mon); t->year = bcd(t->year);
    }
    if (!(b & 2) && (t->hour & 0x80)) t->hour = ((t->hour & 0x7F) + 12) % 24;
    t->year += 2000;
}
