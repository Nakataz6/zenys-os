/* Управление на паметта:
 *  - физически алокатор: битова карта на 4 KiB страници (по картата от GRUB)
 *  - kmalloc/kfree: динамична памет (heap) върху непрекъснат блок от страници */
#include "sched.h"


#define PAGE      4096ULL
#define MAX_MEM   (4ULL << 30)                 /* поддържаме първите 4 GiB */
#define NPAGES    (MAX_MEM / PAGE)

static uint8_t bitmap[NPAGES / 8];             /* 1 = заета страница */
static uint64_t free_pages;
extern char kernel_end[];

static inline void set_used(uint64_t pg) { if (!(bitmap[pg / 8] & (1 << (pg % 8)))) { bitmap[pg / 8] |= 1 << (pg % 8); free_pages--; } }
static inline void set_free(uint64_t pg) { if (bitmap[pg / 8] & (1 << (pg % 8))) { bitmap[pg / 8] &= ~(1 << (pg % 8)); free_pages++; } }
static inline int is_used(uint64_t pg) { return bitmap[pg / 8] & (1 << (pg % 8)); }

static void reserve(uint64_t start, uint64_t end) {
    for (uint64_t pg = start / PAGE; pg < (end + PAGE - 1) / PAGE && pg < NPAGES; pg++) set_used(pg);
}

/* Намира n последователни свободни страници, започващи от адрес, кратен на align страници */
void *pmm_alloc_aligned(uint64_t n, uint64_t align) {
    uint64_t f = irq_save();
    void *res = 0;
    for (uint64_t first = 256; first + n <= NPAGES; first += align) {
        if (first % align) first = (first / align + 1) * align;
        uint64_t k = 0;
        while (k < n && !is_used(first + k)) k++;
        if (k == n) {
            for (uint64_t i = first; i < first + n; i++) set_used(i);
            res = (void *)(first * PAGE);
            break;
        }
        if (align == 1) first += k;                 /* прескачаме заетата страница */
    }
    irq_restore(f);
    return res;
}

void pmm_free(void *addr, uint64_t n) {
    uint64_t f = irq_save();
    for (uint64_t pg = (uint64_t)addr / PAGE; n--; pg++) set_free(pg);
    irq_restore(f);
}

static void *pmm_alloc_contig(uint64_t n) { return pmm_alloc_aligned(n, 1); }

/* ---- heap ---- */
struct block { size_t size; struct block *next; int free; int magic; };
#define MAGIC 0x5A454E59      /* "ZENY" */
static struct block *heap_head;
static uint64_t heap_size, heap_used;

void mm_init(uint64_t mbi_addr) {
    uint64_t usable_kb = 0;
    memset(bitmap, 0xFF, sizeof(bitmap));
    free_pages = 0;
    /* освобождаваме само областите, които GRUB обявява за свободни (тип 1) */
    for (uint32_t off = 0; off + boot.mmap_entry <= boot.mmap_size; off += boot.mmap_entry) {
        uint8_t *e = (uint8_t *)(boot.mmap_addr + off);
        uint64_t base = *(uint64_t *)e, len = *(uint64_t *)(e + 8);
        uint32_t type = *(uint32_t *)(e + 16);
        if (type != 1) continue;
        usable_kb += len / 1024;
        for (uint64_t pg = (base + PAGE - 1) / PAGE; pg < (base + len) / PAGE && pg < NPAGES; pg++) set_free(pg);
    }
    if (usable_kb > boot.mem_kb) boot.mem_kb = usable_kb;   /* при UEFI основната стойност е непълна */
    reserve(0, 0x100000);                                   /* първи 1 MiB (BIOS, VGA) */
    reserve(0x100000, (uint64_t)kernel_end);                /* самото ядро */
    reserve(mbi_addr, mbi_addr + *(uint32_t *)mbi_addr);    /* данните от GRUB */
    if (boot.mod_start) reserve(boot.mod_start, boot.mod_end);   /* модулът от GRUB */

    /* heap: половината от свободната памет, най-много 96 MiB */
    uint64_t pages = free_pages / 2;
    if (pages > (96ULL << 20) / PAGE) pages = (96ULL << 20) / PAGE;
    void *mem = 0;
    while (pages >= 256 && !(mem = pmm_alloc_contig(pages))) pages /= 2;
    if (!mem) { kprintf("mm: no memory for heap!\n"); return; }
    heap_head = mem;
    heap_size = pages * PAGE;
    *heap_head = (struct block){ heap_size - sizeof(struct block), 0, 1, MAGIC };
}

