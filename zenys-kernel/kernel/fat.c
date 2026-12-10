/* FAT32: четене на директории и файлове (с дълги имена, вкл. кирилица) и презаписване на файлове */
#include "kernel.h"
#include "fs.h"

#include "sched.h"
#include "usb.h"

/* Два тома: 0 = вътрешният диск, 1 = USB флашка (вижда се като /USB) */
struct fatvol {
    int mounted, fat_dirty, dev, dev_tried;
    uint32_t fsinfo_lba, part_lba, fat_lba, data_lba, root_cluster, spc, fat_size, nfats, nclusters;
    uint64_t free_clusters;
    char label[12];
    uint8_t fatbuf[512];
    uint32_t fatbuf_lba;
};
static struct fatvol vols[2] = { { .dev = 0, .fatbuf_lba = 0xFFFFFFFF }, { .dev = 1, .fatbuf_lba = 0xFFFFFFFF } };
static struct fatvol *V = &vols[0];
#define mounted       (V->mounted)
#define fat_dirty     (V->fat_dirty)
#define fsinfo_lba    (V->fsinfo_lba)
#define part_lba      (V->part_lba)
#define fat_lba       (V->fat_lba)
#define data_lba      (V->data_lba)
#define root_cluster  (V->root_cluster)
#define spc           (V->spc)
#define fat_size      (V->fat_size)
#define nfats         (V->nfats)
#define nclusters     (V->nclusters)
#define free_clusters (V->free_clusters)
#define label         (V->label)
#define fatbuf        (V->fatbuf)
#define fatbuf_lba    (V->fatbuf_lba)
static uint8_t sec[512];

static int vread(uint32_t lba, uint32_t n, void *b) { return V->dev ? usb_msd_read(lba, n, b) : disk_read(lba, n, b); }
static int vwrite(uint32_t lba, uint32_t n, const void *b) { return V->dev ? usb_msd_write(lba, n, b) : disk_write(lba, n, b); }

#define EOC 0x0FFFFFF8


static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void wr16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
static uint32_t clus_lba(uint32_t c) { return data_lba + (c - 2) * spc; }

static int is_fat32(const uint8_t *b) {
    return b[510] == 0x55 && b[511] == 0xAA && !kstrncmp((const char *)b + 82, "FAT32", 5) && rd16(b + 11) == 512;
}

/* записва променения сектор от FAT (във всички копия) */
static void fat_flush(void) {
    if (!fat_dirty) return;
    for (uint32_t k = 0; k < nfats; k++) vwrite(fatbuf_lba + k * fat_size, 1, fatbuf);
    fat_dirty = 0;
}

static uint32_t fat_get(uint32_t c) {
    uint32_t lba = fat_lba + c * 4 / 512;
    if (lba != fatbuf_lba) { fat_flush(); if (vread(lba, 1, fatbuf)) { fatbuf_lba = 0xFFFFFFFF; return EOC; } fatbuf_lba = lba; }
    return rd32(fatbuf + (c * 4) % 512) & 0x0FFFFFFF;
}

static void fat_set(uint32_t c, uint32_t v) {
    uint32_t lba = fat_lba + c * 4 / 512;
    if (lba != fatbuf_lba) { fat_flush(); vread(lba, 1, fatbuf); fatbuf_lba = lba; }
    uint8_t *p = fatbuf + (c * 4) % 512;
    uint32_t old = rd32(p);
    wr32(p, (old & 0xF0000000) | (v & 0x0FFFFFFF));
    fat_dirty = 1;
    if ((old & 0x0FFFFFFF) == 0 && v) free_clusters--;
    if ((old & 0x0FFFFFFF) && !v) free_clusters++;
}

/* GPT: първият дял с FAT32 */
static uint32_t gpt_find_fat(void) {
    uint8_t h[512];
    if (vread(1, 1, h) || memcmp(h, "EFI PART", 8)) return 0;
    uint32_t elba = rd32(h + 72), n = rd32(h + 80), esz = rd32(h + 84);
    if (esz < 128 || esz > 512 || n > 256) return 0;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t off = i * esz, lba = elba + off / 512;
        if (vread(lba, 1, h)) return 0;
        uint8_t *e = h + off % 512;
        int empty = 1;
        for (int k = 0; k < 16; k++) if (e[k]) empty = 0;
        if (empty) continue;
        uint32_t first = rd32(e + 32);
        if (!vread(first, 1, sec) && is_fat32(sec)) return first;
    }
    return 0;
}

