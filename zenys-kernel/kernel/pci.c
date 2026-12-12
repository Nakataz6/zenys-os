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

/* ---- команда devices: списък на устройствата и дали Zenys има драйвер ---- */
int e1000_known(uint16_t vendor, uint16_t device);
int tg3_known(uint16_t vendor, uint16_t device);

static const struct { uint16_t id; const char *name; } vendors[] = {
    { 0x8086, "Intel" }, { 0x1022, "AMD" }, { 0x1002, "AMD/ATI" }, { 0x10DE, "NVIDIA" }, { 0x10EC, "Realtek" },
    { 0x168C, "Qualcomm Atheros" }, { 0x1969, "Qualcomm Atheros" }, { 0x14E4, "Broadcom" }, { 0x14C3, "MediaTek" },
    { 0x1814, "Ralink" }, { 0x11AB, "Marvell" }, { 0x1B21, "ASMedia" }, { 0x197B, "JMicron" }, { 0x1180, "Ricoh" },
    { 0x1217, "O2 Micro" }, { 0x144D, "Samsung" }, { 0x15B7, "SanDisk/WD" }, { 0xC0A9, "Micron/Crucial" },
    { 0x1987, "Phison" }, { 0x1C5C, "SK hynix" }, { 0x126F, "Silicon Motion" }, { 0x1E0F, "Kioxia" }, { 0x1CC1, "ADATA" },
    { 0x10B9, "ULi/ALi" }, { 0x1106, "VIA" }, { 0x1039, "SiS" }, { 0x1095, "Silicon Image" }, { 0x1912, "Renesas" },
    { 0x104C, "Texas Instruments" }, { 0x1033, "NEC" }, { 0x1179, "Toshiba" }, { 0x1234, "QEMU" }, { 0x1AF4, "VirtIO" },
    { 0x1B36, "QEMU" }, { 0x15AD, "VMware" }, { 0x80EE, "VirtualBox" },
};

static const char *class_name(int c, int s, int p) {
    switch (c) {
    case 0x01:
        if (s == 0x01) return "Storage: IDE";
        if (s == 0x06) return p == 1 ? "Storage: SATA (AHCI)" : "Storage: SATA";
        if (s == 0x08) return "Storage: NVMe SSD";
        if (s == 0x04) return "Storage: RAID";
        return "Storage";
    case 0x02: return s == 0x80 ? "Network: other (Wi-Fi?)" : "Network: Ethernet";
    case 0x03: return "Display / graphics";
    case 0x04: return s == 0x03 ? "Audio (HD Audio)" : "Multimedia";
    case 0x05: return "Memory controller";
    case 0x06: return s == 0x00 ? "Host bridge" : s == 0x01 ? "ISA bridge (keyboard, clock)" : s == 0x04 ? "PCI bridge" : "Bridge";
    case 0x07: return "Communication (modem/serial)";
    case 0x08: return s == 0x05 ? "SD card reader" : "System device";
    case 0x09: return "Input device";
    case 0x0C:
        if (s == 0x03) return p == 0x30 ? "USB 3 (xHCI)" : p == 0x20 ? "USB 2 (EHCI)" : p == 0x10 ? "USB 1 (OHCI)" : p == 0x00 ? "USB 1 (UHCI)" : "USB";
        if (s == 0x05) return "SMBus";
        if (s == 0x00) return "FireWire";
        return "Serial bus";
    case 0x0D: return "Wireless (Wi-Fi / Bluetooth)";
    case 0x10: return "Encryption";
    case 0x11: return "Signal processing";
    case 0x12: return "Processing accelerator";
    case 0x13: return "Instrumentation";
    }
    return "Other";
}

/* 1 = Zenys го ползва, 0 = няма драйвер, -1 = не е нужен драйвер */
static int supported(uint16_t v, uint16_t d, int c, int s, int p) {
    if (c == 0x01) return (s == 0x06 && p == 1) || s == 0x01;
    if (c == 0x02) return e1000_known(v, d) || tg3_known(v, d);
    if (c == 0x03) return 1;                                     /* рисуваме през екрана от GRUB/UEFI */
    if (c == 0x0C && s == 0x03) return p == 0x30 || p == 0x20;
    if (c == 0x04 || c == 0x0D || c == 0x07 || (c == 0x08 && s == 0x05) || (c == 0x0C && s == 0x00)) return 0;
    return -1;
}

void pci_list(void) {
    int n = 0, missing = 0;
    kprintf("Devices (PCI). [+] = works in Zenys, [-] = no driver yet\n");
    for (int bus = 0; bus < 256; bus++)
        for (int dev = 0; dev < 32; dev++)
            for (int fn = 0; fn < 8; fn++) {
                uint32_t id = pci_read(bus, dev, fn, 0);
                if ((id & 0xFFFF) == 0xFFFF) { if (fn == 0) break; continue; }
                uint32_t c = pci_read(bus, dev, fn, 8);
                int cl = c >> 24, sc = (c >> 16) & 0xFF, pi = (c >> 8) & 0xFF;
                uint16_t v = id & 0xFFFF, d = id >> 16;
                int st = supported(v, d, cl, sc, pi);
                const char *vn = "?";
                for (unsigned k = 0; k < sizeof(vendors) / sizeof(vendors[0]); k++) if (vendors[k].id == v) vn = vendors[k].name;
                if (cl == 0x06 && sc != 0x01) { if (fn == 0 && !(pci_read(bus, dev, 0, 0x0C) & 0x00800000)) break; continue; }   /* мостове: без значение */
                kprintf("%s %04x:%04x %s - %s\n", st > 0 ? "[+]" : st == 0 ? "[-]" : "   ", v, d, class_name(cl, sc, pi), vn);
                n++; missing += st == 0;
                if (fn == 0 && !(pci_read(bus, dev, 0, 0x0C) & 0x00800000)) break;
            }
    kprintf("%d devices, %d without a driver. Send a photo of this list to add drivers.\n", n, missing);
}
