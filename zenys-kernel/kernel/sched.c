/* Процеси и планировчик:
 *  - всеки процес има собствена таблица на страниците (своя памет на USER_BASE)
 *    и собствен стек в ядрото
 *  - таймерът (100 Hz) редува процесите (round-robin, с изместване)
 *  - програмите работят в ring 3 и говорят с ядрото през int 0x80 */
#include "sched.h"
#include "uwin.h"
#include "fs.h"

static uint8_t fpu_template[512] __attribute__((aligned(16)));

struct task tasks[MAXTASK];
static int current, next_pid = 1;
static uint64_t kernel_cr3;


void sched_init(void) {
    __asm__ volatile("mov %%cr3, %0" : "=r"(kernel_cr3));
    __asm__ volatile("fninit; fxsave %0" : "=m"(fpu_template));   /* чисто начално състояние */
    /* задача 0 е самото ядро (десктопът), което вече работи */
    tasks[0] = (struct task){ .pid = next_pid++, .state = T_RUNNING, .cr3 = kernel_cr3 };
    memcpy(tasks[0].name, "desktop", 8);
    memcpy(tasks[0].fpu, fpu_template, 512);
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

    __asm__ volatile("fxsave %0" : "=m"(cur->fpu));
    current = next;
    struct task *n = &tasks[next];
    __asm__ volatile("fxrstor %0" : : "m"(n->fpu));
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

static uint64_t rd64(const uint8_t *p) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = v << 8 | p[i]; return v; }

/* Зарежда програма в паметта на процеса: ELF64 (от диска) или плосък образ (вграден).
   Връща началния адрес или 0 при грешка. */
static uint64_t load_image(uint8_t *code, const uint8_t *data, uint64_t size) {
    if (size >= 64 && data[0] == 0x7F && data[1] == 'E' && data[2] == 'L' && data[3] == 'F') {
        if (data[4] != 2) return 0;                               /* само 64-битови */
        uint64_t phoff = rd64(data + 32);
        uint16_t phentsize = data[54] | data[55] << 8, phnum = data[56] | data[57] << 8;
        for (int i = 0; i < phnum; i++) {
            const uint8_t *ph = data + phoff + (uint64_t)i * phentsize;
            if (ph + 56 > data + size) return 0;
            if ((ph[0] | ph[1] << 8) != 1) continue;              /* само PT_LOAD */
            uint64_t off = rd64(ph + 8), va = rd64(ph + 16), fsz = rd64(ph + 32), msz = rd64(ph + 40);
            if (va < USER_BASE || va + msz > USER_BASE + USER_CODE || off + fsz > size || fsz > msz) return 0;
            memcpy(code + (va - USER_BASE), data + off, fsz);
        }
        uint64_t entry = rd64(data + 24);
        return entry >= USER_BASE && entry < USER_BASE + USER_CODE ? entry : 0;
    }
    if (size > USER_CODE) return 0;
    memcpy(code, data, size);
    return USER_BASE;
}

static int spawn_image(const char *name, const uint8_t *data, uint64_t size);

int process_spawn_path(const char *path) {
    struct fat_entry e;
    if (fat_stat(path, &e) || e.is_dir || e.size == 0 || e.size > USER_CODE) return -1;
    uint8_t *buf = kmalloc(e.size);
    if (!buf) return -1;
    int pid = -1;
    if (fat_read(&e, buf, e.size) == (int)e.size) {
        const char *n = path; for (const char *p = path; *p; p++) if (*p == '/') n = p + 1;
        char name[24]; int k = 0;
        while (n[k] && n[k] != '.' && k < 23) { name[k] = n[k]; k++; }
        name[k] = 0;
        pid = spawn_image(name, buf, e.size);
    }
    kfree(buf);
    return pid;
}

int process_spawn(const char *name) {
    char path[96];
    ksprintf(path, "/Програми/%s.elf", name);
    if (fat_mounted()) { int pid = process_spawn_path(path); if (pid >= 0) return pid; }
    for (const struct userprog *p = user_programs; p->name; p++)
        if (!kstrcmp(p->name, name)) return spawn_image(name, p->data, p->size);
    return -1;
}

