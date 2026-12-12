/* SATA диск през AHCI контролер (DMA): намира контролера по PCI,
 * избира първия порт със SATA диск и чете/пише с команди READ/WRITE DMA EXT */
#include "kernel.h"
#include "fs.h"
#include "sched.h"

/* регистри на контролера (HBA) */
#define HBA_CAP   0x00
#define HBA_GHC   0x04
#define HBA_PI    0x0C
/* регистри на порт (на 0x100 + n*0x80) */
#define P_CLB   0x00
#define P_CLBU  0x04
#define P_FB    0x08
#define P_FBU   0x0C
#define P_IS    0x10
#define P_IE    0x14
#define P_CMD   0x18
#define P_TFD   0x20
#define P_SIG   0x24
#define P_SSTS  0x28
#define P_SERR  0x30
#define P_CI    0x38

#define CMD_ST  (1u << 0)
#define CMD_FRE (1u << 4)
#define CMD_FR  (1u << 14)
#define CMD_CR  (1u << 15)
#define TFD_BSY 0x80
#define TFD_DRQ 0x08
#define IS_TFES (1u << 30)

char ahci_diag[512];                /* за командата disk, ако дискът не се намери */

struct cmd_header {                 /* 32 байта, по един на команда */
    uint8_t  cfl_flags;             /* дължина на FIS в думи (5) | бит 6 = запис */
    uint8_t  flags2;
    uint16_t prdtl;                 /* брой записи в PRDT */
    volatile uint32_t prdbc;
    uint32_t ctba, ctbau;
    uint32_t res[4];
} __attribute__((packed));

struct prdt { uint32_t dba, dbau, res, dbc; } __attribute__((packed));

struct cmd_table {
    uint8_t cfis[64];
    uint8_t acmd[16];
    uint8_t res[48];
    struct prdt prdt[8];
} __attribute__((packed));

static volatile uint8_t *hba, *port;
static struct cmd_header *clist;
static struct cmd_table *ctable;
static uint8_t *bounce;             /* буфер за DMA (физически непрекъснат, под 4 GiB) */
extern uint64_t p2_tables[];

static inline uint32_t rd(volatile uint8_t *b, int r) { return *(volatile uint32_t *)(b + r); }
static inline void wr(volatile uint8_t *b, int r, uint32_t v) { *(volatile uint32_t *)(b + r) = v; }

static int wait_clear(int reg, uint32_t mask) {
    for (uint32_t t = 0; t < 50000000; t++) if (!(rd(port, reg) & mask)) return 0;
    return -1;
}

static void port_stop(void) {
    wr(port, P_CMD, rd(port, P_CMD) & ~(CMD_ST | CMD_FRE));
    wait_clear(P_CMD, CMD_CR | CMD_FR);
}

static void port_start(void) {
    wait_clear(P_CMD, CMD_CR);
    wr(port, P_CMD, rd(port, P_CMD) | CMD_FRE);
    wr(port, P_CMD, rd(port, P_CMD) | CMD_ST);
}

/* изпълнява една ATA команда с данни в bounce буфера */
static int issue(uint8_t ata_cmd, uint64_t lba, uint32_t count, int write) {
    if (wait_clear(P_TFD, TFD_BSY | TFD_DRQ)) return -1;
    wr(port, P_IS, 0xFFFFFFFF);
    memset(clist, 0, sizeof(struct cmd_header));
    memset(ctable, 0, sizeof(struct cmd_table));
    clist[0].cfl_flags = 5 | (write ? 0x40 : 0);
    clist[0].prdtl = 1;
    clist[0].ctba = (uint32_t)(uint64_t)ctable;
    ctable->prdt[0].dba = (uint32_t)(uint64_t)bounce;
    ctable->prdt[0].dbc = (count ? count * 512 : 512) - 1;
    uint8_t *f = ctable->cfis;
    f[0] = 0x27;                    /* FIS: от компютъра към устройството */
    f[1] = 0x80;                    /* това е команда */
    f[2] = ata_cmd;
    f[4] = lba; f[5] = lba >> 8; f[6] = lba >> 16;
    f[7] = 0x40;                    /* LBA режим */
    f[8] = lba >> 24; f[9] = lba >> 32; f[10] = lba >> 40;
    f[12] = count; f[13] = count >> 8;
    __asm__ volatile("" ::: "memory");
    wr(port, P_CI, 1);
    for (uint32_t t = 0; t < 100000000; t++) {
        if (!(rd(port, P_CI) & 1)) break;
        if (rd(port, P_IS) & IS_TFES) return -1;
    }
    if ((rd(port, P_CI) & 1) || (rd(port, P_IS) & IS_TFES)) return -1;
    return 0;
}

