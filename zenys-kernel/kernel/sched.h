#pragma once
#include "kernel.h"

/* Потребителските програми живеят на този виртуален адрес (отделно за всеки процес) */
#define USER_BASE   0x8000000000ULL
#define USER_CODE   (2ULL << 20)                 /* 2 MiB за код и данни */
#define USER_STACK  (2ULL << 20)                 /* 2 MiB за стек */
#define USER_END    (USER_BASE + USER_CODE + USER_STACK)

/* Сегменти (вж. gdt.c) */
#define SEL_KCODE 0x08
#define SEL_KDATA 0x10
#define SEL_UCODE (0x18 | 3)
#define SEL_UDATA (0x20 | 3)
#define SEL_TSS   0x28

/* Системни извиквания (int 0x80, номер в rax, аргументи в rdi, rsi, rdx) */
enum { SYS_EXIT, SYS_WRITE, SYS_SLEEP, SYS_GETPID, SYS_UPTIME, SYS_YIELD,
       SYS_WIN_CREATE, SYS_WIN_DRAW, SYS_WIN_FLIP, SYS_WIN_EVENT, SYS_TIME };

enum { T_UNUSED, T_READY, T_RUNNING, T_SLEEP, T_ZOMBIE };
#define MAXTASK 32

struct task {
    uint8_t fpu[512] __attribute__((aligned(16)));   /* FPU/SSE регистри (fxsave) */
    int pid, state, user, exit_code;
    char name[24];
    uint64_t rsp;            /* запазени регистри (struct regs *) */
    uint64_t cr3;            /* таблица на страниците на процеса */
    void *kstack;            /* стек на ядрото за този процес */
    uint64_t kstack_top;
    uint64_t wake;           /* кога да се събуди (в тикове) */
    uint64_t ticks;          /* използвано процесорно време */
    uint64_t pages[5];       /* физическа памет на процеса (за освобождаване) */
};

struct userprog { const char *name; const uint8_t *data; uint64_t size; };
extern const struct userprog user_programs[];

extern struct task tasks[MAXTASK];

void gdt_init(void);
void tss_set_rsp0(uint64_t rsp0);
void sched_init(void);
struct regs *schedule(struct regs *r);
struct regs *syscall_handler(struct regs *r);
struct regs *task_crashed(struct regs *r, const char *why);
int  process_spawn(const char *name);         /* от диска (/Програми/<име>.elf) или вградена; PID или -1 */
int  process_spawn_path(const char *path);    /* ELF файл от диска */
int  process_kill(int pid);
int  kthread_spawn(const char *name, void (*fn)(void *), void *arg);   /* задача в ядрото */
void ksleep(uint64_t ms);
void sched_reap(void);
int  sched_others_ready(void);
void sched_yield(void);
int  current_pid(void);
void tasks_tick(void);

/* физическа памет (mm.c) */
void *pmm_alloc_aligned(uint64_t npages, uint64_t align_pages);
void pmm_free(void *addr, uint64_t npages);
