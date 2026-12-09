#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

/* Портове вход/изход */
static inline void outb(uint16_t port, uint8_t v) { __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port)); }
static inline uint8_t inb(uint16_t port) { uint8_t v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline void io_wait(void) { outb(0x80, 0); }

/* Регистри, записани от isr.asm (в обратен ред на push) */
struct regs {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8, rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
};

/* Текстов екран + сериен порт (лог за отстраняване на грешки) */
void console_init(void);
void console_clear(void);
void console_set_color(uint8_t fg, uint8_t bg);
void console_putc(char c);
void kprintf(const char *fmt, ...);
void serial_init(void);
void serial_putc(char c);

/* Прекъсвания, таймер, клавиатура */
void idt_init(void);
void timer_init(uint32_t hz);
uint64_t timer_ticks(void);
void keyboard_init(void);
int keyboard_getchar(void);   /* -1 ако няма натиснат клавиш */
void keyboard_irq(void);

/* Помощни (string) */
size_t kstrlen(const char *s);
int kstrcmp(const char *a, const char *b);
int kstrncmp(const char *a, const char *b, size_t n);
void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);

void shell_run(void);
extern uint64_t total_memory_kb;

enum { BLACK, BLUE, GREEN, CYAN, RED, MAGENTA, BROWN, LGRAY,
       DGRAY, LBLUE, LGREEN, LCYAN, LRED, LMAGENTA, YELLOW, WHITE };
