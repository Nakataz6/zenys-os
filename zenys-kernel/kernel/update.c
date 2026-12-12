/* Актуализации на Zenys.
 * Всяко сглобяване в GitHub публикува в Releases (етикет kernel-latest):
 *   zenys-update.txt – build=, version=, size=, sha256=
 *   zenys-update.pak – новото ядро, настройките на GRUB, картината и програмите (формат ZPAK)
 * Пакетът се тегли през HTTPS и се проверява (размер + SHA-256) преди да се пипне дискът.
 * Старото ядро остава като /boot/zenys-old.elf: GRUB го пуска, ако новото не тръгне. */
#include "kernel.h"
#include "fs.h"
#include "net.h"
#include "crypto.h"
#include "sched.h"
#include "install.h"
#include "update.h"

#ifndef UPDATE_URL
#define UPDATE_URL "https://github.com/Nakataz6/zenys-os/releases/download/kernel-latest/"
#endif

struct update_state upd;

static void set(int st, const char *m) {
    int n = kstrlen(m); if (n > 159) n = 159;
    memcpy(upd.msg, m, n); upd.msg[n] = 0;
    upd.state = st;
}

int update_supported(void) {
    struct fat_entry e;
    return fat_mounted() && !install_available() && !fat_stat("/boot/zenys.elf", &e);
}

static uint32_t num(const char *s) { uint32_t v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + *s++ - '0'; return v; }
static int hexb(const char *s, uint8_t *o, int n) {
    for (int i = 0; i < 2 * n; i++) {
        char c = s[i]; int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) return -1;
        if (i & 1) o[i / 2] |= v; else o[i / 2] = v << 4;
    }
    return 0;
}

void update_check(int verbose) {
    if (!update_supported()) {
        set(UPD_ERROR, "Актуализациите работят, след като Zenys е инсталиран на диска.");
        if (verbose) kprintf("Updates work after Zenys is installed on the disk\n");
        return;
    }
    set(UPD_CHECKING, "Проверка за нова версия...");
    uint32_t cap = 64 * 1024, body, len; int complete;
    uint8_t *buf = kmalloc(cap);
    if (!buf) { set(UPD_ERROR, "Няма достатъчно памет."); return; }
    int code = http_get(UPDATE_URL "zenys-update.txt", buf, cap - 1, &body, &len, &complete);
    if (code != 200 || !complete) {
        kfree(buf);
        set(UPD_ERROR, code < 0 ? "Няма връзка със сървъра за актуализации." : "Сървърът за актуализации не отговори правилно.");
        if (verbose) kprintf("update: cannot get the version list (HTTP %d)\n", code);
        return;
    }
    char *t = (char *)buf + body; t[len] = 0;
    uint32_t build = 0, size = 0; int have_sha = 0;
    char ver[32] = "";
    for (char *l = t; *l;) {
        char *e = l; while (*e && *e != '\n') e++;
        char save = *e; *e = 0;
        if (!kstrncmp(l, "build=", 6)) build = num(l + 6);
        else if (!kstrncmp(l, "size=", 5)) size = num(l + 5);
        else if (!kstrncmp(l, "sha256=", 7)) have_sha = !hexb(l + 7, upd.sha, 32);
        else if (!kstrncmp(l, "version=", 8)) { int k = 0; while (l[8 + k] && l[8 + k] != '\r' && k < 31) { ver[k] = l[8 + k]; k++; } ver[k] = 0; }
        *e = save; l = *e ? e + 1 : e;
    }
    kfree(buf);
    if (!build || !size || !have_sha || !ver[0]) { set(UPD_ERROR, "Списъкът с версии е повреден."); return; }
    upd.latest = build; upd.size = size;
    memcpy(upd.latest_ver, ver, sizeof(ver));
    char m[160];
    if (build > ZENYS_BUILD) {
        ksprintf(m, "Има нова версия: Zenys %s (%u MB).", ver, (size + (1 << 20) - 1) >> 20);
        set(UPD_AVAILABLE, m);
        kprintf("New version available: Zenys %s (you have %s). Type 'update install'.\n", ver, ZENYS_VERSION);
    } else {
        set(UPD_UPTODATE, "Имате най-новата версия.");
        if (verbose) kprintf("Zenys %s is the newest version\n", ZENYS_VERSION);
    }
}

static uint16_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void make_dirs(const char *path) {
    char p[256]; int n = kstrlen(path);
    if (n > 255) return;
    for (int i = 1; i < n; i++) if (path[i] == '/') { memcpy(p, path, i); p[i] = 0; fat_create(p, 1); }
}
static int put_file(const char *path, const uint8_t *d, uint32_t n) {
    make_dirs(path);
    int r = fat_create(path, 0);
    if (r && r != -2) return -1;
    return fat_write(path, d, n) < 0 ? -1 : 0;
}

