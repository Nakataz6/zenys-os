/* Инсталатор: записва Zenys на твърдия диск (GPT + FAT32 дял, зареждане с UEFI).
 * Файловете идват от инсталационния пакет, който GRUB зарежда като модул (install.pak). */
#include "kernel.h"
#include "fs.h"
#include "sched.h"
#include "install.h"

struct install_state inst;

static uint16_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void wr64(uint8_t *p, uint64_t v) { wr32(p, (uint32_t)v); wr32(p + 4, (uint32_t)(v >> 32)); }

static uint32_t crc32(const uint8_t *d, uint32_t n) {
    uint32_t c = 0xFFFFFFFF;
    for (uint32_t i = 0; i < n; i++) {
        c ^= d[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320 & -(c & 1));
    }
    return ~c;
}

/* ---- пакетът ---- */
int install_available(void) {
    return boot.mod_start && boot.mod_end - boot.mod_start > 8 && !memcmp((void *)(uint64_t)boot.mod_start, "ZPAK", 4);
}
static uint32_t pak_count(void) { return rd32((uint8_t *)(uint64_t)boot.mod_start + 4); }
static uint64_t pak_total(void) { return boot.mod_end - boot.mod_start; }

/* ---- GPT с един дял (EFI System Partition) ---- */
static const uint8_t ESP_GUID[16] = { 0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11, 0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B };
/* „BIOS boot“: тук стои GRUB за компютри със стар BIOS (сектори 34..2047) */
static const uint8_t BIOSBOOT_GUID[16] = { 0x48, 0x61, 0x68, 0x21, 0x49, 0x64, 0x6F, 0x6E, 0x74, 0x4E, 0x65, 0x65, 0x64, 0x45, 0x46, 0x49 };

static void rand_guid(uint8_t *g, uint32_t salt) {
    uint64_t x = timer_ticks() * 6364136223846793005ULL + salt * 1442695040888963407ULL + 0x5A454E59;
    for (int i = 0; i < 16; i++) { x = x * 6364136223846793005ULL + 1442695040888963407ULL; g[i] = x >> 56; }
    g[7] = (g[7] & 0x0F) | 0x40; g[8] = (g[8] & 0x3F) | 0x80;          /* версия 4 */
}

static int write_gpt(uint64_t total, uint32_t *part_first, uint32_t *part_n) {
    uint8_t *b = kmalloc(512 * 34);
    if (!b) return -1;
    uint64_t last_usable = total - 34;
    uint32_t first = 2048, last = (uint32_t)(((last_usable + 1) / 2048) * 2048 - 1);   /* подравнено на 1 MiB */
    if (last <= first) last = (uint32_t)last_usable;
    /* предпазен MBR */
    memset(b, 0, 512);
    uint8_t *e = b + 446;
    e[0] = 0x80;                          /* „активен“: някои стари BIOS-и иначе не зареждат от диска */
    e[1] = 0; e[2] = 2; e[3] = 0; e[4] = 0xEE; e[5] = 0xFF; e[6] = 0xFF; e[7] = 0xFF;
    wr32(e + 8, 1); wr32(e + 12, total - 1 > 0xFFFFFFFF ? 0xFFFFFFFF : (uint32_t)(total - 1));
    b[510] = 0x55; b[511] = 0xAA;
    if (disk_write(0, 1, b)) { kfree(b); return -1; }
    /* таблица с дяловете: 128 записа по 128 байта = 32 сектора */
    uint8_t *ents = b + 512 * 2;
    memset(ents, 0, 512 * 32);
    memcpy(ents, ESP_GUID, 16);
    rand_guid(ents + 16, 1);
    wr64(ents + 32, first); wr64(ents + 40, last);
    const char *nm = "Zenys";
    for (int i = 0; nm[i]; i++) wr16(ents + 56 + i * 2, nm[i]);
    uint8_t *e2 = ents + 128;
    memcpy(e2, BIOSBOOT_GUID, 16);
    rand_guid(e2 + 16, 3);
    wr64(e2 + 32, 34); wr64(e2 + 40, first - 1);
    const char *bn = "BIOS boot";
    for (int i = 0; bn[i]; i++) wr16(e2 + 56 + i * 2, bn[i]);
    uint32_t ecrc = crc32(ents, 512 * 32);
    /* заглавие */
    uint8_t *h = b + 512;
    memset(h, 0, 512);
    memcpy(h, "EFI PART", 8); wr32(h + 8, 0x00010000); wr32(h + 12, 92);
    wr64(h + 24, 1); wr64(h + 32, total - 1); wr64(h + 40, 34); wr64(h + 48, last_usable);
    rand_guid(h + 56, 2);
    wr64(h + 72, 2); wr32(h + 80, 128); wr32(h + 84, 128); wr32(h + 88, ecrc);
    wr32(h + 16, crc32(h, 92));
    if (disk_write(1, 33, h)) { kfree(b); return -1; }               /* заглавие + записите */
    /* резервно копие в края на диска */
    wr64(h + 24, total - 1); wr64(h + 32, 1); wr64(h + 72, total - 33);
    wr32(h + 16, 0); wr32(h + 16, crc32(h, 92));
    if (disk_write((uint32_t)(total - 33), 32, ents) || disk_write((uint32_t)(total - 1), 1, h)) { kfree(b); return -1; }
    kfree(b);
    *part_first = first; *part_n = last - first + 1;
    return 0;
}