static int x_mount(void) {
    mounted = 0;
    fatbuf_lba = 0xFFFFFFFF; fat_dirty = 0;
    if (!(V->dev ? usb.storage : disk.present) || vread(0, 1, sec)) return 0;
    part_lba = 0;
    if (!is_fat32(sec)) {                       /* таблица на дяловете (MBR или GPT) */
        if (sec[510] != 0x55 || sec[511] != 0xAA) return 0;
        int gpt = 0;
        for (int i = 0; i < 4; i++) {
            uint8_t *e = sec + 446 + i * 16;
            if (e[4] == 0xEE) gpt = 1;
            if (e[4] == 0x0B || e[4] == 0x0C) { part_lba = rd32(e + 8); break; }
        }
        if (!part_lba && gpt) part_lba = gpt_find_fat();
        if (!part_lba || vread(part_lba, 1, sec) || !is_fat32(sec)) return 0;
    }
    fsinfo_lba = rd16(sec + 48) ? part_lba + rd16(sec + 48) : 0;
    spc = sec[13];
    nfats = sec[16];
    fat_size = rd32(sec + 36);
    root_cluster = rd32(sec + 44);
    fat_lba = part_lba + rd16(sec + 14);
    data_lba = fat_lba + nfats * fat_size;
    nclusters = (rd32(sec + 32) - (data_lba - part_lba)) / spc;
    memcpy(label, sec + 71, 11); label[11] = 0;
    for (int i = 10; i >= 0 && label[i] == ' '; i--) label[i] = 0;
    /* броим свободните клъстери веднъж при монтиране */
    free_clusters = 0;
    for (uint32_t c = 2; c < nclusters + 2; c++) if (fat_get(c) == 0) free_clusters++;
    mounted = 1;
    return 1;
}

/* обновява брояча на свободните клъстери в сектора FSInfo */
static void fsinfo_sync(void) {
    fat_flush();
    if (!fsinfo_lba || vread(fsinfo_lba, 1, sec)) return;
    if (rd32(sec) != 0x41615252 || rd32(sec + 484) != 0x61417272) return;
    wr32(sec + 488, (uint32_t)free_clusters);
    wr32(sec + 492, 0xFFFFFFFF);
    vwrite(fsinfo_lba, 1, sec);
}

/* ---- директории ---- */
static int utf16_to_utf8(const uint16_t *in, int n, char *out, int max) {
    int o = 0;
    for (int i = 0; i < n && in[i] && in[i] != 0xFFFF; i++) {
        uint16_t c = in[i];
        if (c < 0x80 && o < max - 1) out[o++] = c;
        else if (c < 0x800 && o < max - 2) { out[o++] = 0xC0 | c >> 6; out[o++] = 0x80 | (c & 63); }
        else if (o < max - 3) { out[o++] = 0xE0 | c >> 12; out[o++] = 0x80 | ((c >> 6) & 63); out[o++] = 0x80 | (c & 63); }
    }
    out[o] = 0;
    return o;
}

typedef int (*dir_cb)(struct fat_entry *e, void *ctx);

static void dir_iter(uint32_t cluster, dir_cb cb, void *ctx) {
    uint16_t lfn[260]; int lfn_ok = 0;
    for (uint32_t c = cluster; c >= 2 && c < EOC; c = fat_get(c)) {
        for (uint32_t s = 0; s < spc; s++) {
            uint32_t lba = clus_lba(c) + s;
            uint8_t buf[512];
            if (vread(lba, 1, buf)) return;
            for (int i = 0; i < 512; i += 32) {
                uint8_t *d = buf + i;
                if (d[0] == 0) return;                          /* край на директорията */
                if (d[0] == 0xE5) { lfn_ok = 0; continue; }     /* изтрит */
                if (d[11] == 0x0F) {                            /* част от дълго име */
                    int seq = d[0] & 0x1F;
                    if (d[0] & 0x40) { memset(lfn, 0, sizeof(lfn)); lfn_ok = 1; }
                    if (seq < 1 || seq > 20) { lfn_ok = 0; continue; }
                    static const int off[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
                    for (int k = 0; k < 13; k++) lfn[(seq - 1) * 13 + k] = rd16(d + off[k]);
                    continue;
                }
                if (d[11] & 0x08) { lfn_ok = 0; continue; }     /* етикет на диска */
                struct fat_entry e;
                if (lfn_ok) utf16_to_utf8(lfn, 260, e.name, sizeof(e.name));
                else {                                          /* кратко име 8.3 */
                    int o = 0;
                    for (int k = 0; k < 8 && d[k] != ' '; k++) e.name[o++] = (d[12] & 0x08) && d[k] >= 'A' && d[k] <= 'Z' ? d[k] + 32 : d[k];
                    if (d[8] != ' ') {
                        e.name[o++] = '.';
                        for (int k = 8; k < 11 && d[k] != ' '; k++) e.name[o++] = (d[12] & 0x10) && d[k] >= 'A' && d[k] <= 'Z' ? d[k] + 32 : d[k];
                    }
                    e.name[o] = 0;
                }
                lfn_ok = 0;
                if (!kstrcmp(e.name, ".") || !kstrcmp(e.name, "..")) continue;
                e.cluster = (uint32_t)rd16(d + 20) << 16 | rd16(d + 26);
                e.size = rd32(d + 28);
                e.is_dir = (d[11] & 0x10) != 0;
                e.dirent_lba = lba; e.dirent_off = i;
                if (cb(&e, ctx)) return;
            }
        }
    }
}

static int name_eq(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return 0;
    }
    return b[n] == 0;
}