/* обхожда пакета; check = 1: само проверява, 0: записва файловете */
static int pak_walk(const uint8_t *pak, uint32_t size, int check) {
    if (size < 8 || memcmp(pak, "ZPAK", 4)) return -1;
    uint32_t count = rd32(pak + 4), off = 8;
    int kernel_ok = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (off + 6 > size) return -1;
        uint16_t nl = rd16(pak + off);
        if (nl == 0 || nl > 255 || off + 6 + nl > size) return -1;
        char path[256]; memcpy(path, pak + off + 2, nl); path[nl] = 0;
        uint32_t n = rd32(pak + off + 2 + nl);
        const uint8_t *d = pak + off + 6 + nl;
        if ((uint64_t)off + 6 + nl + n > size) return -1;
        off += 6 + nl + n;
        if (path[0] != '/' || !kstrncmp(path, "/EFI/", 5)) continue;   /* секторите и UEFI програмата не се пипат */
        int is_kernel = !kstrcmp(path, "/boot/zenys.elf");
        if (check) { if (is_kernel && n > 64 && !memcmp(d, "\x7f" "ELF", 4)) kernel_ok = 1; continue; }
        if (is_kernel) continue;                                   /* ядрото се записва отделно */
        if (put_file(path, d, n)) { kprintf("update: cannot write %s\n", path); return -2; }
        upd.percent = 85 + (int)((uint64_t)off * 14 / size);
    }
    return check ? (kernel_ok ? 0 : -1) : 0;
}

static const uint8_t *find_kernel(const uint8_t *pak, uint32_t *n) {
    uint32_t count = rd32(pak + 4), off = 8;
    for (uint32_t i = 0; i < count; i++) {
        uint16_t nl = rd16(pak + off);
        uint32_t sz = rd32(pak + off + 2 + nl);
        if (nl == 15 && !memcmp(pak + off + 2, "/boot/zenys.elf", 15)) { *n = sz; return pak + off + 6 + nl; }
        off += 6 + nl + sz;
    }
    return 0;
}

void update_install(void) {
    if (upd.state != UPD_AVAILABLE) {
        update_check(1);
        if (upd.state != UPD_AVAILABLE) return;
    }
    uint32_t cap = upd.size + 64 * 1024, pages = (cap + 4095) / 4096, body, len; int complete;
    uint8_t *buf = pmm_alloc_aligned(pages, 1);
    if (!buf) { set(UPD_ERROR, "Няма достатъчно памет за изтеглянето."); return; }
    set(UPD_DOWNLOADING, "Изтегляне...");
    kprintf("Downloading Zenys %s (%u KB)...\n", upd.latest_ver, upd.size >> 10);
    int code = http_get(UPDATE_URL "zenys-update.pak", buf, cap, &body, &len, &complete);
    const uint8_t *pak = buf + body;
    uint8_t h[32];
    if (code != 200 || !complete) { pmm_free(buf, pages); set(UPD_ERROR, "Изтеглянето не успя. Опитайте отново."); kprintf("update: download failed (HTTP %d)\n", code); return; }
    sha256(pak, len, h);
    if (len != upd.size || memcmp(h, upd.sha, 32) || pak_walk(pak, len, 1)) {
        pmm_free(buf, pages);
        set(UPD_ERROR, "Изтегленият файл е повреден. Нищо не е променено.");
        kprintf("update: the package is damaged (size or SHA-256 differs); nothing was changed\n");
        return;
    }
    set(UPD_INSTALLING, "Инсталиране...");
    upd.percent = 80;
    uint32_t kn = 0; const uint8_t *kd = find_kernel(pak, &kn);
    /* 1) старото ядро става резервно; 2) новото ядро; 3) останалите файлове */
    struct fat_entry e;
    if (!fat_stat("/boot/zenys-old.elf", &e)) fat_delete("/boot/zenys-old.elf");
    if (fat_rename("/boot/zenys.elf", "zenys-old.elf")) {
        pmm_free(buf, pages); set(UPD_ERROR, "Не може да се запази старата версия. Нищо не е променено."); return;
    }
    if (put_file("/boot/zenys.elf", kd, kn)) {
        fat_delete("/boot/zenys.elf");
        fat_rename("/boot/zenys-old.elf", "zenys.elf");               /* връщаме старата */
        pmm_free(buf, pages); set(UPD_ERROR, "Грешка при запис на диска. Старата версия е запазена."); return;
    }
    upd.percent = 85;
    int r = pak_walk(pak, len, 0);
    pmm_free(buf, pages);
    char m[160];
    if (r) { set(UPD_ERROR, "Част от файловете не се записаха. Системата ще тръгне с новата версия."); return; }
    upd.percent = 100;
    ksprintf(m, "Zenys %s е инсталиран. Рестартирайте компютъра.", upd.latest_ver);
    set(UPD_DONE, m);
    kprintf("Zenys %s is installed. Restart the computer (reboot) to use it.\n", upd.latest_ver);
}
