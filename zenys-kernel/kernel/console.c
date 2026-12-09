/* VGA текстов режим 80x25 + сериен порт COM1 */
#include "kernel.h"

#define COLS 80
#define ROWS 25
#define COM1 0x3F8

static volatile uint16_t *const vga = (uint16_t *)0xB8000;
static int row, col;
static uint8_t color = LGRAY | (BLACK << 4);

void serial_init(void) {
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x80);
    outb(COM1 + 0, 0x03);   /* 38400 бода */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);
    outb(COM1 + 2, 0xC7);
    outb(COM1 + 4, 0x0B);
}

void serial_putc(char c) {
    if (c == '\n') serial_putc('\r');
    while (!(inb(COM1 + 5) & 0x20)) {}
    outb(COM1, (uint8_t)c);
}

static void move_cursor(void) {
    uint16_t pos = (uint16_t)(row * COLS + col);
    outb(0x3D4, 14); outb(0x3D5, pos >> 8);
    outb(0x3D4, 15); outb(0x3D5, pos & 0xFF);
}

void console_set_color(uint8_t fg, uint8_t bg) { color = (uint8_t)(fg | (bg << 4)); }

void console_clear(void) {
    for (int i = 0; i < COLS * ROWS; i++) vga[i] = (uint16_t)(' ' | (color << 8));
    row = col = 0;
    move_cursor();
}

void console_init(void) { serial_init(); console_clear(); }

static void scroll(void) {
    for (int i = 0; i < COLS * (ROWS - 1); i++) vga[i] = vga[i + COLS];
    for (int i = COLS * (ROWS - 1); i < COLS * ROWS; i++) vga[i] = (uint16_t)(' ' | (color << 8));
    row = ROWS - 1;
}

void console_putc(char c) {
    serial_putc(c);
    if (c == '\n') { col = 0; row++; }
    else if (c == '\b') {
        if (col > 0) { col--; vga[row * COLS + col] = (uint16_t)(' ' | (color << 8)); }
    } else {
        vga[row * COLS + col] = (uint16_t)((uint8_t)c | (color << 8));
        if (++col == COLS) { col = 0; row++; }
    }
    if (row == ROWS) scroll();
    move_cursor();
}

static void put_num(uint64_t n, int base, int neg) {
    char buf[32]; int i = 0;
    if (n == 0) buf[i++] = '0';
    while (n) { buf[i++] = "0123456789abcdef"[n % base]; n /= base; }
    if (neg) buf[i++] = '-';
    while (i--) console_putc(buf[i]);
}

/* Поддържа: %s %c %d %u %x %p %% и префикс l (64 бита) */
void kprintf(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    for (; *fmt; fmt++) {
        if (*fmt != '%') { console_putc(*fmt); continue; }
        fmt++;
        int lng = 0;
        while (*fmt == 'l') { lng = 1; fmt++; }
        switch (*fmt) {
        case 's': { const char *s = va_arg(ap, const char *); while (s && *s) console_putc(*s++); break; }
        case 'c': console_putc((char)va_arg(ap, int)); break;
        case 'd': { int64_t v = lng ? va_arg(ap, int64_t) : va_arg(ap, int);
                    put_num(v < 0 ? (uint64_t)-v : (uint64_t)v, 10, v < 0); break; }
        case 'u': put_num(lng ? va_arg(ap, uint64_t) : va_arg(ap, unsigned), 10, 0); break;
        case 'x': put_num(lng ? va_arg(ap, uint64_t) : va_arg(ap, unsigned), 16, 0); break;
        case 'p': console_putc('0'); console_putc('x'); put_num(va_arg(ap, uint64_t), 16, 0); break;
        case '%': console_putc('%'); break;
        default: console_putc('%'); console_putc(*fmt);
        }
    }
    va_end(ap);
}
