/* Мрежова карта Intel e1000/e1000e (82540EM, 82574L, I217/I219...):
 * пръстени от дескриптори за приемане и изпращане, без прекъсвания (опитваме периодично) */
#include "kernel.h"
#include "fs.h"
#include "net.h"
#include "sched.h"

#define CTRL   0x0000
#define STATUS 0x0008
#define EERD   0x0014
#define ICR    0x00C0
#define IMC    0x00D8
#define RCTL   0x0100
#define TCTL   0x0400
#define TIPG   0x0410
#define RDBAL  0x2800
#define RDBAH  0x2804
#define RDLEN  0x2808
#define RDH    0x2810
#define RDT    0x2818
#define TDBAL  0x3800
#define TDBAH  0x3804
#define TDLEN  0x3808
#define TDH    0x3810
#define TDT    0x3818
#define MTA    0x5200
#define RAL    0x5400
#define RAH    0x5404

#define NRX 32
#define NTX 16
#define BUFSZ 2048

struct rxd { uint64_t addr; uint16_t len, csum; volatile uint8_t status, err; uint16_t special; } __attribute__((packed));
struct txd { uint64_t addr; uint16_t len; uint8_t cso, cmd; volatile uint8_t status; uint8_t css; uint16_t special; } __attribute__((packed));

static volatile uint8_t *mmio;
static struct rxd *rx;
static struct txd *tx;
static uint8_t *rxbuf, *txbuf;
static int rx_cur, tx_cur;

static uint32_t rd(int r) { return *(volatile uint32_t *)(mmio + r); }
static void wr(int r, uint32_t v) { *(volatile uint32_t *)(mmio + r) = v; }

static const struct { uint16_t id; const char *name; } models[] = {
    { 0x100E, "Intel 82540EM" }, { 0x100F, "Intel 82545EM" }, { 0x10D3, "Intel 82574L" },
    { 0x153A, "Intel I217-LM" }, { 0x15A3, "Intel I218" }, { 0x156F, "Intel I219-LM" }, { 0x1570, "Intel I219-V" },
    { 0x15B7, "Intel I219-LM" }, { 0x15B8, "Intel I219-V" }, { 0x15BB, "Intel I219-LM" }, { 0x15BC, "Intel I219-V" },
    { 0x15D7, "Intel I219-LM" }, { 0x15D8, "Intel I219-V" }, { 0x15E3, "Intel I219-LM" }, { 0x0D4F, "Intel I219-V" },
};

int e1000_known(uint16_t vendor, uint16_t device) {
    if (vendor != 0x8086) return 0;
    for (unsigned k = 0; k < sizeof(models) / sizeof(models[0]); k++) if (device == models[k].id) return 1;
    return 0;
}

