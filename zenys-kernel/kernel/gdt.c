/* GDT със сегменти за ядрото и за потребителските програми + TSS
 * (TSS казва на процесора кой стек да ползва, когато програма от ring 3 бъде прекъсната) */
#include "sched.h"

struct tss {
    uint32_t res0;
    uint64_t rsp0, rsp1, rsp2, res1;
    uint64_t ist[7];
    uint64_t res2;
    uint16_t res3, iomap;
} __attribute__((packed));

static struct tss tss;
static uint64_t gdt[7];
static struct { uint16_t limit; uint64_t base; } __attribute__((packed)) gdtr;

void gdt_init(void) {
    gdt[0] = 0;
    gdt[1] = 0x00AF9A000000FFFFULL;   /* 0x08 код на ядрото (64 бита, ring 0) */
    gdt[2] = 0x00CF92000000FFFFULL;   /* 0x10 данни на ядрото */
    gdt[3] = 0x00AFFA000000FFFFULL;   /* 0x18 код на програмите (ring 3) */
    gdt[4] = 0x00CFF2000000FFFFULL;   /* 0x20 данни на програмите (ring 3) */
    uint64_t base = (uint64_t)&tss, limit = sizeof(tss) - 1;
    gdt[5] = (limit & 0xFFFF) | ((base & 0xFFFFFF) << 16) | (0x89ULL << 40) |
             (((limit >> 16) & 0xF) << 48) | (((base >> 24) & 0xFF) << 56);
    gdt[6] = base >> 32;
    tss.iomap = sizeof(tss);

    gdtr.limit = sizeof(gdt) - 1;
    gdtr.base = (uint64_t)gdt;
    __asm__ volatile(
        "lgdt %0\n"
        "pushq $0x08\n"
        "leaq 1f(%%rip), %%rax\n"
        "pushq %%rax\n"
        "lretq\n"                      /* презареждаме CS */
        "1: movw $0x10, %%ax\n"
        "movw %%ax, %%ds\n movw %%ax, %%es\n movw %%ax, %%ss\n"
        "movw %%ax, %%fs\n movw %%ax, %%gs\n"
        "movw $0x28, %%ax\n"
        "ltr %%ax\n"
        : : "m"(gdtr) : "rax", "memory");
}

void tss_set_rsp0(uint64_t rsp0) { tss.rsp0 = rsp0; }
