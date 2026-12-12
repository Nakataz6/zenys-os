/* Четене на информацията, която GRUB подава (Multiboot2) */
#include "kernel.h"

struct boot_info boot;

void multiboot_parse(uint64_t mbi) {
    uint8_t *p = (uint8_t *)(mbi + 8);
    for (;;) {
        uint32_t type = *(uint32_t *)p, size = *(uint32_t *)(p + 4);
        if (type == 0) break;
        switch (type) {
        case 4:   /* основна информация за паметта (KiB) */
            boot.mem_kb = *(uint32_t *)(p + 8) + *(uint32_t *)(p + 12) + 1024;
            break;
        case 6:   /* карта на паметта */
            boot.mmap_entry = *(uint32_t *)(p + 8);
            boot.mmap_addr = (uint64_t)(p + 16);
            boot.mmap_size = size - 16;
            break;
        case 3:   /* модул (първият): инсталационният пакет */
            if (!boot.mod_start) { boot.mod_start = *(uint32_t *)(p + 8); boot.mod_end = *(uint32_t *)(p + 12); }
            break;
        case 14:  /* ACPI 1.0 RSDP */
        case 15:  /* ACPI 2.0+ RSDP */
            if (!boot.has_rsdp || type == 15) {
                uint32_t n = size - 8; if (n > 36) n = 36;
                memcpy(boot.rsdp, p + 8, n); boot.has_rsdp = 1;
            }
            break;
        case 8:   /* framebuffer (графичен режим) */
            boot.fb_addr  = *(uint64_t *)(p + 8);
            boot.fb_pitch = *(uint32_t *)(p + 16);
            boot.fb_w     = *(uint32_t *)(p + 20);
            boot.fb_h     = *(uint32_t *)(p + 24);
            boot.fb_bpp   = *(uint8_t *)(p + 28);
            boot.fb_type  = *(uint8_t *)(p + 29);
            break;
        }
        p += (size + 7) & ~7u;
    }
}