void *kmalloc(size_t n) {
    n = (n + 15) & ~(size_t)15;
    uint64_t f = irq_save();
    for (struct block *b = heap_head; b; b = b->next) {
        if (!b->free || b->size < n) continue;
        if (b->size >= n + sizeof(struct block) + 64) {      /* разделяме блока */
            struct block *rest = (struct block *)((uint8_t *)(b + 1) + n);
            *rest = (struct block){ b->size - n - sizeof(struct block), b->next, 1, MAGIC };
            b->size = n; b->next = rest;
        }
        b->free = 0;
        heap_used += b->size;
        irq_restore(f);
        return b + 1;
    }
    irq_restore(f);
    kprintf("kmalloc: out of memory (%lu bytes)\n", (uint64_t)n);
    return 0;
}

void kfree(void *p) {
    if (!p) return;
    struct block *b = (struct block *)p - 1;
    if (b->magic != MAGIC || b->free) { kprintf("kfree: bad pointer %p\n", (uint64_t)p); return; }
    uint64_t f = irq_save();
    b->free = 1;
    heap_used -= b->size;
    /* сливаме съседни свободни блокове */
    for (struct block *c = heap_head; c; c = c->next)
        while (c->free && c->next && c->next->free &&
               (uint8_t *)(c + 1) + c->size == (uint8_t *)c->next) {
            c->size += sizeof(struct block) + c->next->size;
            c->next = c->next->next;
        }
    irq_restore(f);
}

uint64_t mm_free_kb(void) { return free_pages * 4 + (heap_size - heap_used) / 1024; }
uint64_t mm_heap_used(void) { return heap_used; }

/* Регистри на устройство (MMIO), без кеш. Под 4 GiB адресът се ползва 1:1.
 * По-високите (UEFI често слага устройствата на стотици GiB) се картират в
 * прозорец от 64 GiB нагоре в общата таблица p3, която виждат и програмите. */
extern uint64_t p2_tables[], p3_table[];
static uint64_t mmio_next = 64ULL << 30;
void *mmio_map(uint64_t phys, uint64_t size) {
    if (!phys) return 0;
    if (phys + size <= (4ULL << 30)) {
        for (uint64_t a = phys & ~0x1FFFFFULL; a < phys + size; a += 0x200000) p2_tables[a >> 21] |= 0x18;
        __asm__ volatile("mov %%cr3, %%rax; mov %%rax, %%cr3" ::: "rax", "memory");
        return (void *)phys;
    }
    uint64_t start = phys & ~0x1FFFFFULL, end = (phys + size + 0x1FFFFF) & ~0x1FFFFFULL;
    if (mmio_next + (end - start) > (512ULL << 30)) return 0;
    uint64_t virt = mmio_next;
    mmio_next += end - start;
    for (uint64_t a = start, v = virt; a < end; a += 0x200000, v += 0x200000) {
        uint64_t i3 = v >> 30;
        if (!(p3_table[i3] & 1)) {
            uint64_t *t = pmm_alloc_aligned(1, 1);
            if (!t) return 0;
            memset(t, 0, 4096);
            p3_table[i3] = (uint64_t)t | 3;
        }
        uint64_t *p2 = (uint64_t *)(p3_table[i3] & ~0xFFFULL);
        p2[(v >> 21) & 511] = a | 0x83 | 0x18;           /* present, writable, 2 MiB, без кеш */
    }
    __asm__ volatile("mov %%cr3, %%rax; mov %%rax, %%cr3" ::: "rax", "memory");
    return (void *)(virt + (phys - start));
}
