/* Твърд диск: ATA в режим PIO, за компютри с IDE или SATA в режим „IDE“.
 * Търси IDE контролерите по PCI (и стария, и „естествения“ режим с портове от BAR-овете),
 * пробва двата канала и двете устройства на всеки. LBA48 за дискове над 128 GB. */
#include "kernel.h"
#include "fs.h"

#define R_DATA  0
#define R_ERR   1
#define R_COUNT 2
#define R_LBA0  3
#define R_LBA1  4
#define R_LBA2  5
#define R_DRIVE 6
#define R_CMD   7          /* при четене: статус */

#define ST_ERR 0x01
#define ST_DRQ 0x08
#define ST_DF  0x20
#define ST_BSY 0x80

static uint16_t io, ctrl;            /* портовете на избрания канал */
static uint8_t slave, lba48;

static void delay400(void) { for (int i = 0; i < 4; i++) inb(ctrl); }

static int wait_ready(int need_drq) {
    delay400();
    for (uint32_t t = 0; t < 30000000; t++) {
        uint8_t s = inb(io + R_CMD);
        if (s & ST_BSY) continue;
        if (s & (ST_ERR | ST_DF)) return -1;
        if (!need_drq || (s & ST_DRQ)) return 0;
    }
    return -1;                                             /* изтече времето */
}

/* пита устройството IDENTIFY; 1 = ATA диск */
static int probe(uint16_t base, uint16_t cbase, int sl, uint16_t *id) {
    io = base; ctrl = cbase; slave = sl;
    uint8_t s = inb(io + R_CMD);
    if (s == 0xFF) return 0;                               /* празен канал */
    outb(ctrl, 0x02);                                      /* без прекъсвания – питаме сами */
    outb(io + R_DRIVE, 0xA0 | (sl << 4));
    delay400();
    outb(io + R_COUNT, 0); outb(io + R_LBA0, 0); outb(io + R_LBA1, 0); outb(io + R_LBA2, 0);
    outb(io + R_CMD, 0xEC);                                /* IDENTIFY */
    s = inb(io + R_CMD);
    if (s == 0 || s == 0xFF) return 0;                     /* няма устройство */
    for (uint32_t t = 0; t < 3000000 && (inb(io + R_CMD) & ST_BSY); t++) {}
    if (inb(io + R_LBA1) || inb(io + R_LBA2)) return 0;    /* не е ATA диск (напр. CD) */
    if (wait_ready(1)) return 0;
    void *d = id; int c = 256;
    __asm__ volatile("rep insw" : "+D"(d), "+c"(c) : "d"(io + R_DATA) : "memory");
    return 1;
}

static int found(uint16_t *id) {
    lba48 = (id[83] >> 10) & 1;
    uint64_t n48 = id[100] | (uint64_t)id[101] << 16 | (uint64_t)id[102] << 32 | (uint64_t)id[103] << 48;
    disk.sectors = lba48 && n48 ? n48 : (id[60] | ((uint32_t)id[61] << 16));
    for (int i = 0; i < 20; i++) { disk.model[i * 2] = id[27 + i] >> 8; disk.model[i * 2 + 1] = id[27 + i] & 0xFF; }
    disk.model[40] = 0;
    for (int i = 39; i >= 0 && disk.model[i] == ' '; i--) disk.model[i] = 0;
    disk.present = disk.sectors > 0;
    disk.bus = "IDE";
    return disk.present;
}

static int try_channel(uint16_t base, uint16_t cbase, uint16_t *id) {
    for (int sl = 0; sl < 2; sl++) if (probe(base, cbase, sl, id) && found(id)) return 1;
    return 0;
}

int ata_init(void) {
    uint16_t id[256];
    int pci_ide = 0;
    for (int bus = 0; bus < 256; bus++)
        for (int dev = 0; dev < 32; dev++)
            for (int fn = 0; fn < 8; fn++) {
                uint32_t vid = pci_read(bus, dev, fn, 0);
                if ((vid & 0xFFFF) == 0xFFFF) { if (fn == 0) break; continue; }
                uint32_t c = pci_read(bus, dev, fn, 8);
                int multi = fn == 0 && (pci_read(bus, dev, 0, 0x0C) & 0x00800000);
                if ((c >> 24) == 0x01 && ((c >> 16) & 0xFF) == 0x01) {
                    pci_ide = 1;
                    int pif = (c >> 8) & 0xFF;
                    pci_write(bus, dev, fn, 0x04, pci_read(bus, dev, fn, 0x04) | 0x01);   /* I/O портове */
                    for (int ch = 0; ch < 2; ch++) {
                        uint16_t base, cbase;
                        if (pif & (1 << (ch * 2))) {                /* естествен режим: портовете са в BAR-овете */
                            base = pci_read(bus, dev, fn, 0x10 + ch * 8) & 0xFFFC;
                            cbase = (pci_read(bus, dev, fn, 0x14 + ch * 8) & 0xFFFC) + 2;
                            if (!base || base == 0xFFFC) continue;
                        } else { base = ch ? 0x170 : 0x1F0; cbase = ch ? 0x376 : 0x3F6; }
                        if (try_channel(base, cbase, id)) return 1;
                    }
                }
                if (fn == 0 && !multi) break;
            }
    if (!pci_ide) return try_channel(0x1F0, 0x3F6, id) || try_channel(0x170, 0x376, id);
    return 0;
}

static int setup(uint64_t lba, uint8_t cmd28, uint8_t cmd48) {
    if (wait_ready(0)) return -1;
    if (lba48) {
        outb(io + R_DRIVE, 0x40 | (slave << 4));
        outb(io + R_COUNT, 0);
        outb(io + R_LBA0, lba >> 24); outb(io + R_LBA1, lba >> 32); outb(io + R_LBA2, lba >> 40);
        outb(io + R_COUNT, 1);
        outb(io + R_LBA0, lba); outb(io + R_LBA1, lba >> 8); outb(io + R_LBA2, lba >> 16);
        outb(io + R_CMD, cmd48);
    } else {
        outb(io + R_DRIVE, 0xE0 | (slave << 4) | ((lba >> 24) & 0x0F));
        outb(io + R_COUNT, 1);
        outb(io + R_LBA0, lba & 0xFF);
        outb(io + R_LBA1, (lba >> 8) & 0xFF);
        outb(io + R_LBA2, (lba >> 16) & 0xFF);
        outb(io + R_CMD, cmd28);
    }
    return wait_ready(1);
}

int ata_read(uint32_t lba, uint32_t count, void *buf) {
    uint16_t *p = buf;
    for (uint32_t i = 0; i < count; i++, p += 256) {
        if (setup(lba + i, 0x20, 0x24)) return -1;         /* READ SECTORS (EXT) */
        void *d = p; int c = 256;
        __asm__ volatile("rep insw" : "+D"(d), "+c"(c) : "d"(io + R_DATA) : "memory");
    }
    return 0;
}

int ata_write(uint32_t lba, uint32_t count, const void *buf) {
    const uint16_t *p = buf;
    for (uint32_t i = 0; i < count; i++, p += 256) {
        if (setup(lba + i, 0x30, 0x34)) return -1;         /* WRITE SECTORS (EXT) */
        const void *s = p; int c = 256;
        __asm__ volatile("rep outsw" : "+S"(s), "+c"(c) : "d"(io + R_DATA) : "memory");
    }
    outb(io + R_CMD, lba48 ? 0xEA : 0xE7);                 /* CACHE FLUSH (EXT) */
    return wait_ready(0);
}
