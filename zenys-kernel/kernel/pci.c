/* PCI шина: четене на конфигурацията на устройствата */
#include "kernel.h"
#include "fs.h"

static uint32_t addr(int bus, int dev, int fn, int off) {
    return 0x80000000u | (uint32_t)bus << 16 | (uint32_t)dev << 11 | (uint32_t)fn << 8 | (off & 0xFC);
}
uint32_t pci_read(int bus, int dev, int fn, int off) { outl(0xCF8, addr(bus, dev, fn, off)); return inl(0xCFC); }
void pci_write(int bus, int dev, int fn, int off, uint32_t v) { outl(0xCF8, addr(bus, dev, fn, off)); outl(0xCFC, v); }

/* намира първото устройство от даден клас (напр. 01/06/01 = SATA контролер AHCI) */
int pci_find_class(int cls, int sub, int prog, int *b, int *d, int *f) {
    for (int bus = 0; bus < 256; bus++)
        for (int dev = 0; dev < 32; dev++)
            for (int fn = 0; fn < 8; fn++) {
                uint32_t id = pci_read(bus, dev, fn, 0);
                if ((id & 0xFFFF) == 0xFFFF) { if (fn == 0) break; continue; }
                uint32_t c = pci_read(bus, dev, fn, 8);
                if ((int)(c >> 24) == cls && (int)((c >> 16) & 0xFF) == sub && (int)((c >> 8) & 0xFF) == prog) {
                    *b = bus; *d = dev; *f = fn;
                    return 1;
                }
                if (fn == 0 && !(pci_read(bus, dev, 0, 0x0C) & 0x00800000)) break;   /* не е многофункционално */
            }
    return 0;
}
