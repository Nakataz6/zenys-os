/* Твърд диск: ATA в режим PIO (първи IDE канал, главно устройство), адресиране LBA28 */
#include "kernel.h"
#include "fs.h"

#define ATA_DATA   0x1F0
#define ATA_COUNT  0x1F2
#define ATA_LBA0   0x1F3
#define ATA_LBA1   0x1F4
#define ATA_LBA2   0x1F5
#define ATA_DRIVE  0x1F6
#define ATA_CMD    0x1F7          /* при четене: статус */
#define ATA_CTRL   0x3F6

#define ST_ERR 0x01
#define ST_DRQ 0x08
#define ST_DF  0x20
#define ST_BSY 0x80

struct disk_info disk;

static int wait_ready(int need_drq) {
    for (int i = 0; i < 4; i++) inb(ATA_CTRL);            /* ~400 ns пауза */
    for (uint32_t t = 0; t < 10000000; t++) {
        uint8_t s = inb(ATA_CMD);
        if (s & ST_BSY) continue;
        if (s & (ST_ERR | ST_DF)) return -1;
        if (!need_drq || (s & ST_DRQ)) return 0;
    }
    return -1;                                             /* изтече времето */
}

int ata_init(void) {
    outb(ATA_CTRL, 0x02);                                  /* без прекъсвания – питаме сами */
    outb(ATA_DRIVE, 0xA0);
    outb(ATA_COUNT, 0); outb(ATA_LBA0, 0); outb(ATA_LBA1, 0); outb(ATA_LBA2, 0);
    outb(ATA_CMD, 0xEC);                                   /* IDENTIFY */
    if (inb(ATA_CMD) == 0 || inb(ATA_CMD) == 0xFF) return 0;   /* няма устройство */
    for (uint32_t t = 0; t < 1000000 && (inb(ATA_CMD) & ST_BSY); t++) {}
    if (inb(ATA_LBA1) || inb(ATA_LBA2)) return 0;          /* не е ATA диск (напр. CD) */
    if (wait_ready(1)) return 0;
    uint16_t id[256];
    void *d = id; int c = 256;
    __asm__ volatile("rep insw" : "+D"(d), "+c"(c) : "d"(ATA_DATA) : "memory");
    disk.sectors = id[60] | ((uint32_t)id[61] << 16);
    for (int i = 0; i < 20; i++) { disk.model[i * 2] = id[27 + i] >> 8; disk.model[i * 2 + 1] = id[27 + i] & 0xFF; }
    disk.model[40] = 0;
    for (int i = 39; i >= 0 && disk.model[i] == ' '; i--) disk.model[i] = 0;
    disk.present = disk.sectors > 0;
    return disk.present;
}

static int setup(uint32_t lba, uint8_t cmd) {
    if (wait_ready(0)) return -1;
    outb(ATA_DRIVE, 0xE0 | ((lba >> 24) & 0x0F));
    outb(ATA_COUNT, 1);
    outb(ATA_LBA0, lba & 0xFF);
    outb(ATA_LBA1, (lba >> 8) & 0xFF);
    outb(ATA_LBA2, (lba >> 16) & 0xFF);
    outb(ATA_CMD, cmd);
    return wait_ready(1);
}

int ata_read(uint32_t lba, uint32_t count, void *buf) {
    if (!disk.present) return -1;
    uint16_t *p = buf;
    for (uint32_t i = 0; i < count; i++, p += 256) {
        if (setup(lba + i, 0x20)) return -1;               /* READ SECTORS */
        void *d = p; int c = 256;
        __asm__ volatile("rep insw" : "+D"(d), "+c"(c) : "d"(ATA_DATA) : "memory");
    }
    return 0;
}

int ata_write(uint32_t lba, uint32_t count, const void *buf) {
    if (!disk.present) return -1;
    const uint16_t *p = buf;
    for (uint32_t i = 0; i < count; i++, p += 256) {
        if (setup(lba + i, 0x30)) return -1;               /* WRITE SECTORS */
        const void *s = p; int c = 256;
        __asm__ volatile("rep outsw" : "+S"(s), "+c"(c) : "d"(ATA_DATA) : "memory");
    }
    outb(ATA_CMD, 0xE7);                                   /* CACHE FLUSH */
    return wait_ready(0);
}
