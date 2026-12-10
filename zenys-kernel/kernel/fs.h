#pragma once
#include <stdint.h>

/* Диск: SATA (AHCI) или стар IDE (ATA PIO) */
struct disk_info { int present; uint64_t sectors; char model[41]; const char *bus; };
extern struct disk_info disk;
int disk_init(void);                                         /* 1 ако има диск */
int disk_read(uint32_t lba, uint32_t count, void *buf);
int disk_write(uint32_t lba, uint32_t count, const void *buf);
int ata_init(void);
int ata_read(uint32_t lba, uint32_t count, void *buf);
int ata_write(uint32_t lba, uint32_t count, const void *buf);
int ahci_init(void);
int ahci_read(uint32_t lba, uint32_t count, void *buf);
int ahci_write(uint32_t lba, uint32_t count, const void *buf);

/* PCI */
uint32_t pci_read(int bus, int dev, int fn, int off);
void pci_write(int bus, int dev, int fn, int off, uint32_t v);
int pci_find_class(int cls, int sub, int prog, int *bus, int *dev, int *fn);

/* Файлова система FAT32 (с дълги имена на кирилица) */
struct fat_entry {
    char name[128];          /* UTF-8 */
    uint32_t cluster, size;
    int is_dir;
    uint32_t dirent_lba;     /* къде е записът в директорията (за промяна на размера) */
    uint16_t dirent_off;
    int vol;                 /* 0 = диск, 1 = USB флашка */
};
int fat_mount(void);
int fat_mounted(void);
const char *fat_label(void);
int fat_list(const char *path, struct fat_entry *out, int max);   /* брой записи или -1 */
int fat_stat(const char *path, struct fat_entry *e);              /* 0 = намерен */
int fat_read(const struct fat_entry *e, void *buf, uint32_t max);  /* прочетени байтове */
int fat_write(const char *path, const void *data, uint32_t len);   /* презаписва съществуващ файл */
int fat_create(const char *path, int is_dir);                     /* 0, -1 грешка, -2 вече има */
int fat_delete(const char *path);                                 /* папките се трият с цялото съдържание */
int fat_rename(const char *path, const char *newname);
uint64_t fat_free_bytes(void);
int fat_usb_mounted(void);                                         /* има ли флашка (/USB) */
const char *fat_usb_label(void);
uint64_t fat_usb_free_bytes(void);
uint64_t fat_usb_total_bytes(void);
int fat_format(uint32_t lba, uint32_t nsect, const char *label, void (*progress)(int pct));
