/* Процеси и планировчик:
 *  - всеки процес има собствена таблица на страниците (своя памет на USER_BASE)
 *    и собствен стек в ядрото
 *  - таймерът (100 Hz) редува процесите (round-robin, с изместване)
 *  - програмите работят в ring 3 и говорят с ядрото през int 0x80 */
#include "sched.h"

struct task tasks[MAXTASK];
static int current, next_pid = 1;
static uint64_t kernel_cr3;

static inline uint64_t irq_save(void) { uint64_t f; __asm__ volatile("pushfq; pop %0; cli" : "=r"(f) : : "memory"); return f; }
static inline void irq_restore(uint64_t f) { __asm__ volatile("push %0; popfq" : : "r"(f) : "memory", "cc"); }

void sched_init(void) {
    __asm__ volatile("mov %%cr3, %0" : "=r"(kernel_cr3));
    /* задача 0 е самото ядро (десктопът), което вече работи */
    tasks[0] = (struct task){ .pid = next_pid++, .state = T_RUNNING, .cr3 = kernel_cr3 };
    memcpy(tasks[0].name, "desktop", 8);
    current = 0;
}

int current_pid(void) { return tasks[current].pid; }
void tasks_tick(void) { tasks[current].ticks++; }

/* Избира следващата задача. Извиква се от прекъсване (с изключени прекъсвания). */
struct regs *schedule(struct regs *r) {
    uint64_t now = timer_ticks();
    struct task *cur = &tasks[current];
    cur->rsp = (uint64_t)r;
    if (cur->state == T_RUNNING) cur->state = T_READY;

    int next = -1;
    for (int k = 1; k <= MAXTASK; k++) {
        int i = (current + k) % MAXTASK;
        struct task *t = &tasks[i];
        if (t->state == T_SLEEP && now >= t->wake) t->state = T_READY;
        if (t->state == T_READY && next < 0) next = i;
    }
    if (next < 0) next = 0;                      /* ядрото винаги може да работи */

    current = next;
    struct task *n = &tasks[next];
    n->state = T_RUNNING;
    if (n->kstack_top) tss_set_rsp0(n->kstack_top);
    uint64_t cr3; __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    if (cr3 != n->cr3) __asm__ volatile("mov %0, %%cr3" : : "r"(n->cr3) : "memory");
    return (struct regs *)n->rsp;
}

int sched_others_ready(void) {
    for (int i = 1; i < MAXTASK; i++)
        if (tasks[i].state == T_READY || (tasks[i].state == T_SLEEP && timer_ticks() >= tasks[i].wake)) return 1;
    return 0;
}

void sched_yield(void) {
    __asm__ volatile("int $0x80" : : "a"((uint64_t)SYS_YIELD) : "memory");
}

/* ---- създаване на процес ---- */
static void *page_zeroed(void) {
    void *p = pmm_alloc_aligned(1, 1);
    if (p) memset(p, 0, 4096);
    return p;
}