static void udelay(uint32_t us) { while (us--) inb(0x80); }      /* ~1 µs (таймерът още не върви) */
#define P_SCTL 0x2C

/* пробва порта: включва приемането на FIS, чака диска и пита IDENTIFY */
static int try_port(volatile uint8_t *p, uint8_t *mem) {
    port = p;
    memset(mem, 0, 4096);
    clist = (struct cmd_header *)mem;                                /* 1 KiB */
    uint8_t *fis = mem + 1024;                                       /* 256 B */
    ctable = (struct cmd_table *)(mem + 2048);                       /* подравнено на 128 */
    port_stop();
    wr(port, P_CLB, (uint32_t)(uint64_t)clist); wr(port, P_CLBU, 0);
    wr(port, P_FB, (uint32_t)(uint64_t)fis);    wr(port, P_FBU, 0);
    wr(port, P_SERR, 0xFFFFFFFF);
    wr(port, P_IE, 0);
    wr(port, P_CMD, rd(port, P_CMD) | CMD_FRE);
    for (int t = 0; t < 3000 && (rd(port, P_TFD) & (TFD_BSY | TFD_DRQ)); t++) udelay(1000);   /* до 3 с: дискът се завърта */
    uint32_t sig = rd(port, P_SIG);
    if (sig == 0xEB140101 || sig == 0xC33C0101 || sig == 0x96690101) { port_stop(); return 0; }   /* CD/DVD, мост, множител */
    port_start();
    if (issue(0xEC, 0, 0, 0)) { port_stop(); return 0; }              /* IDENTIFY */
    return 1;
}