struct find_ctx { const char *name; int len; struct fat_entry *out; int found; };
static int find_cb(struct fat_entry *e, void *p) {
    struct find_ctx *c = p;
    if (name_eq(c->name, e->name, c->len)) { *c->out = *e; c->found = 1; return 1; }
    return 0;
}

static int x_stat(const char *path, struct fat_entry *e) {
    if (!mounted) return -1;
    struct fat_entry cur = { "/", root_cluster, 0, 1, 0, 0, 0 };
    while (*path) {
        while (*path == '/') path++;
        if (!*path) break;
        int len = 0; while (path[len] && path[len] != '/') len++;
        if (!cur.is_dir) return -1;
        struct find_ctx c = { path, len, &cur, 0 };
        struct fat_entry dir = cur;
        dir_iter(dir.cluster, find_cb, &c);
        if (!c.found) return -1;
        path += len;
    }
    *e = cur;
    return 0;
}

struct list_ctx { struct fat_entry *out; int n, max; };
static int list_cb(struct fat_entry *e, void *p) {
    struct list_ctx *c = p;
    if (c->n < c->max) c->out[c->n++] = *e;
    return c->n >= c->max;
}

static int x_list(const char *path, struct fat_entry *out, int max) {
    struct fat_entry d;
    if (x_stat(path, &d) || !d.is_dir) return -1;
    struct list_ctx c = { out, 0, max };
    dir_iter(d.cluster, list_cb, &c);
    /* папките първо, после по име */
    for (int i = 1; i < c.n; i++)
        for (int j = i; j > 0; j--) {
            struct fat_entry *a = &out[j - 1], *b = &out[j];
            int swap = (b->is_dir && !a->is_dir) || (b->is_dir == a->is_dir && kstrcmp(b->name, a->name) < 0);
            if (!swap) break;
            struct fat_entry t = *a; *a = *b; *b = t;
        }
    return c.n;
}

static int x_read(const struct fat_entry *e, void *buf, uint32_t max) {
    uint32_t left = e->size < max ? e->size : max, done = 0;
    uint8_t *out = buf;
    for (uint32_t c = e->cluster; left && c >= 2 && c < EOC; c = fat_get(c))
        for (uint32_t s = 0; s < spc && left; s++) {
            if (left >= 512) { if (vread(clus_lba(c) + s, 1, out + done)) return done; done += 512; left -= 512; }
            else { if (vread(clus_lba(c) + s, 1, sec)) return done; memcpy(out + done, sec, left); done += left; left = 0; }
        }
    return done;
}

