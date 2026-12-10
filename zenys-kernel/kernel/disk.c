/* Общ достъп до диска: избира SATA (AHCI), ако има, иначе стария IDE (ATA PIO) */
#include "kernel.h"
#include "fs.h"

struct disk_info disk;
static int use_ahci;

int disk_init(void) {
    if (ahci_init()) { use_ahci = 1; return 1; }
    return ata_init();
}

int disk_read(uint32_t lba, uint32_t count, void *buf) {
    if (!disk.present) return -1;
    return use_ahci ? ahci_read(lba, count, buf) : ata_read(lba, count, buf);
}

int disk_write(uint32_t lba, uint32_t count, const void *buf) {
    if (!disk.present) return -1;
    return use_ahci ? ahci_write(lba, count, buf) : ata_write(lba, count, buf);
}
