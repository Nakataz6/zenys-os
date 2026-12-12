/* Zenys – входна точка на ядрото */
#include "kernel.h"
#include "install.h"
#include "gfx.h"
#include "sched.h"
#include "fs.h"
#include "net.h"
#include "usb.h"

static void usb_thread(void *a) {
    (void)a;
    usb_start();
    for (;;) { usb_poll(); usb_service(); ksleep(10); }
}

static void ehci_thread(void *a) {
    (void)a;
    for (;;) { ehci_service(); ksleep(250); }
}

void kmain(uint64_t mbi) {
    console_init();
    multiboot_parse(mbi);

    console_set_color(WHITE, BLUE);
    {                                                    /* синя лента на целия ред (80 знака) */
        char t[81], *m = "Zenys " ZENYS_VERSION " - written from scratch";
        int n = kstrlen(m), l = (80 - n) / 2;
        for (int i = 0; i < 80; i++) t[i] = i >= l && i < l + n ? m[i - l] : ' ';
        t[80] = 0;
        kprintf("%s", t);
    }
    console_set_color(LGRAY, BLACK);
    kprintf("\n");

    gdt_init();          kprintf("[ OK ] GDT + TSS (ring 0 / ring 3)\n");
    idt_init();          kprintf("[ OK ] Interrupts (IDT + PIC)\n");
    mm_init(mbi);        kprintf("[ OK ] Memory: %lu MiB, free %lu MiB\n", boot.mem_kb / 1024, mm_free_kb() / 1024);
    /* логото на Zenys – веднага, още преди драйверите (GRUB вече показва същата картина) */
    int gfx = gfx_init();
    if (gfx) splash_start();
    timer_init(100);     kprintf("[ OK ] Timer 100 Hz\n");
    keyboard_init();     kprintf("[ OK ] Keyboard\n");
    mouse_init();        kprintf("[ OK ] Mouse\n");
    /* FPU/SSE: разрешаваме, за да могат програмите да смятат с дробни числа */
    uint64_t cr0, cr4;
    __asm__ volatile("mov %%cr0, %0; mov %%cr4, %1" : "=r"(cr0), "=r"(cr4));
    cr0 = (cr0 & ~(1ULL << 2)) | (1ULL << 1);              /* без емулация, с наблюдение */
    cr4 |= (1ULL << 9) | (1ULL << 10);                     /* OSFXSR, OSXMMEXCPT */
    __asm__ volatile("mov %0, %%cr0; mov %1, %%cr4" : : "r"(cr0), "r"(cr4));
    kprintf("[ OK ] FPU/SSE\n");
    sched_init();        kprintf("[ OK ] Scheduler\n");
    if (disk_init()) {
        kprintf("[ OK ] Disk (%s): %s, %u MB\n", disk.bus, disk.model, (unsigned)(disk.sectors / 2048));
        if (fat_mount()) kprintf("[ OK ] FAT32 \"%s\", free %lu MB\n", fat_label(), fat_free_bytes() >> 20);
        else kprintf("[INFO] Disk has no FAT32 file system\n");
    } else kprintf("[INFO] No disk found\n");
    if (usb_init()) kprintf("[ OK ] USB controller (xHCI), %d ports\n", usb.ports);
    if (ehci_init()) kprintf("[ OK ] USB 2 controller (EHCI)\n");
    net_init();
    __asm__ volatile("sti");
    if (ehci_present()) kthread_spawn("ehci", ehci_thread, 0);
    if (usb.controller) kthread_spawn("usb", usb_thread, 0);
#ifdef TEST_AUTOINSTALL
    install_start();                     /* само за автоматичните тестове (make TEST=autoinstall) */
#endif

    if (gfx) {
        kprintf("[ OK ] Graphics %ux%u\n", boot.fb_w, boot.fb_h);
        console_disable_vga();
        desktop_run();
    }
    kprintf("[INFO] No graphics mode - starting text shell\n");
    shell_run();
}
