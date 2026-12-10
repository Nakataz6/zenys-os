/* Прост команден ред */
#include "kernel.h"

size_t kstrlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int kstrcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
int kstrncmp(const char *a, const char *b, size_t n) {
    for (; n; n--, a++, b++) { if (*a != *b) return (unsigned char)*a - (unsigned char)*b; if (!*a) return 0; }
    return 0;
}
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) {
    void *r = d;
    if (!(((uintptr_t)d | (uintptr_t)s | n) & 7)) {          /* бързо копиране по 8 байта */
        size_t q = n / 8;
        __asm__ volatile("rep movsq" : "+D"(d), "+S"(s), "+c"(q) : : "memory");
    } else {
        __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
    }
    return r;
}

void power_off(void) {
    outw(0x604, 0x2000);              /* QEMU */
    outw(0xB004, 0x2000);             /* Bochs, стари QEMU */
    outw(0x4004, 0x3400);             /* VirtualBox */
    kprintf("Power off is not supported on this machine yet.\n");
}

void reboot(void) {
    while (inb(0x64) & 2) {}
    outb(0x64, 0xFE);                 /* рестарт чрез клавиатурния контролер */
    for (;;) __asm__ volatile("hlt");
}

void shell_exec(char *line) {
    if (!*line) return;
    if (!kstrcmp(line, "help")) {
        kprintf("Commands: help, clear, info, mem, uptime, date, echo <text>, color, reboot, poweroff, panic\n");
    } else if (!kstrcmp(line, "clear")) {
        console_clear();
    } else if (!kstrcmp(line, "info")) {
        kprintf("Zenys 0.2 (x86_64)\nMemory: %lu MiB\n", boot.mem_kb / 1024);
    } else if (!kstrcmp(line, "uptime")) {
        uint64_t t = timer_ticks();
        kprintf("Uptime: %lu.%lu s\n", t / 100, (t % 100) / 10);
    } else if (!kstrncmp(line, "echo ", 5)) {
        kprintf("%s\n", line + 5);
    } else if (!kstrcmp(line, "color")) {
        for (int i = 0; i < 16; i++) { console_set_color((uint8_t)i, BLACK); kprintf("#"); }
        console_set_color(LGRAY, BLACK); kprintf("\n");
    } else if (!kstrcmp(line, "mem")) {
        kprintf("Total: %lu MiB, free: %lu MiB, heap used: %lu KiB\n",
                boot.mem_kb / 1024, mm_free_kb() / 1024, mm_heap_used() / 1024);
    } else if (!kstrcmp(line, "date")) {
        struct rtc_time t; rtc_read(&t);
        kprintf("%u.%u.%u  %u:%u%u:%u%u\n", t.day, t.mon, t.year, t.hour, t.min / 10, t.min % 10, t.sec / 10, t.sec % 10);
    } else if (!kstrcmp(line, "poweroff")) {
        power_off();
    } else if (!kstrcmp(line, "reboot")) {
        reboot();
    } else if (!kstrcmp(line, "panic")) {
        /* тест на обработката на грешки: истинско делене на 0 от процесора */
        __asm__ volatile("xor %%ecx, %%ecx; mov $1, %%eax; xor %%edx, %%edx; div %%ecx" ::: "eax", "ecx", "edx");
    } else {
        kprintf("Unknown command: %s (type 'help')\n", line);
    }
}

void shell_run(void) {
    char line[128]; size_t len = 0;
    kprintf("\nType 'help' for a list of commands.\n");
    for (;;) {
        console_set_color(LGREEN, BLACK); kprintf("zenys> ");
        console_set_color(LGRAY, BLACK);
        len = 0;
        for (;;) {
            int c = keyboard_getchar();
            if (c < 0) { __asm__ volatile("hlt"); continue; }   /* чакаме прекъсване */
            if (c == '\n') { console_putc('\n'); break; }
            if (c == '\b') { if (len) { len--; console_putc('\b'); } continue; }
            if (c >= 32 && c < 127 && len < sizeof(line) - 1) { line[len++] = (char)c; console_putc((char)c); }
        }
        line[len] = 0;
        shell_exec(line);
    }
}
