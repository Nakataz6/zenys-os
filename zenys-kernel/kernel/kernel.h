#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#ifndef ZENYS_BUILD
#define ZENYS_BUILD 0
#define ZENYS_VERSION "1.0.0"
#endif

/* Портове вход/изход */
static inline void outb(uint16_t port, uint8_t v) { __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port)); }
static inline uint8_t inb(uint16_t port) { uint8_t v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline uint16_t inw(uint16_t port) { uint16_t v; __asm__ volatile("inw %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline void outw(uint16_t port, uint16_t v) { __asm__ volatile("outw %0, %1" : : "a"(v), "Nd"(port)); }
static inline void outl(uint16_t port, uint32_t v) { __asm__ volatile("outl %0, %1" : : "a"(v), "Nd"(port)); }
static inline uint32_t inl(uint16_t port) { uint32_t v; __asm__ volatile("inl %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline void io_wait(void) { outb(0x80, 0); }

/* Регистри, записани от isr.asm (в обратен ред на push) */
struct regs {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8, rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
};

/* Информация от GRUB (Multiboot2) */
struct boot_info {
    uint64_t mem_kb;                      /* обща памет */
    uint64_t mmap_addr; uint32_t mmap_size, mmap_entry;
    uint64_t fb_addr; uint32_t fb_pitch, fb_w, fb_h; uint8_t fb_bpp, fb_type;
    uint32_t mod_start, mod_end;          /* модул от GRUB (инсталационният пакет) */
    uint8_t rsdp[36]; int has_rsdp;       /* ACPI (копие от GRUB) */
};
extern struct boot_info boot;
void multiboot_parse(uint64_t mbi);

/* Памет */
void mm_init(uint64_t mbi_addr);
void *kmalloc(size_t n);
void kfree(void *p);
uint64_t mm_free_kb(void);
uint64_t mm_heap_used(void);

/* Текстов екран + сериен порт */
void console_init(void);
void console_clear(void);
void console_set_color(uint8_t fg, uint8_t bg);
void console_putc(char c);
void console_disable_vga(void);
extern void (*console_hook)(char c);   /* допълнителен изход (напр. прозорец „Терминал“) */
void kprintf(const char *fmt, ...);
void serial_init(void);
void serial_putc(char c);

/* Прекъсвания, таймер, клавиатура, мишка, часовник */
void idt_init(void);
void timer_init(uint32_t hz);
uint64_t timer_ticks(void);
void *mmio_map(uint64_t phys, uint64_t size);      /* регистри на устройство, без кеш */
void keyboard_init(void);
int keyboard_getchar(void);   /* -1 ако няма натиснат клавиш */
void keyboard_irq(void);
void keyboard_scancode(uint8_t sc);
#define KEY_WIN    0x100
#define KEY_UP     0x101
#define KEY_DOWN   0x102
#define KEY_LEFT   0x103
#define KEY_RIGHT  0x104
#define KEY_HOME   0x105
#define KEY_END    0x106
#define KEY_DEL    0x107
#define KEY_PGUP   0x108
#define KEY_PGDN   0x109
#define KEY_CTRL_S 0x110
#define KEY_ESC    27
/* кодове >= 0x400 са Unicode символи (кирилица от българската подредба) */
int keyboard_layout_bg(void);
void keyboard_toggle_layout(void);
void mouse_init(void);
void mouse_irq(void);
void mouse_inject(int dx, int dy, int wheel, int buttons);
int mouse_poll(int *dx, int *dy, int *wheel, int *buttons);   /* 1 ако има ново движение */
struct rtc_time { int sec, min, hour, day, mon, year; };
void rtc_read(struct rtc_time *t);
static inline uint64_t irq_save(void) { uint64_t f; __asm__ volatile("pushfq; pop %0; cli" : "=r"(f) : : "memory"); return f; }
static inline void irq_restore(uint64_t f) { __asm__ volatile("push %0; popfq" : : "r"(f) : "memory", "cc"); }

/* Помощни (string) */
size_t kstrlen(const char *s);
int memcmp(const void *a, const void *b, size_t n);
int kstrcmp(const char *a, const char *b);
int kstrncmp(const char *a, const char *b, size_t n);
void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void ksprintf(char *buf, const char *fmt, ...);

void shell_run(void);
void shell_exec(char *line);
void power_off(void);
void reboot(void);
void pci_list(void);
void desktop_run(void);

enum { BLACK, BLUE, GREEN, CYAN, RED, MAGENTA, BROWN, LGRAY,
       DGRAY, LBLUE, LGREEN, LCYAN, LRED, LMAGENTA, YELLOW, WHITE };
