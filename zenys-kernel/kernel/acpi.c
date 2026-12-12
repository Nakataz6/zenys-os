/* ACPI: изключване на компютъра (състояние S5).
 * Намира таблиците (RSDP от GRUB или от BIOS паметта), FADT и стойността _S5 в DSDT. */
#include "kernel.h"

static int sum_ok(const uint8_t *p, uint32_t n) { uint8_t s = 0; while (n--) s += *p++; return s == 0; }

static const uint8_t *find_rsdp(void) {
    if (boot.has_rsdp && !memcmp(boot.rsdp, "RSD PTR ", 8)) return boot.rsdp;
    uint16_t seg; uint64_t bda = 0x40E;
    __asm__ volatile("movw (%1), %0" : "=r"(seg) : "r"(bda));   /* сегментът на EBDA */
    uint64_t ebda = (uint64_t)seg << 4;
    if (ebda >= 0x80000 && ebda < 0xA0000)
        for (uint64_t a = ebda; a < ebda + 1024; a += 16) if (!memcmp((void *)a, "RSD PTR ", 8) && sum_ok((void *)a, 20)) return (void *)a;
    for (uint64_t a = 0xE0000; a < 0x100000; a += 16) if (!memcmp((void *)a, "RSD PTR ", 8) && sum_ok((void *)a, 20)) return (void *)a;
    return 0;
}

static const uint8_t *find_table(const uint8_t *rsdp, const char *sig) {
    uint64_t xsdt = rsdp[15] >= 2 ? *(uint64_t *)(rsdp + 24) : 0, rsdt = *(uint32_t *)(rsdp + 16);
    if (xsdt && xsdt < 0x100000000ULL) {
        const uint8_t *t = (void *)xsdt; uint32_t len = *(uint32_t *)(t + 4);
        for (uint32_t o = 36; o + 8 <= len; o += 8) {
            uint64_t a = *(uint64_t *)(t + o);
            if (a && a < 0x100000000ULL && !memcmp((void *)a, sig, 4)) return (void *)a;
        }
    }
    if (rsdt) {
        const uint8_t *t = (void *)rsdt; uint32_t len = *(uint32_t *)(t + 4);
        for (uint32_t o = 36; o + 4 <= len; o += 4) {
            uint32_t a = *(uint32_t *)(t + o);
            if (a && !memcmp((void *)(uint64_t)a, sig, 4)) return (void *)(uint64_t)a;
        }
    }
    return 0;
}

/* чете число от AML: 0 / 1 / BytePrefix / WordPrefix */
static int aml_int(const uint8_t **p) {
    const uint8_t *q = *p; int v;
    if (*q == 0x0A) { v = q[1]; q += 2; }
    else if (*q == 0x0B) { v = q[1] | q[2] << 8; q += 3; }
    else if (*q == 0x00 || *q == 0x01) { v = *q; q++; }
    else if (*q == 0xFF) { v = 0xFF; q++; }
    else return -1;
    *p = q; return v;
}

int acpi_power_off(void) {
    const uint8_t *rsdp = find_rsdp();
    if (!rsdp) return -1;
    const uint8_t *fadt = find_table(rsdp, "FACP");
    if (!fadt) return -1;
    uint32_t flen = *(uint32_t *)(fadt + 4);
    uint64_t dsdt = *(uint32_t *)(fadt + 40);
    if (flen >= 148 && *(uint64_t *)(fadt + 140) && *(uint64_t *)(fadt + 140) < 0x100000000ULL) dsdt = *(uint64_t *)(fadt + 140);
    uint32_t smi = *(uint32_t *)(fadt + 48);
    uint8_t en = fadt[52];
    uint16_t pm1a = *(uint32_t *)(fadt + 64), pm1b = *(uint32_t *)(fadt + 68);
    if (!dsdt || !pm1a) return -1;
    const uint8_t *d = (void *)dsdt; uint32_t dlen = *(uint32_t *)(d + 4);
    int a = -1, b = -1;
    for (uint32_t i = 36; i + 8 < dlen; i++) {
        if (memcmp(d + i, "_S5_", 4)) continue;
        if (!(d[i - 1] == 0x08 || (d[i - 2] == 0x08 && d[i - 1] == '\\'))) continue;   /* Name(_S5_, ...) */
        const uint8_t *q = d + i + 4;
        if (*q != 0x12) continue;                          /* Package */
        q++;
        q += ((*q >> 6) & 3) + 1;                          /* дължината на пакета */
        q++;                                               /* брой елементи */
        a = aml_int(&q); b = aml_int(&q);
        break;
    }
    if (a < 0) return -1;
    if (smi && en && !(inw(pm1a) & 1)) {                   /* включваме режим ACPI */
        outb(smi, en);
        for (int t = 0; t < 300000 && !(inw(pm1a) & 1); t++) inb(0x80);
    }
    __asm__ volatile("cli");
    outw(pm1a, (inw(pm1a) & 0xE3FF) | (a << 10) | (1 << 13));
    if (pm1b) outw(pm1b, (inw(pm1b) & 0xE3FF) | ((b < 0 ? 0 : b) << 10) | (1 << 13));
    for (int t = 0; t < 3000000; t++) inb(0x80);           /* би трябвало да е изключен */
    __asm__ volatile("sti");
    return -1;
}