int e1000_init(void) {
    int bus = -1, dev = 0, fn = 0;
    const char *name = 0;
    for (int b = 0; b < 256 && !name; b++)
        for (int d = 0; d < 32 && !name; d++) {
            uint32_t id = pci_read(b, d, 0, 0);
            if ((id & 0xFFFF) != 0x8086) continue;
            for (unsigned k = 0; k < sizeof(models) / sizeof(models[0]); k++)
                if ((id >> 16) == models[k].id) { name = models[k].name; bus = b; dev = d; }
        }
    if (!name) return 0;
    pci_write(bus, dev, fn, 0x04, pci_read(bus, dev, fn, 0x04) | 0x06);   /* памет + bus master */
    uint32_t bar0 = pci_read(bus, dev, fn, 0x10);
    if (bar0 & 1) return 0;                                                 /* искаме MMIO */
    uint64_t base = bar0 & ~0xFULL;
    if (((bar0 >> 1) & 3) == 2) base |= (uint64_t)pci_read(bus, dev, fn, 0x14) << 32;
    mmio = mmio_map(base, 0x20000);                                        /* без кеш */
    if (!mmio) return 0;

    wr(IMC, 0xFFFFFFFF);
    wr(CTRL, rd(CTRL) | (1u << 26));                                       /* рестарт */
    for (volatile int i = 0; i < 1000000; i++) {}
    for (int t = 0; t < 1000000 && (rd(CTRL) & (1u << 26)); t++) {}
    wr(IMC, 0xFFFFFFFF);
    rd(ICR);
    wr(CTRL, (rd(CTRL) | (1u << 6) | (1u << 5)) & ~((1u << 3) | (1u << 31) | (1u << 7)));   /* SLU, ASDE */

    /* MAC адрес */
    uint32_t lo = rd(RAL), hi = rd(RAH);
    if (!(hi & 0x80000000u) || (!lo && !(hi & 0xFFFF))) {
        for (int i = 0; i < 3; i++) {                                      /* от EEPROM */
            wr(EERD, 1 | (i << 8));
            uint32_t v = 0;
            for (int t = 0; t < 100000; t++) if ((v = rd(EERD)) & 0x10) break;
            net.mac[i * 2] = v >> 16; net.mac[i * 2 + 1] = v >> 24;
        }
        wr(RAL, net.mac[0] | net.mac[1] << 8 | net.mac[2] << 16 | (uint32_t)net.mac[3] << 24);
        wr(RAH, net.mac[4] | net.mac[5] << 8 | 0x80000000u);
    } else
        for (int i = 0; i < 6; i++) net.mac[i] = (i < 4 ? lo >> (i * 8) : hi >> ((i - 4) * 8)) & 0xFF;
    for (int i = 0; i < 128; i++) wr(MTA + i * 4, 0);

    /* пръстени и буфери (физическа памет = виртуална в ядрото) */
    uint8_t *mem = pmm_alloc_aligned(2, 1);
    rxbuf = pmm_alloc_aligned(NRX * BUFSZ / 4096, 1);
    txbuf = pmm_alloc_aligned(NTX * BUFSZ / 4096, 1);
    if (!mem || !rxbuf || !txbuf) return 0;
    memset(mem, 0, 8192);
    rx = (struct rxd *)mem;
    tx = (struct txd *)(mem + 4096);
    for (int i = 0; i < NRX; i++) rx[i].addr = (uint64_t)(rxbuf + i * BUFSZ);
    for (int i = 0; i < NTX; i++) { tx[i].addr = (uint64_t)(txbuf + i * BUFSZ); tx[i].status = 1; }
    wr(RDBAL, (uint32_t)(uint64_t)rx); wr(RDBAH, 0);
    wr(RDLEN, NRX * 16); wr(RDH, 0); wr(RDT, NRX - 1);
    wr(RCTL, (1u << 1) | (1u << 15) | (1u << 26));                         /* EN, BAM, SECRC, 2048 B */
    wr(TDBAL, (uint32_t)(uint64_t)tx); wr(TDBAH, 0);
    wr(TDLEN, NTX * 16); wr(TDH, 0); wr(TDT, 0);
    wr(TCTL, (1u << 1) | (1u << 3) | (0x0F << 4) | (0x40 << 12));         /* EN, PSP */
    wr(TIPG, 0x0060200A);
    rx_cur = tx_cur = 0;
    net.nic = name;
    net.has_nic = 1;
    net.link = e1000_link;
    net.send = e1000_send;
    net.recv = e1000_recv;
    return 1;
}

int e1000_link(void) { return mmio && (rd(STATUS) & 2); }

int e1000_send(const void *data, int len) {
    if (!mmio || len > BUFSZ) return -1;
    uint64_t f = irq_save();
    struct txd *d = &tx[tx_cur];
    for (int t = 0; t < 1000000 && !(d->status & 1); t++) {}
    if (!(d->status & 1)) { irq_restore(f); return -1; }
    memcpy(txbuf + tx_cur * BUFSZ, data, len);
    d->len = len < 60 ? 60 : len;                                          /* минимален кадър */
    if (len < 60) memset(txbuf + tx_cur * BUFSZ + len, 0, 60 - len);
    d->cmd = 0x0B;                                                         /* EOP | IFCS | RS */
    d->status = 0;
    tx_cur = (tx_cur + 1) % NTX;
    wr(TDT, tx_cur);
    irq_restore(f);
    return 0;
}

/* взема един приет кадър (копира го в buf); 0 ако няма */
int e1000_recv(void *buf) {
    if (!mmio) return 0;
    struct rxd *d = &rx[rx_cur];
    if (!(d->status & 1)) return 0;
    int len = d->len;
    if (len > BUFSZ) len = BUFSZ;
    int ok = (d->status & 2) && !d->err;                                   /* цял кадър без грешки */
    if (ok) memcpy(buf, rxbuf + rx_cur * BUFSZ, len);
    d->status = 0;
    wr(RDT, rx_cur);
    rx_cur = (rx_cur + 1) % NRX;
    return ok ? len : -1;
}