int ahci_init(void) {
    int b, d, f;
    if (!pci_find_class(0x01, 0x06, 0x01, &b, &d, &f)) return 0;
    pci_write(b, d, f, 0x04, pci_read(b, d, f, 0x04) | 0x06);      /* памет + bus master */
    uint32_t bar5 = pci_read(b, d, f, 0x24) & ~0xFu;
    if (!bar5) return 0;
    /* регистрите на устройството не бива да се кешират */
    p2_tables[bar5 >> 21] |= 0x18;                                  /* PCD | PWT */
    __asm__ volatile("invlpg (%0)" : : "r"((uint64_t)bar5) : "memory");
    hba = (volatile uint8_t *)(uint64_t)bar5;
    wr(hba, HBA_GHC, rd(hba, HBA_GHC) | 0x80000000u);              /* AHCI режим */
    if (rd(hba, 0x24) & 1) {                                        /* BIOS-ът още държи контролера: искаме го */
        wr(hba, 0x28, rd(hba, 0x28) | 2);
        for (int t = 0; t < 2000 && (rd(hba, 0x28) & 1); t++) udelay(1000);
        wr(hba, HBA_GHC, rd(hba, HBA_GHC) | 0x80000000u);
    }
    uint32_t cap = rd(hba, HBA_CAP), pi = rd(hba, HBA_PI);
    /* събуждаме портовете: завъртане (при поетапно включване) и захранване */
    for (int i = 0; i < 32; i++) if (pi & (1u << i)) {
        volatile uint8_t *p = hba + 0x100 + i * 0x80;
        uint32_t c = rd(p, P_CMD) | 4;                              /* POD */
        if (cap & (1u << 27)) c |= 2;                               /* SUD */
        wr(p, P_CMD, c);
    }
    /* до 1 с за връзка; порт с устройство, но без връзка, получава COMRESET */
    for (int round = 0; round < 2; round++) {
        int up = 0, waiting = 0;
        for (int t = 0; t < 1000; t++) {
            up = waiting = 0;
            for (int i = 0; i < 32; i++) if (pi & (1u << i)) {
                uint32_t det = rd(hba + 0x100 + i * 0x80, P_SSTS) & 0xF;
                if (det == 3) up++; else if (det == 1) waiting++;
            }
            if (up && !waiting) break;
            udelay(1000);
        }
        if (up || round) break;
        for (int i = 0; i < 32; i++) if (pi & (1u << i)) {            /* никой не се свърза: COMRESET */
            volatile uint8_t *p = hba + 0x100 + i * 0x80;
            wr(p, P_SCTL, (rd(p, P_SCTL) & ~0xFu) | 1);
            udelay(2000);
            wr(p, P_SCTL, rd(p, P_SCTL) & ~0xFu);
        }
    }
    uint8_t *mem = pmm_alloc_aligned(1, 1);
    bounce = pmm_alloc_aligned(32, 1);                               /* 128 KiB = 256 сектора */
    if (!mem || !bounce) return 0;
    int found = 0;
    for (int i = 0; i < 32 && !found; i++) {
        if (!(pi & (1u << i))) continue;
        volatile uint8_t *p = hba + 0x100 + i * 0x80;
        uint32_t ssts = rd(p, P_SSTS);
        if ((ssts & 0xF) != 3) continue;                             /* няма връзка */
        if (((ssts >> 8) & 0xF) != 1) wr(p, P_CMD, (rd(p, P_CMD) & ~0xF0000000u) | 0x10000000u);   /* събуди връзката (ICC = активна) */
        found = try_port(p, mem);
    }
    if (!found) {
        port = 0;
        ksprintf(ahci_diag, "AHCI %04x:%04x cap %08x pi %08x ghc %08x\n", pci_read(b, d, f, 0) & 0xFFFF, pci_read(b, d, f, 0) >> 16, cap, pi, rd(hba, HBA_GHC));
        int n = kstrlen(ahci_diag);
        for (int i = 0; i < 32 && n < 440; i++) if (pi & (1u << i)) {
            volatile uint8_t *p = hba + 0x100 + i * 0x80;
            ksprintf(ahci_diag + n, " port %d: ssts %x sig %08x tfd %x cmd %08x\n", i, rd(p, P_SSTS), rd(p, P_SIG), rd(p, P_TFD), rd(p, P_CMD));
            n += kstrlen(ahci_diag + n);
        }
        return 0;
    }
    uint16_t *id = (uint16_t *)bounce;
    disk.sectors = id[100] | (uint64_t)id[101] << 16 | (uint64_t)id[102] << 32 | (uint64_t)id[103] << 48;
    if (!disk.sectors) disk.sectors = id[60] | ((uint32_t)id[61] << 16);
    for (int i = 0; i < 20; i++) { disk.model[i * 2] = id[27 + i] >> 8; disk.model[i * 2 + 1] = id[27 + i] & 0xFF; }
    disk.model[40] = 0;
    for (int i = 39; i >= 0 && disk.model[i] == ' '; i--) disk.model[i] = 0;
    disk.bus = "SATA";
    disk.present = disk.sectors > 0;
    return disk.present;
}

int ahci_read(uint32_t lba, uint32_t count, void *buf) {
    uint8_t *out = buf;
    while (count) {
        uint32_t n = count > 256 ? 256 : count;
        if (issue(0x25, lba, n, 0)) return -1;                       /* READ DMA EXT */
        memcpy(out, bounce, n * 512);
        out += n * 512; lba += n; count -= n;
    }
    return 0;
}

int ahci_write(uint32_t lba, uint32_t count, const void *buf) {
    const uint8_t *in = buf;
    while (count) {
        uint32_t n = count > 256 ? 256 : count;
        memcpy(bounce, in, n * 512);
        if (issue(0x35, lba, n, 1)) return -1;                       /* WRITE DMA EXT */
        in += n * 512; lba += n; count -= n;
    }
    return issue(0xEA, 0, 0, 0);                                     /* FLUSH CACHE EXT */
}