int process_spawn(const char *name) {
    const struct userprog *prog = 0;
    for (const struct userprog *p = user_programs; p->name; p++)
        if (!kstrcmp(p->name, name)) prog = p;
    if (!prog || prog->size > USER_CODE) return -1;

    int slot = -1;
    for (int i = 1; i < MAXTASK; i++) if (tasks[i].state == T_UNUSED) { slot = i; break; }
    if (slot < 0) return -1;

    /* памет: 2 MiB код+данни, 2 MiB стек, 3 страници за таблиците */
    uint8_t *code = pmm_alloc_aligned(512, 512), *stack = pmm_alloc_aligned(512, 512);
    uint64_t *pml4 = page_zeroed(), *p3 = page_zeroed(), *p2 = page_zeroed();
    void *kstack = kmalloc(16384);
    if (!code || !stack || !pml4 || !p3 || !p2 || !kstack) {
        if (code) pmm_free(code, 512);
        if (stack) pmm_free(stack, 512);
        if (pml4) pmm_free(pml4, 1);
        if (p3) pmm_free(p3, 1);
        if (p2) pmm_free(p2, 1);
        kfree(kstack);
        return -1;
    }
    memset(code, 0, USER_CODE);
    memset(stack, 0, USER_STACK);
    memcpy(code, prog->data, prog->size);

    /* таблица на страниците: първите 4 GiB = ядрото (само за ring 0),
       USER_BASE = собствената памет на процеса (достъпна от ring 3) */
    uint64_t *kp4 = (uint64_t *)kernel_cr3;
    pml4[0] = kp4[0];
    pml4[1] = (uint64_t)p3 | 7;                       /* present | writable | user */
    p3[0]   = (uint64_t)p2 | 7;
    p2[0]   = (uint64_t)code | 0x87;                  /* 2 MiB страница */
    p2[1]   = (uint64_t)stack | 0x87;

    /* начални регистри: iretq ще ни прехвърли в ring 3 на USER_BASE */
    uint64_t top = ((uint64_t)kstack + 16384) & ~15ULL;
    struct regs *r = (struct regs *)(top - sizeof(struct regs));
    memset(r, 0, sizeof(*r));
    r->rip = USER_BASE;
    r->cs = SEL_UCODE;
    r->rflags = 0x202;                                /* прекъсванията са разрешени */
    r->rsp = USER_END;
    r->ss = SEL_UDATA;

    uint64_t f = irq_save();
    struct task *t = &tasks[slot];
    *t = (struct task){ .pid = next_pid++, .state = T_READY, .user = 1, .rsp = (uint64_t)r,
                        .cr3 = (uint64_t)pml4, .kstack = kstack, .kstack_top = top,
                        .pages = { (uint64_t)code, (uint64_t)stack, (uint64_t)pml4, (uint64_t)p3, (uint64_t)p2 } };
    size_t n = kstrlen(name); if (n > 23) n = 23;
    memcpy(t->name, name, n); t->name[n] = 0;
    int pid = t->pid;
    irq_restore(f);
    return pid;
}

static void finish(struct task *t, int code) {
    t->state = T_ZOMBIE;
    t->exit_code = code;
}

int process_kill(int pid) {
    uint64_t f = irq_save();
    int ok = 0;
    for (int i = 1; i < MAXTASK; i++)
        if (tasks[i].pid == pid && tasks[i].user && tasks[i].state != T_UNUSED && tasks[i].state != T_ZOMBIE && i != current) {
            finish(&tasks[i], -9); ok = 1;
        }
    irq_restore(f);
    return ok;
}

/* Освобождава паметта на приключилите процеси (вика се от десктопа, не от прекъсване) */
void sched_reap(void) {
    for (int i = 1; i < MAXTASK; i++) {
        struct task *t = &tasks[i];
        if (t->state != T_ZOMBIE || i == current) continue;
        pmm_free((void *)t->pages[0], 512);
        pmm_free((void *)t->pages[1], 512);
        for (int k = 2; k < 5; k++) pmm_free((void *)t->pages[k], 1);
        kfree(t->kstack);
        t->state = T_UNUSED;
    }
}

/* Програма предизвика грешка (напр. достъп до паметта на ядрото) – спираме само нея */
struct regs *task_crashed(struct regs *r, const char *why) {
    struct task *t = &tasks[current];
    kprintf("[%d] %s: спряна поради грешка (%s, адрес %p)\n", t->pid, t->name, why, r->rip);
    finish(t, -1);
    return schedule(r);
}

/* ---- системни извиквания ---- */
static int user_range_ok(uint64_t p, uint64_t len) {
    return p >= USER_BASE && len <= USER_END - USER_BASE && p + len <= USER_END;
}

struct regs *syscall_handler(struct regs *r) {
    struct task *t = &tasks[current];
    switch (r->rax) {
    case SYS_EXIT:
        if (!t->user) break;
        kprintf("[%d] %s приключи (код %d)\n", t->pid, t->name, (int)r->rdi);
        finish(t, (int)r->rdi);
        return schedule(r);
    case SYS_WRITE:
        if (!user_range_ok(r->rdi, r->rsi)) { r->rax = (uint64_t)-1; break; }
        for (uint64_t i = 0; i < r->rsi; i++) console_putc(((const char *)r->rdi)[i]);
        r->rax = r->rsi;
        break;
    case SYS_SLEEP:
        t->wake = timer_ticks() + (r->rdi + 9) / 10;
        t->state = T_SLEEP;
        return schedule(r);
    case SYS_GETPID: r->rax = t->pid; break;
    case SYS_UPTIME: r->rax = timer_ticks() * 10; break;
    case SYS_YIELD:  return schedule(r);
    default: r->rax = (uint64_t)-1;
    }
    return r;
}