static int spawn_image(const char *name, const uint8_t *data, uint64_t size) {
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
    uint64_t entry = load_image(code, data, size);
    if (!entry) {
        pmm_free(code, 512); pmm_free(stack, 512);
        pmm_free(pml4, 1); pmm_free(p3, 1); pmm_free(p2, 1);
        kfree(kstack);
        return -1;
    }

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
    r->rip = entry;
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
    memcpy(t->fpu, fpu_template, 512);
    int pid = t->pid;
    irq_restore(f);
    return pid;
}

/* ---- задачи в ядрото (ring 0): напр. мрежови команди, за да не блокират десктопа ---- */
static void kthread_start(void (*fn)(void *), void *arg) {
    fn(arg);
    __asm__ volatile("int $0x80" : : "a"((uint64_t)SYS_EXIT), "D"(0ULL) : "memory");
    for (;;) __asm__ volatile("hlt");
}

int kthread_spawn(const char *name, void (*fn)(void *), void *arg) {
    int slot = -1;
    uint64_t f = irq_save();
    for (int i = 1; i < MAXTASK; i++) if (tasks[i].state == T_UNUSED) { slot = i; break; }
    if (slot >= 0) tasks[slot].state = T_ZOMBIE;              /* запазваме мястото */
    irq_restore(f);
    if (slot < 0) return -1;
    void *kstack = kmalloc(32768);
    if (!kstack) { tasks[slot].state = T_UNUSED; return -1; }
    uint64_t top = ((uint64_t)kstack + 32768) & ~15ULL;
    struct regs *r = (struct regs *)(top - sizeof(struct regs) - 256);
    memset(r, 0, sizeof(*r));
    r->rip = (uint64_t)kthread_start;
    r->rdi = (uint64_t)fn;
    r->rsi = (uint64_t)arg;
    r->cs = SEL_KCODE;
    r->ss = SEL_KDATA;
    r->rflags = 0x202;
    r->rsp = top - 8;                                 /* като след call: подравнено за ABI */
    f = irq_save();
    struct task *t = &tasks[slot];
    *t = (struct task){ .pid = next_pid++, .state = T_READY, .user = 0, .rsp = (uint64_t)r,
                        .cr3 = kernel_cr3, .kstack = kstack, .kstack_top = 0 };
    size_t n = kstrlen(name); if (n > 23) n = 23;
    memcpy(t->name, name, n); t->name[n] = 0;
    memcpy(t->fpu, fpu_template, 512);
    int pid = t->pid;
    irq_restore(f);
    return pid;
}

void ksleep(uint64_t ms) {
    if (current == 0) { uint64_t end = timer_ticks() + (ms + 9) / 10; while (timer_ticks() < end) __asm__ volatile("hlt"); return; }
    __asm__ volatile("int $0x80" : : "a"((uint64_t)SYS_SLEEP), "D"(ms) : "memory");
}

static void finish(struct task *t, int code) {
    t->state = T_ZOMBIE;
    t->exit_code = code;
}

int process_kill(int pid) {
    uint64_t f = irq_save();
    int ok = 0;
    for (int i = 1; i < MAXTASK; i++)
        if (tasks[i].pid == pid && tasks[i].state != T_UNUSED && tasks[i].state != T_ZOMBIE && i != current) {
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
        if (t->user) {
            pmm_free((void *)t->pages[0], 512);
            pmm_free((void *)t->pages[1], 512);
            for (int k = 2; k < 5; k++) pmm_free((void *)t->pages[k], 1);
        }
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
        if (current == 0) break;                          /* десктопът не може да спре */
        if (!t->user) { finish(t, 0); return schedule(r); }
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
    case SYS_WIN_CREATE: case SYS_WIN_DRAW: case SYS_WIN_FLIP: case SYS_WIN_EVENT: case SYS_TIME:
        return uwin_syscall(r, t->pid);
    default: r->rax = (uint64_t)-1;
    }
    return r;
}
