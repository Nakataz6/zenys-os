/* Zenys – входна точка на ядрото */
#include "kernel.h"
#include "gfx.h"

void kmain(uint64_t mbi) {
    console_init();
    multiboot_parse(mbi);

    console_set_color(WHITE, BLUE);
    kprintf("                    Zenys Kernel 0.2 - written from scratch                     ");
    console_set_color(LGRAY, BLACK);
    kprintf("\n");

    idt_init();          kprintf("[ OK ] Interrupts (IDT + PIC)\n");
    mm_init(mbi);        kprintf("[ OK ] Memory: %lu MiB, free %lu MiB\n", boot.mem_kb / 1024, mm_free_kb() / 1024);
    timer_init(100);     kprintf("[ OK ] Timer 100 Hz\n");
    keyboard_init();     kprintf("[ OK ] Keyboard\n");
    mouse_init();        kprintf("[ OK ] Mouse\n");
    __asm__ volatile("sti");

    if (gfx_init()) {
        kprintf("[ OK ] Graphics %ux%u\n", boot.fb_w, boot.fb_h);
        console_disable_vga();
        desktop_run();
    }
    kprintf("[INFO] No graphics mode - starting text shell\n");
    shell_run();
}