/* ---- стъпки ---- */
static void step(const char *s, int pct) {
    int n = kstrlen(s); if (n > 95) n = 95;
    memcpy(inst.step, s, n); inst.step[n] = 0;
    inst.percent = pct;
}
static void fmt_progress(int p) { inst.percent = 5 + p * 25 / 100; }
static void fail(const char *why) { step(why, inst.percent); inst.state = INST_FAILED; kprintf("[install] failed: %s\n", why); }

/* създава всички папки по пътя */
static void make_dirs(const char *path) {
    char p[256]; int n = kstrlen(path);
    if (n > 255) return;
    for (int i = 1; i < n; i++)
        if (path[i] == '/') { memcpy(p, path, i); p[i] = 0; fat_create(p, 1); }
}

static void install_thread(void *arg) {
    (void)arg;
    inst.state = INST_RUNNING;
    uint64_t total = disk.sectors;
    if (total > 0xFFFFFFFFULL) total = 0xFFFFFFFFULL;              /* засега до 2 TiB */
    kprintf("[install] target: %s (%u MB)\n", disk.model, (unsigned)(total / 2048));
    step("Създаване на таблица с дялове (GPT)...", 2);
    uint32_t pf, pn;
    if (write_gpt(total, &pf, &pn)) { fail("Грешка при запис на диска (GPT)"); return; }
    step("Форматиране (FAT32)...", 5);
    if (fat_format(pf, pn, "ZENYS", fmt_progress)) { fail("Грешка при форматиране"); return; }
    if (!fat_mount()) { fail("Новата файлова система не се отваря"); return; }

    const uint8_t *p = (const uint8_t *)(uint64_t)boot.mod_start + 8;
    uint32_t count = pak_count();
    uint64_t all = pak_total(), done = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint16_t nl = rd16(p);
        char path[256];
        if (nl > 255) { fail("Повреден инсталационен пакет"); return; }
        memcpy(path, p + 2, nl); path[nl] = 0;
        uint32_t size = rd32(p + 2 + nl);
        const uint8_t *data = p + 6 + nl;
        if ((uint64_t)(data + size - (const uint8_t *)(uint64_t)boot.mod_start) > all) { fail("Повреден инсталационен пакет"); return; }
        char msg[300];
        if (path[0] == '#') {                                   /* сектори, не файл */
            int bad = 0;
            if (!kstrcmp(path, "#mbr") && size == 440) {
                uint8_t *sec = kmalloc(512);
                bad = !sec || disk_read(0, 1, sec);
                if (!bad) { memcpy(sec, data, 440); bad = disk_write(0, 1, sec); }
                kfree(sec);
            } else if (!kstrcmp(path, "#core") && size % 512 == 0 && size / 512 <= 2048 - 34) {
                bad = disk_write(34, size / 512, data);
            }
            if (bad) { fail("Грешка при запис на зареждането (BIOS)"); return; }
            done += size + nl + 6;
            p = data + size;
            continue;
        }
        const char *base = path; for (const char *q = path; *q; q++) if (*q == '/') base = q + 1;
        ksprintf(msg, "Копиране: %s", base);
        step(msg, 30 + (int)(done * 68 / all));
        make_dirs(path);
        int r = fat_create(path, 0);
        if (r && r != -2) { ksprintf(msg, "Не може да се създаде %s", path); fail(msg); return; }
        if (fat_write(path, data, size) < 0) { ksprintf(msg, "Не може да се запише %s", path); fail(msg); return; }
        done += size + nl + 6;
        p = data + size;
    }
    step("Проверка...", 99);
    struct fat_entry e;
    if (fat_stat("/EFI/BOOT/BOOTX64.EFI", &e) || fat_stat("/boot/zenys.elf", &e)) { fail("Файловете за зареждане липсват"); return; }
    step("Готово", 100);
    inst.state = INST_DONE;
    kprintf("[install] done\n");
}

int install_start(void) {
    if (inst.state == INST_RUNNING || !install_available() || !disk.present) return -1;
    if (disk.sectors < 2 * 64 * 2048) return -2;                         /* поне 128 MB */
    memset(&inst, 0, sizeof(inst));
    return kthread_spawn("install", install_thread, 0) < 0 ? -1 : 0;
}

uint64_t install_size(void) { return pak_total(); }
uint32_t install_files(void) { return install_available() ? pak_count() : 0; }