/* Презаписва съдържанието на съществуващ файл */
static int x_write(const char *path, const void *data, uint32_t len) {
    struct fat_entry e;
    if (x_stat(path, &e) || e.is_dir) return -1;
    uint32_t csize = spc * 512, need = (len + csize - 1) / csize;
    if (need > free_clusters + (e.size + csize - 1) / csize) return -1;   /* няма място */
    /* освобождаваме старите клъстери */
    for (uint32_t c = e.cluster; c >= 2 && c < EOC;) { uint32_t n = fat_get(c); fat_set(c, 0); c = n; }
    /* заемаме нови клъстери и записваме данните на парчета от поредни клъстери */
    uint32_t first = 0, prev = 0, hint = 2;
    const uint8_t *src = data;
    uint8_t *chunk = kmalloc(128 * 1024);
    uint32_t run_start = 0, run_n = 0, run_k = 0;           /* текущо парче: първи клъстер, брой, индекс */
    uint32_t max_run = chunk ? (128 * 1024) / csize : 1;
    if (!max_run) max_run = 1;
    for (uint32_t k = 0; k <= need; k++) {
        uint32_t c = 0;
        if (k < need) {
            while (hint < nclusters + 2 && fat_get(hint) != 0) hint++;
            if (hint >= nclusters + 2) { kfree(chunk); return -1; }
            c = hint++;
            fat_set(c, 0x0FFFFFFF);
            if (prev) fat_set(prev, c); else first = c;
            prev = c;
        }
        if (run_n && (k == need || c != run_start + run_n || run_n == max_run)) {   /* записваме парчето */
            for (uint32_t j = 0; j < run_n; j++) {
                uint32_t off = (run_k + j) * csize;
                uint8_t *dst = chunk ? chunk + j * csize : sec;
                uint32_t sz = chunk ? csize : 512;
                memset(dst, 0, sz);
                if (off < len) memcpy(dst, src + off, len - off < sz ? len - off : sz);
                if (!chunk) {                                 /* без буфер: сектор по сектор */
                    for (uint32_t s2 = 0; s2 < spc; s2++) {
                        memset(sec, 0, 512);
                        uint32_t o2 = off + s2 * 512;
                        if (o2 < len) memcpy(sec, src + o2, len - o2 < 512 ? len - o2 : 512);
                        vwrite(clus_lba(run_start + j) + s2, 1, sec);
                    }
                }
            }
            if (chunk) vwrite(clus_lba(run_start), run_n * spc, chunk);
            run_n = 0;
        }
        if (k < need) { if (!run_n) { run_start = c; run_k = k; } run_n++; }
    }
    kfree(chunk);
    /* обновяваме записа в директорията: първи клъстер и размер */
    if (vread(e.dirent_lba, 1, sec)) return -1;
    uint8_t *d = sec + e.dirent_off;
    wr16(d + 20, first >> 16);
    wr16(d + 26, first & 0xFFFF);
    wr32(d + 28, len);
    int r = vwrite(e.dirent_lba, 1, sec) ? -1 : (int)len;
    fsinfo_sync();
    return r;
}

/* ===== създаване, изтриване и преименуване ===== */

struct slot { uint32_t lba; uint16_t off; };

static uint32_t alloc_cluster(void) {
    for (uint32_t c = 2; c < nclusters + 2; c++)
        if (fat_get(c) == 0) {
            fat_set(c, 0x0FFFFFFF);
            memset(sec, 0, 512);
            for (uint32_t s = 0; s < spc; s++) vwrite(clus_lba(c) + s, 1, sec);
            return c;
        }
    return 0;
}

static void free_chain(uint32_t c) {
    while (c >= 2 && c < EOC) { uint32_t n = fat_get(c); fat_set(c, 0); c = n; }
}

/* намира n поредни свободни записа в директорията; при нужда я удължава с нов клъстер */
static int find_free_slots(uint32_t dir, int n, struct slot *out) {
    int run = 0;
    uint32_t c = dir, last = dir;
    uint8_t buf[512];
    while (c >= 2 && c < EOC) {
        for (uint32_t s = 0; s < spc; s++) {
            uint32_t lba = clus_lba(c) + s;
            if (vread(lba, 1, buf)) return -1;
            for (int i = 0; i < 512; i += 32) {
                if (buf[i] == 0 || buf[i] == 0xE5) {
                    out[run].lba = lba; out[run].off = i;
                    if (++run == n) return 0;
                } else run = 0;
            }
        }
        last = c;
        c = fat_get(c);
    }
    while (run < n) {                                    /* удължаваме директорията */
        uint32_t nc = alloc_cluster();
        if (!nc) return -1;
        fat_set(last, nc);
        last = nc;
        for (uint32_t s = 0; s < spc && run < n; s++)
            for (int i = 0; i < 512 && run < n; i += 32) { out[run].lba = clus_lba(nc) + s; out[run].off = i; run++; }
    }
    return 0;
}

static void slot_write(struct slot sl, const uint8_t *ent) {
    vread(sl.lba, 1, sec);
    memcpy(sec + sl.off, ent, 32);
    vwrite(sl.lba, 1, sec);
}

/* има ли вече такова кратко име 8.3 в директорията */
static int short_exists(uint32_t dir, const uint8_t *sn) {
    uint8_t buf[512];
    for (uint32_t c = dir; c >= 2 && c < EOC; c = fat_get(c))
        for (uint32_t s = 0; s < spc; s++) {
            if (vread(clus_lba(c) + s, 1, buf)) return 1;
            for (int i = 0; i < 512; i += 32) {
                if (buf[i] == 0) return 0;
                if (buf[i] != 0xE5 && buf[i + 11] != 0x0F && !memcmp(buf + i, sn, 11)) return 1;
            }
        }
    return 0;
}

static int utf8_to_utf16(const char *s, uint16_t *out, int max) {
    int n = 0;
    const uint8_t *p = (const uint8_t *)s;
    while (*p && n < max) {
        uint32_t c = *p++;
        if (c >= 0xE0 && p[0] && p[1]) { c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63); p += 2; }
        else if (c >= 0xC0 && p[0]) { c = (c & 31) << 6 | (p[0] & 63); p++; }
        out[n++] = c;
    }
    return n;
}

