/* Управление на паметта:
 *  - физически алокатор: битова карта на 4 KiB страници (по картата от GRUB)
 *  - kmalloc/kfree: динамична памет (heap) върху непрекъснат блок от страници */
#include "kernel.h"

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

/* Намира n последователни свободни страници */
static void *pmm_alloc_contig(uint64_t n) {
    uint64_t run = 0;
    for (uint64_t pg = 256; pg < NPAGES; pg++) {
        run = is_used(pg) ? 0 : run + 1;
        if (run == n) {
            uint64_t first = pg - n + 1;
            for (uint64_t i = first; i <= pg; i++) set_used(i);
            return (void *)(first * PAGE);
        }
    }
    return 0;
}

/* ---- heap ---- */
struct block { size_t size; struct block *next; int free; int magic; };
#define MAGIC 0x5A454E59      /* "ZENY" */
static struct block *heap_head;
static uint64_t heap_size, heap_used;

void mm_init(uint64_t mbi_addr) {
    memset(bitmap, 0xFF, sizeof(bitmap));
    free_pages = 0;
    /* освобождаваме само областите, които GRUB обявява за свободни (тип 1) */
    for (uint32_t off = 0; off + boot.mmap_entry <= boot.mmap_size; off += boot.mmap_entry) {
        uint8_t *e = (uint8_t *)(boot.mmap_addr + off);
        uint64_t base = *(uint64_t *)e, len = *(uint64_t *)(e + 8);
        uint32_t type = *(uint32_t *)(e + 16);
        if (type != 1) continue;
        for (uint64_t pg = (base + PAGE - 1) / PAGE; pg < (base + len) / PAGE && pg < NPAGES; pg++) set_free(pg);
    }
    reserve(0, 0x100000);                                   /* първи 1 MiB (BIOS, VGA) */
    reserve(0x100000, (uint64_t)kernel_end);                /* самото ядро */
    reserve(mbi_addr, mbi_addr + *(uint32_t *)mbi_addr);    /* данните от GRUB */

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
    for (struct block *b = heap_head; b; b = b->next) {
        if (!b->free || b->size < n) continue;
        if (b->size >= n + sizeof(struct block) + 64) {      /* разделяме блока */
            struct block *rest = (struct block *)((uint8_t *)(b + 1) + n);
            *rest = (struct block){ b->size - n - sizeof(struct block), b->next, 1, MAGIC };
            b->size = n; b->next = rest;
        }
        b->free = 0;
        heap_used += b->size;
        return b + 1;
    }
    kprintf("kmalloc: out of memory (%lu bytes)\n", (uint64_t)n);
    return 0;
}

void kfree(void *p) {
    if (!p) return;
    struct block *b = (struct block *)p - 1;
    if (b->magic != MAGIC || b->free) { kprintf("kfree: bad pointer %p\n", (uint64_t)p); return; }
    b->free = 1;
    heap_used -= b->size;
    /* сливаме съседни свободни блокове */
    for (struct block *c = heap_head; c; c = c->next)
        while (c->free && c->next && c->next->free &&
               (uint8_t *)(c + 1) + c->size == (uint8_t *)c->next) {
            c->size += sizeof(struct block) + c->next->size;
            c->next = c->next->next;
        }
}

uint64_t mm_free_kb(void) { return free_pages * 4 + (heap_size - heap_used) / 1024; }
uint64_t mm_heap_used(void) { return heap_used; }
