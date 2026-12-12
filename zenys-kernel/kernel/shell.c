/* Прост команден ред */
#include "kernel.h"
#include "net.h"
#include "sched.h"
#include "fs.h"
#include "usb.h"
#include "user.h"

size_t kstrlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int kstrcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
int kstrncmp(const char *a, const char *b, size_t n) {
    for (; n; n--, a++, b++) { if (*a != *b) return (unsigned char)*a - (unsigned char)*b; if (!*a) return 0; }
    return 0;
}
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = a, *y = b;
    for (; n; n--, x++, y++) if (*x != *y) return *x - *y;
    return 0;
}
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) {
    void *r = d;
    if (!(((uintptr_t)d | (uintptr_t)s | n) & 7)) {          /* бързо копиране по 8 байта */
        size_t q = n / 8;
        __asm__ volatile("rep movsq" : "+D"(d), "+S"(s), "+c"(q) : : "memory");
    } else {
        __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
    }
    return r;
}

int acpi_power_off(void);
void power_off(void) {
    acpi_power_off();                 /* истински компютри: ACPI, състояние S5 */
#ifdef TEST_ACPI_ONLY
    kprintf("ACPI power off failed\n"); return;
#endif
    outw(0x604, 0x2000);              /* QEMU */
    outw(0xB004, 0x2000);             /* Bochs, стари QEMU */
    outw(0x4004, 0x3400);             /* VirtualBox */
    kprintf("Power off is not supported on this machine yet.\n");
}

void *memmove(void *d, const void *s, size_t n) {
    uint8_t *a = d; const uint8_t *b = s;
    if (a < b) while (n--) *a++ = *b++;
    else { a += n; b += n; while (n--) *--a = *--b; }
    return d;
}

void reboot(void) {
    while (inb(0x64) & 2) {}
    outb(0x64, 0xFE);                 /* рестарт чрез клавиатурния контролер */
    for (;;) __asm__ volatile("hlt");
}