static void make_short(uint32_t dir, const char *name, uint8_t *sn) {
    char base[8], ext[3]; int bl = 0, el = 0;
    const char *dot = 0;
    for (const char *p = name; *p; p++) if (*p == '.') dot = p;
    for (const char *p = name; *p && p != dot && bl < 6; p++) {
        char c = *p;
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) base[bl++] = c;
    }
    if (dot) for (const char *p = dot + 1; *p && el < 3; p++) {
        char c = *p;
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) ext[el++] = c;
    }
    if (!bl) { memcpy(base, "ZNS", 3); bl = 3; }
    for (int n = 1; n < 100000; n++) {
        char num[8]; int nl = 0;
        for (int v = n; v; v /= 10) num[nl++] = '0' + v % 10;
        int keep = 8 - 1 - nl; if (keep > bl) keep = bl;
        memset(sn, ' ', 11);
        memcpy(sn, base, keep);
        sn[keep] = '~';
        for (int k = 0; k < nl; k++) sn[keep + 1 + k] = num[nl - 1 - k];
        memcpy(sn + 8, ext, el);
        if (!short_exists(dir, sn)) return;
    }
}

static uint8_t lfn_sum(const uint8_t *sn) {
    uint8_t s = 0;
    for (int i = 0; i < 11; i++) s = ((s & 1) << 7) + (s >> 1) + sn[i];
    return s;
}

static void fat_now(uint16_t *date, uint16_t *time) {
    struct rtc_time t; rtc_read(&t);
    *date = (uint16_t)(((t.year - 1980) << 9) | (t.mon << 5) | t.day);
    *time = (uint16_t)((t.hour << 11) | (t.min << 5) | (t.sec / 2));
}

