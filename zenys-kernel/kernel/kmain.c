/* Zenys – входна точка на ядрото */
#include "kernel.h"

uint64_t total_memory_kb;

/* Чете количеството памет от информацията, подадена от GRUB (Multiboot2) */
static void parse_multiboot(uint64_t mbi) {
    uint8_t *p = (uint8_t *)(mbi + 8);
    for (;;) {
        uint32_t type = *(uint32_t *)p, size = *(uint32_t *)(p + 4);
        if (type == 0) break;
        if (type == 4) {   /* basic memory info: mem_lower, mem_upper (KiB) */
            uint32_t lower = *(uint32_t *)(p + 8), upper = *(uint32_t *)(p + 12);
            total_memory_kb = lower + upper + 1024;
        }
        p += (size + 7) & ~7u;
    }
}

void kmain(uint64_t mbi) {
    console_init();
    parse_multiboot(mbi);

    console_set_color(WHITE, BLUE);
    kprintf("                    Zenys Kernel 0.1 - written from scratch                     ");
    console_set_color(LGRAY, BLACK);
    kprintf("\n");

    idt_init();          kprintf("[ OK ] Interrupts (IDT + PIC)\n");
    timer_init(100);     kprintf("[ OK ] Timer 100 Hz\n");
    keyboard_init();     kprintf("[ OK ] Keyboard\n");
    kprintf("[ OK ] Memory: %lu MiB\n", total_memory_kb / 1024);
    __asm__ volatile("sti");

    shell_run();
}