void shell_exec(char *line) {
    if (!*line) return;
    if (net_is_command(line)) { net_command(line); return; }
    if (!kstrcmp(line, "help")) {
        kprintf("Commands: help, clear, info, mem, uptime, date, echo <text>,\n"
                "  ls [path], cat <file>, mkdir <dir>, touch <file>, rm <path>,\n"
                "  mv <path> <new name>, cp <file> <dest>, disk, usb, ps,\n"
                "  run <program>, kill <pid>, ifconfig, dhcp, dns <ip>,\n"
                "  ping <host>, host <name>, http <url> [file],\n"
                "  devices, user [name], passwd [new password], programs, reboot, poweroff, panic\n");
    } else if (!kstrcmp(line, "clear")) {
        console_clear();
    } else if (!kstrcmp(line, "info")) {
        kprintf("Zenys " ZENYS_VERSION " (x86_64)\nMemory: %lu MiB\n", boot.mem_kb / 1024);
    } else if (!kstrcmp(line, "uptime")) {
        uint64_t t = timer_ticks();
        kprintf("Uptime: %lu.%lu s\n", t / 100, (t % 100) / 10);
    } else if (!kstrncmp(line, "echo ", 5)) {
        kprintf("%s\n", line + 5);
    } else if (!kstrcmp(line, "color")) {
        for (int i = 0; i < 16; i++) { console_set_color((uint8_t)i, BLACK); kprintf("#"); }
        console_set_color(LGRAY, BLACK); kprintf("\n");
    } else if (!kstrcmp(line, "mem")) {
        kprintf("Total: %lu MiB, free: %lu MiB, heap used: %lu KiB\n",
                boot.mem_kb / 1024, mm_free_kb() / 1024, mm_heap_used() / 1024);
    } else if (!kstrcmp(line, "date")) {
        struct rtc_time t; rtc_read(&t);
        kprintf("%u.%u.%u  %u:%u%u:%u%u\n", t.day, t.mon, t.year, t.hour, t.min / 10, t.min % 10, t.sec / 10, t.sec % 10);
    } else if (!kstrcmp(line, "ls") || !kstrncmp(line, "ls ", 3)) {
        static struct fat_entry *ents;
        if (!ents) ents = kmalloc(sizeof(struct fat_entry) * 64);
        const char *path = line[2] ? line + 3 : "/";
        int n = ents ? fat_list(path, ents, 64) : -1;
        if (n < 0) kprintf("No such folder: %s\n", path);
        for (int i = 0; i < n; i++) {
            if (ents[i].is_dir) kprintf("  <папка>   %s/\n", ents[i].name);
            else kprintf("  %u B%s%s\n", ents[i].size, ents[i].size < 10 ? "        " : ents[i].size < 100 ? "       " :
                         ents[i].size < 1000 ? "      " : ents[i].size < 10000 ? "     " : "    ", ents[i].name);
        }
    } else if (!kstrncmp(line, "cat ", 4)) {
        struct fat_entry e;
        if (fat_stat(line + 4, &e) || e.is_dir) kprintf("No such file: %s\n", line + 4);
        else {
            char *buf = kmalloc(4097);
            int n = buf ? fat_read(&e, buf, 4096) : 0;
            for (int i = 0; i < n; i++) if (buf[i] != '\r') console_putc(buf[i]);
            if (n && buf[n - 1] != '\n') kprintf("\n");
            if (e.size > 4096) kprintf("... (%u bytes total)\n", e.size);
            kfree(buf);
        }
    } else if (!kstrncmp(line, "mkdir ", 6) || !kstrncmp(line, "touch ", 6)) {
        int r = fat_create(line + 6, line[0] == 'm');
        if (r) kprintf(r == -2 ? "Already exists: %s\n" : "Cannot create: %s\n", line + 6);
    } else if (!kstrncmp(line, "rm ", 3)) {
        if (fat_delete(line + 3)) kprintf("Cannot delete: %s\n", line + 3);
    } else if (!kstrncmp(line, "mv ", 3)) {
        char *a = line + 3, *b = a;
        while (*b && *b != ' ') b++;
        if (!*b) kprintf("Usage: mv <path> <new name>\n");
        else { *b++ = 0; if (fat_rename(a, b)) kprintf("Cannot rename: %s\n", a); }
    } else if (!kstrncmp(line, "cp ", 3)) {
        char *a = line + 3, *b = a;
        while (*b && *b != ' ') b++;
        if (!*b) { kprintf("Usage: cp <file> <destination>\n"); return; }
        *b++ = 0;
        struct fat_entry e, d;
        if (fat_stat(a, &e) || e.is_dir) { kprintf("No such file: %s\n", a); return; }
        char dst[256];
        int bl = kstrlen(b);
        if (bl > 200) { kprintf("Path too long\n"); return; }
        memcpy(dst, b, bl + 1);
        if (!fat_stat(b, &d) && d.is_dir) {                 /* в папка: със същото име */
            const char *nm = a + kstrlen(a);
            while (nm > a && nm[-1] != '/') nm--;
            if (bl + 1 + kstrlen(nm) > 250) { kprintf("Path too long\n"); return; }
            ksprintf(dst, "%s%s%s", b, (bl && b[bl - 1] == '/') ? "" : "/", nm);
        }
        uint64_t pages = (e.size + 4095) / 4096; if (!pages) pages = 1;
        uint8_t *buf = pmm_alloc_aligned(pages, 1);
        if (!buf) { kprintf("Not enough memory\n"); return; }
        int n = fat_read(&e, buf, e.size);
        int c = fat_create(dst, 0);
        if (n != (int)e.size || (c && c != -2) || fat_write(dst, buf, e.size) != (int)e.size) kprintf("Cannot copy to %s\n", dst);
        else kprintf("Copied %u bytes to %s\n", e.size, dst);
        pmm_free(buf, pages);
    } else if (!kstrcmp(line, "devices") || !kstrcmp(line, "lspci")) {
        pci_list();
    } else if (!kstrcmp(line, "usb")) {
        if (!usb.controller) { kprintf("No USB controller (xHCI)\n"); return; }
        kprintf("USB controller: %d ports, %d hub(s), %d keyboard(s), %d mouse/mice\n", usb.ports, usb.hubs, usb.keyboards, usb.mice);
        if (fat_usb_mounted()) kprintf("Flash drive: %s, %u MB, FAT32 \"%s\", free %lu MB\n  Files: folder /USB\n", usb.storage_name,
                                       usb.storage_sectors / 2048, fat_usb_label(), fat_usb_free_bytes() >> 20);
        else if (usb.storage) kprintf("Flash drive: %s, %u MB (no FAT32 file system)\n", usb.storage_name, usb.storage_sectors / 2048);
        else kprintf("No flash drive\n");
    } else if (!kstrcmp(line, "disk")) {
        extern char ahci_diag[];
        if (!disk.present) kprintf("No disk found\n%s", ahci_diag);
        else {
            kprintf("Disk: %s, %u MB\n", disk.model, (unsigned)(disk.sectors / 2048));
            if (fat_mounted()) kprintf("FAT32 \"%s\", free %lu MB\n", fat_label(), fat_free_bytes() >> 20);
            else kprintf("No FAT32 file system\n");
        }
    } else if (!kstrcmp(line, "programs") || !kstrcmp(line, "run")) {
        kprintf("Built-in:");
        for (const struct userprog *p = user_programs; p->name; p++) kprintf(" %s", p->name);
        static struct fat_entry *ents;
        if (!ents) ents = kmalloc(sizeof(struct fat_entry) * 64);
        int n = (ents && fat_mounted()) ? fat_list("/Програми", ents, 64) : -1;
        if (n > 0) {
            kprintf("\nOn disk (/Програми):");
            for (int i = 0; i < n; i++) {
                char nm[64]; int k = 0;
                while (ents[i].name[k] && ents[i].name[k] != '.' && k < 63) { nm[k] = ents[i].name[k]; k++; }
                nm[k] = 0;
                kprintf(" %s", nm);
            }
        }
        kprintf("\nStart one with: run <program>\n");
    } else if (!kstrncmp(line, "run ", 4)) {
        int pid = process_spawn(line + 4);
        if (pid < 0) kprintf("Cannot start '%s' (type 'programs')\n", line + 4);
        else kprintf("[%d] %s started\n", pid, line + 4);
    } else if (!kstrncmp(line, "kill ", 5)) {
        int pid = 0;
        for (const char *c = line + 5; *c >= '0' && *c <= '9'; c++) pid = pid * 10 + (*c - '0');
        kprintf(process_kill(pid) ? "Process %d stopped\n" : "No such program: %d\n", pid);
    } else if (!kstrcmp(line, "ps")) {
        static const char *st[] = { "-", "ready", "running", "sleeping", "finished" };
        kprintf("PID  NAME        STATE      CPU\n");
        for (int i = 0; i < MAXTASK; i++) {
            struct task *t = &tasks[i];
            if (t->state == T_UNUSED) continue;
            kprintf("%d", t->pid); for (int k = t->pid < 10 ? 1 : 2; k < 5; k++) kprintf(" ");
            kprintf("%s", t->name); for (int k = kstrlen(t->name); k < 12; k++) kprintf(" ");
            kprintf("%s", st[t->state]); for (int k = kstrlen(st[t->state]); k < 11; k++) kprintf(" ");
            kprintf("%lu.%lu s%s\n", t->ticks / 100, (t->ticks / 10) % 10, t->user ? "" : "  (kernel)");
        }
    } else if (!kstrcmp(line, "user") || !kstrncmp(line, "user ", 5)) {
        if (!line[4]) kprintf("User: %s, password: %s\n", user.name, user.has_pw ? "yes" : "no");
        else if (!fat_mounted()) kprintf("No disk: settings cannot be saved\n");
        else if (user_set_name(line + 5)) kprintf("Cannot save the name\n");
        else kprintf("User name: %s\n", user.name);
    } else if (!kstrcmp(line, "passwd") || !kstrncmp(line, "passwd ", 7)) {
        if (!fat_mounted()) kprintf("No disk: settings cannot be saved\n");
        else if (user_set_password(line[6] ? line + 7 : 0)) kprintf("Cannot save the password\n");
        else { if (console_hook) console_clear(); kprintf(user.has_pw ? "Password set. It is asked on the login screen.\n" : "Password removed.\n"); }
    } else if (!kstrcmp(line, "poweroff")) {
        power_off();
    } else if (!kstrcmp(line, "reboot")) {
        reboot();
    } else if (!kstrcmp(line, "panic")) {
        /* тест на обработката на грешки: истинско делене на 0 от процесора */
        __asm__ volatile("xor %%ecx, %%ecx; mov $1, %%eax; xor %%edx, %%edx; div %%ecx" ::: "eax", "ecx", "edx");
    } else {
        kprintf("Unknown command: %s (type 'help')\n", line);
    }
}

void shell_run(void) {
    char line[128]; size_t len = 0;
    kprintf("\nType 'help' for a list of commands.\n");
    for (;;) {
        console_set_color(LGREEN, BLACK); kprintf("zenys> ");
        console_set_color(LGRAY, BLACK);
        len = 0;
        for (;;) {
            int c = keyboard_getchar();
            if (c < 0) { __asm__ volatile("hlt"); continue; }   /* чакаме прекъсване */
            if (c == '\n') { console_putc('\n'); break; }
            if (c == '\b') { if (len) { len--; console_putc('\b'); } continue; }
            if (c >= 32 && c < 127 && len < sizeof(line) - 1) { line[len++] = (char)c; console_putc((char)c); }
        }
        line[len] = 0;
        shell_exec(line);
    }
}