/* името е точно 8.3 с главни букви (напр. EFI, BOOTX64.EFI) – пишем го без дълго име */
static int exact_short(const char *n, uint8_t *sn) {
    memset(sn, ' ', 11);
    int i = 0, k = 0;
    for (; n[i] && n[i] != '.'; i++, k++) {
        char c = n[i];
        if (k >= 8 || !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
        sn[k] = c;
    }
    if (!k) return 0;
    if (n[i] == '.') {
        i++; k = 0;
        for (; n[i]; i++, k++) {
            char c = n[i];
            if (k >= 3 || !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
            sn[8 + k] = c;
        }
        if (!k) return 0;
    }
    return 1;
}

/* записва дълго име + кратък запис в dir; ent32 е готовият кратък запис (без името) */
static int dir_add(uint32_t dir, const char *name, uint8_t *ent) {
    uint8_t sn[11];
    if (exact_short(name, sn) && !short_exists(dir, sn)) {
        struct slot one;
        if (find_free_slots(dir, 1, &one)) return -1;
        memcpy(ent, sn, 11);
        slot_write(one, ent);
        return 0;
    }
    uint16_t u[130];
    int n = utf8_to_utf16(name, u, 128);
    if (n == 0) return -1;
    int nl = (n + 12) / 13;
    struct slot sl[12];
    make_short(dir, name, ent);
    if (find_free_slots(dir, nl + 1, sl)) return -1;
    uint8_t sum = lfn_sum(ent);
    static const int off[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
    for (int k = 0; k < nl; k++) {                       /* LFN записите са в обратен ред */
        int seq = nl - k;
        uint8_t l[32]; memset(l, 0, 32);
        l[0] = seq | (k == 0 ? 0x40 : 0);
        l[11] = 0x0F; l[13] = sum;
        for (int j = 0; j < 13; j++) {
            int idx = (seq - 1) * 13 + j;
            uint16_t ch = idx < n ? u[idx] : idx == n ? 0 : 0xFFFF;
            wr16(l + off[j], ch);
        }
        slot_write(sl[k], l);
    }
    slot_write(sl[nl], ent);
    return 0;
}

/* премахва записа (и дългото му име) от директорията */
static void dir_remove(uint32_t dir, uint32_t lba, uint16_t off) {
    struct slot run[24]; int rn = 0;
    uint8_t buf[512];
    for (uint32_t c = dir; c >= 2 && c < EOC; c = fat_get(c))
        for (uint32_t s = 0; s < spc; s++) {
            uint32_t l = clus_lba(c) + s;
            if (vread(l, 1, buf)) return;
            for (int i = 0; i < 512; i += 32) {
                if (buf[i] == 0) return;
                if (buf[i] != 0xE5 && buf[i + 11] == 0x0F) { if (rn < 24) { run[rn].lba = l; run[rn].off = i; rn++; } continue; }
                if (l == lba && i == off) {
                    if (rn < 24) { run[rn].lba = l; run[rn].off = i; rn++; }
                    for (int k = 0; k < rn; k++) {
                        vread(run[k].lba, 1, sec);
                        sec[run[k].off] = 0xE5;
                        vwrite(run[k].lba, 1, sec);
                    }
                    return;
                }
                rn = 0;
            }
        }
}

/* разделя "/a/b/c" на родител "/a/b" и име "c" */
static int split(const char *path, char *parent, const char **name) {
    int len = kstrlen(path), cut = -1;
    while (len > 1 && path[len - 1] == '/') len--;
    for (int i = 0; i < len; i++) if (path[i] == '/') cut = i;
    if (cut < 0 || len - cut - 1 <= 0 || cut >= 255) return -1;
    memcpy(parent, path, cut); parent[cut] = 0;
    if (cut == 0) { parent[0] = '/'; parent[1] = 0; }
    *name = path + cut + 1;
    return 0;
}

static int valid_name(const char *n) {
    if (!*n || kstrlen(n) > 120 || !kstrcmp(n, ".") || !kstrcmp(n, "..")) return 0;
    for (const char *p = n; *p; p++) if (*p == '/' || *p == '\\' || *p == ':' || *p == '*' || *p == '?' || *p == '"' || *p == '<' || *p == '>' || *p == '|') return 0;
    return 1;
}

static int x_create(const char *path, int is_dir) {
    char parent[256]; const char *name;
    struct fat_entry p, e;
    if (!mounted || split(path, parent, &name) || !valid_name(name)) return -1;
    if (x_stat(parent, &p) || !p.is_dir) return -1;
    if (!x_stat(path, &e)) return -2;                  /* вече съществува */
    uint32_t pc = p.cluster ? p.cluster : root_cluster;
    uint32_t c = 0;
    uint16_t date, time; fat_now(&date, &time);
    if (is_dir) {
        if (!(c = alloc_cluster())) return -1;
        uint8_t d[64]; memset(d, 0, 64);                 /* записите "." и ".." */
        memset(d, ' ', 11); d[0] = '.';
        memset(d + 32, ' ', 11); d[32] = d[33] = '.';
        for (int k = 0; k < 2; k++) {
            uint8_t *x = d + k * 32;
            uint32_t cl = k == 0 ? c : (pc == root_cluster ? 0 : pc);
            x[11] = 0x10;
            wr16(x + 14, time); wr16(x + 16, date); wr16(x + 18, date); wr16(x + 22, time); wr16(x + 24, date);
            wr16(x + 20, cl >> 16); wr16(x + 26, cl & 0xFFFF);
        }
        vread(clus_lba(c), 1, sec);
        memcpy(sec, d, 64);
        vwrite(clus_lba(c), 1, sec);
    }
    uint8_t ent[32]; memset(ent, 0, 32);
    ent[11] = is_dir ? 0x10 : 0x20;
    wr16(ent + 14, time); wr16(ent + 16, date); wr16(ent + 18, date); wr16(ent + 22, time); wr16(ent + 24, date);
    wr16(ent + 20, c >> 16); wr16(ent + 26, c & 0xFFFF);
    int r = dir_add(pc, name, ent);
    if (r && c) free_chain(c);
    fsinfo_sync();
    return r;
}

static int x_delete(const char *path) {
    char parent[256]; const char *name;
    struct fat_entry p, e;
    if (!mounted || split(path, parent, &name)) return -1;
    if (x_stat(parent, &p) || x_stat(path, &e)) return -1;
    if (e.is_dir) {                                      /* първо съдържанието */
        struct fat_entry *kids = kmalloc(sizeof(struct fat_entry) * 16);
        char *sub = kmalloc(512);
        if (!kids || !sub) { kfree(kids); kfree(sub); return -1; }
        int n;
        while ((n = x_list(path, kids, 16)) > 0) {
            int ok = 0;
            for (int i = 0; i < n; i++) {
                ksprintf(sub, "%s/%s", path, kids[i].name);
                if (!x_delete(sub)) ok = 1;
            }
            if (!ok) break;
        }
        kfree(kids); kfree(sub);
    }
    free_chain(e.cluster);
    dir_remove(p.cluster ? p.cluster : root_cluster, e.dirent_lba, e.dirent_off);
    fsinfo_sync();
    return 0;
}

static int x_rename(const char *path, const char *newname) {
    char parent[256], np[512]; const char *name;
    struct fat_entry p, e, t;
    if (!mounted || split(path, parent, &name) || !valid_name(newname)) return -1;
    if (x_stat(parent, &p) || x_stat(path, &e)) return -1;
    ksprintf(np, "%s/%s", kstrcmp(parent, "/") ? parent : "", newname);
    if (!x_stat(np, &t) && !(t.dirent_lba == e.dirent_lba && t.dirent_off == e.dirent_off)) return -2;
    uint32_t pc = p.cluster ? p.cluster : root_cluster;
    uint8_t ent[32];
    vread(e.dirent_lba, 1, sec);
    memcpy(ent, sec + e.dirent_off, 32);                 /* пазим атрибути, дати, клъстер, размер */
    dir_remove(pc, e.dirent_lba, e.dirent_off);
    int r = dir_add(pc, newname, ent);
    fsinfo_sync();
    return r;
}


/* ===== форматиране: нова FAT32 файлова система в дял от lba с дадения брой сектори ===== */
static int x_format(uint32_t lba, uint32_t nsect, const char *lbl, void (*progress)(int pct)) {
    if (nsect < 70000) return -1;                         /* FAT32 иска поне 65525 клъстера */
    uint32_t spc_ = nsect <= 532480 ? 1 : nsect <= 16777216 ? 8 : nsect <= 33554432 ? 16 : nsect <= 67108864 ? 32 : 64;
    uint32_t rsvd = 32, nf = 2;
    uint32_t t1 = nsect - rsvd, t2 = (256 * spc_ + nf) / 2;
    uint32_t fsz = (t1 + t2 - 1) / t2;
    uint32_t data = rsvd + nf * fsz;
    uint32_t ncl = (nsect - data) / spc_;
    if (ncl < 65525) return -1;
    uint8_t *z = kmalloc(65536);
    if (!z) return -1;
    memset(z, 0, 65536);
    /* служебната област и двете FAT таблици = нули */
    uint32_t total = data, done = 0;
    while (done < total) {
        uint32_t n = total - done > 128 ? 128 : total - done;
        if (vwrite(lba + done, n, z)) { kfree(z); return -1; }
        done += n;
        if (progress && (done & 0x3FFF) < 128) progress((int)((uint64_t)done * 100 / total));
    }
    for (uint32_t s2 = 0; s2 < spc_; s2++) vwrite(lba + data + s2, 1, z);   /* коренната папка */
    /* boot сектор */
    uint8_t *b = z;
    memset(b, 0, 512);
    b[0] = 0xEB; b[1] = 0x58; b[2] = 0x90; memcpy(b + 3, "ZENYS   ", 8);
    wr16(b + 11, 512); b[13] = spc_; wr16(b + 14, rsvd); b[16] = nf; b[21] = 0xF8;
    wr16(b + 24, 63); wr16(b + 26, 255); wr32(b + 28, lba); wr32(b + 32, nsect);
    wr32(b + 36, fsz); wr32(b + 44, 2); wr16(b + 48, 1); wr16(b + 50, 6);
    b[64] = 0x80; b[66] = 0x29; wr32(b + 67, (uint32_t)(timer_ticks() * 2654435761u) ^ 0x5A454E59);
    memset(b + 71, ' ', 11);
    for (int i = 0; i < 11 && lbl[i]; i++) b[71 + i] = lbl[i];
    memcpy(b + 82, "FAT32   ", 8);
    b[510] = 0x55; b[511] = 0xAA;
    vwrite(lba, 1, b); vwrite(lba + 6, 1, b);
    /* FSInfo */
    memset(b, 0, 512);
    wr32(b, 0x41615252); wr32(b + 484, 0x61417272); wr32(b + 488, ncl - 1); wr32(b + 492, 3);
    wr32(b + 508, 0xAA550000);
    vwrite(lba + 1, 1, b); vwrite(lba + 7, 1, b);
    /* началото на FAT: запазените записи и коренната папка (клъстер 2) */
    memset(b, 0, 512);
    wr32(b, 0x0FFFFFF8); wr32(b + 4, 0x0FFFFFFF); wr32(b + 8, 0x0FFFFFFF);
    vwrite(lba + rsvd, 1, b); vwrite(lba + rsvd + fsz, 1, b);
    /* етикет на диска в коренната папка */
    memset(b, 0, 512);
    memset(b, ' ', 11);
    for (int i = 0; i < 11 && lbl[i]; i++) b[i] = lbl[i];
    b[11] = 0x08;
    vwrite(lba + data, 1, b);
    kfree(z);
    if (progress) progress(100);
    return 0;
}

#undef mounted
#undef fat_dirty
#undef fsinfo_lba
#undef part_lba
#undef fat_lba
#undef data_lba
#undef root_cluster
#undef spc
#undef fat_size
#undef nfats
#undef nclusters
#undef free_clusters
#undef label
#undef fatbuf
#undef fatbuf_lba
static void kstrcpy(char *d, const char *s) { while ((*d++ = *s++)) {} }

/* ---- общ достъп: заключване и избор на том по пътя ---- */
static volatile int fs_lockv;
static void fs_lock(void) { while (__sync_lock_test_and_set(&fs_lockv, 1)) sched_yield(); }
static void fs_unlock(void) { __sync_lock_release(&fs_lockv); }

/* флашката е монтирана, докато е свързана */
static void usb_sync(void) {
    V = &vols[1];
    if (usb.storage && !V->mounted && !V->dev_tried) { V->dev_tried = 1; x_mount(); }
    if (!usb.storage) { V->mounted = 0; V->dev_tried = 0; }
    V = &vols[0];
}

/* "/USB/..." -> том 1 и останалата част от пътя */
static const char *pick(const char *path) {
    usb_sync();
    if (path[0] == '/' && (path[1] == 'U' || path[1] == 'u') && (path[2] == 'S' || path[2] == 's') &&
        (path[3] == 'B' || path[3] == 'b') && (path[4] == 0 || path[4] == '/')) {
        V = &vols[1];
        return path[4] ? path + 4 : "/";
    }
    V = &vols[0];
    return path;
}
static int is_usb_root(const char *p) { return pick(p) != p && V == &vols[1] && p[4] == 0 ? (V = &vols[0], 1) : 0; }

int fat_mount(void) { fs_lock(); V = &vols[0]; int r = x_mount(); fs_unlock(); return r; }
int fat_mounted(void) { return vols[0].mounted; }
const char *fat_label(void) { return vols[0].label; }
uint64_t fat_free_bytes(void) { return vols[0].free_clusters * vols[0].spc * 512; }
int fat_usb_mounted(void) { fs_lock(); usb_sync(); int r = vols[1].mounted; fs_unlock(); return r; }
const char *fat_usb_label(void) { return vols[1].label; }
uint64_t fat_usb_free_bytes(void) { return vols[1].free_clusters * vols[1].spc * 512; }
uint64_t fat_usb_total_bytes(void) { return (uint64_t)vols[1].nclusters * vols[1].spc * 512; }

int fat_stat(const char *path, struct fat_entry *e) {
    fs_lock();
    const char *p = pick(path);
    int r = x_stat(p, e);
    if (!r) { e->vol = V - vols; if (V == &vols[1] && !kstrcmp(p, "/")) kstrcpy(e->name, "USB"); }
    fs_unlock();
    return r;
}

int fat_list(const char *path, struct fat_entry *out, int max) {
    fs_lock();
    const char *p = pick(path);
    int vol = V - vols;
    int n = x_list(p, out, max);
    if (vol == 0 && n < 0 && !vols[0].mounted && !kstrcmp(p, "/") && vols[1].mounted) n = 0;
    for (int i = 0; i < n; i++) out[i].vol = vol;
    /* в корена на диска се вижда и флашката */
    if (vol == 0 && n >= 0 && !kstrcmp(p, "/") && vols[1].mounted) {
        int at = n < max ? n : max - 1;
        if (at >= 0) {
            for (int i = at; i > 0; i--) out[i] = out[i - 1];
            memset(&out[0], 0, sizeof(out[0]));
            kstrcpy(out[0].name, "USB"); out[0].is_dir = 1; out[0].vol = 1; out[0].cluster = vols[1].root_cluster;
            if (n < max) n++;
        }
    }
    fs_unlock();
    return n;
}

int fat_read(const struct fat_entry *e, void *buf, uint32_t max) {
    fs_lock();
    usb_sync();
    V = &vols[e->vol ? 1 : 0];
    int r = V->mounted ? x_read(e, buf, max) : -1;
    V = &vols[0];
    fs_unlock();
    return r;
}

#define WRAP(call) do { fs_lock(); const char *p = pick(path); (void)p; int r = (call); V = &vols[0]; fs_unlock(); return r; } while (0)
int fat_write(const char *path, const void *data, uint32_t len) { WRAP(x_write(p, data, len)); }
int fat_create(const char *path, int is_dir) { WRAP(x_create(p, is_dir)); }
int fat_delete(const char *path) { fs_lock(); if (is_usb_root(path)) { fs_unlock(); return -1; } fs_unlock(); WRAP(x_delete(p)); }
int fat_rename(const char *path, const char *newname) { fs_lock(); if (is_usb_root(path)) { fs_unlock(); return -1; } fs_unlock(); WRAP(x_rename(p, newname)); }
int fat_format(uint32_t lba, uint32_t nsect, const char *lbl, void (*progress)(int pct)) {
    fs_lock(); V = &vols[0]; int r = x_format(lba, nsect, lbl, progress); fs_unlock(); return r;
}
