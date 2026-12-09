/* Прост команден ред */
#include "kernel.h"

size_t kstrlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int kstrcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
int kstrncmp(const char *a, const char *b, size_t n) {
    for (; n; n--, a++, b++) { if (*a != *b) return (unsigned char)*a - (unsigned char)*b; if (!*a) return 0; }
    return 0;
}
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }

static void reboot(void) {
    while (inb(0x64) & 2) {}
    outb(0x64, 0xFE);                 /* рестарт чрез клавиатурния контролер */
    for (;;) __asm__ volatile("hlt");
}

static void execute(char *line) {
    if (!*line) return;
    if (!kstrcmp(line, "help")) {
        kprintf("Commands: help, clear, info, uptime, echo <text>, color, reboot, panic\n");
    } else if (!kstrcmp(line, "clear")) {
        console_clear();
    } else if (!kstrcmp(line, "info")) {
        kprintf("Zenys 0.1 (x86_64)\nMemory: %lu MiB\n", total_memory_kb / 1024);
    } else if (!kstrcmp(line, "uptime")) {
        uint64_t t = timer_ticks();
        kprintf("Uptime: %lu.%lu s\n", t / 100, (t % 100) / 10);
    } else if (!kstrncmp(line, "echo ", 5)) {
        kprintf("%s\n", line + 5);
    } else if (!kstrcmp(line, "color")) {
        for (int i = 0; i < 16; i++) { console_set_color((uint8_t)i, BLACK); kprintf("#"); }
        console_set_color(LGRAY, BLACK); kprintf("\n");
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
        execute(line);
    }
}
