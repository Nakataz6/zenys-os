/* IDT, контролер на прекъсванията (PIC), таймер (PIT) */
#include "sched.h"

struct idt_entry {
    uint16_t off_lo, sel;
    uint8_t ist, flags;
    uint16_t off_mid;
    uint32_t off_hi, zero;
} __attribute__((packed));

struct idt_ptr { uint16_t limit; uint64_t base; } __attribute__((packed));

static struct idt_entry idt[256];
extern uint64_t isr_stub_table[48];
extern char isr_syscall[];
static volatile uint64_t ticks;
void (*panic_hook)(const char *name, uint64_t rip);   /* графичен екран при грешка */

static const char *exc_names[32] = {
    "Division by zero", "Debug", "NMI", "Breakpoint", "Overflow", "Bound range",
    "Invalid opcode", "Device not available", "Double fault", "Coprocessor overrun",
    "Invalid TSS", "Segment not present", "Stack fault", "General protection fault",
    "Page fault", "Reserved", "x87 FPU error", "Alignment check", "Machine check",
    "SIMD error", "Virtualization", "Control protection", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved", "Hypervisor injection",
    "VMM communication", "Security", "Reserved"
};

static void pic_remap(void) {
    outb(0x20, 0x11); io_wait(); outb(0xA0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait(); outb(0xA1, 0x28); io_wait();   /* IRQ0-15 -> 32-47 */
    outb(0x21, 0x04); io_wait(); outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait(); outb(0xA1, 0x01); io_wait();
    outb(0x21, 0xF8); outb(0xA1, 0xEF);   /* разрешени: таймер, клавиатура, каскада, мишка (12) */
}

static void set_gate(int n, uint64_t a, uint8_t flags) {
    idt[n] = (struct idt_entry){
        .off_lo = a & 0xFFFF, .sel = 0x08, .ist = 0, .flags = flags,
        .off_mid = (a >> 16) & 0xFFFF, .off_hi = (uint32_t)(a >> 32), .zero = 0 };
}

void idt_init(void) {
    for (int i = 0; i < 48; i++) set_gate(i, isr_stub_table[i], 0x8E);
    set_gate(0x80, (uint64_t)isr_syscall, 0xEE);      /* достъпно и от ring 3 */
    struct idt_ptr p = { sizeof(idt) - 1, (uint64_t)idt };
    __asm__ volatile("lidt %0" : : "m"(p));
    pic_remap();
}

void timer_init(uint32_t hz) {
    uint32_t div = 1193182 / hz;
    outb(0x43, 0x36);
    outb(0x40, div & 0xFF);
    outb(0x40, (div >> 8) & 0xFF);
}

uint64_t timer_ticks(void) { return ticks; }

struct regs *isr_handler(struct regs *r) {
    if (r->int_no < 32) {
        if (r->cs & 3) return task_crashed(r, exc_names[r->int_no]);   /* грешка в програма */
        uint64_t cr2; __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        console_set_color(WHITE, RED);
        kprintf("\n*** KERNEL PANIC: %s (#%lu) ***\n", exc_names[r->int_no], r->int_no);
        kprintf("err=%lx rip=%p rsp=%p cr2=%p\n", r->err_code, r->rip, r->rsp, cr2);
        kprintf("System halted.\n");
        if (panic_hook) panic_hook(exc_names[r->int_no], r->rip);
        for (;;) __asm__ volatile("cli; hlt");
    }
    if (r->int_no == 128) return syscall_handler(r);
    if (r->int_no >= 40) outb(0xA0, 0x20);   /* EOI */
    outb(0x20, 0x20);
    if (r->int_no == 32) {
        ticks++;
        tasks_tick();
        return schedule(r);                  /* смяна на задачата */
    }
    if (r->int_no == 33) keyboard_irq();
    else if (r->int_no == 44) mouse_irq();
    return r;
}
