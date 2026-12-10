/* FAT32: четене на директории и файлове (с дълги имена, вкл. кирилица) и презаписване на файлове */
#include "kernel.h"
#include "fs.h"

static int mounted;
static uint32_t part_lba, fat_lba, data_lba, root_cluster, spc, fat_size, nfats, nclusters;
static uint64_t free_clusters;
static char label[12];
static uint8_t sec[512];
static uint8_t fatbuf[512];
static uint32_t fatbuf_lba = 0xFFFFFFFF;

#define EOC 0x0FFFFFF8

int fat_mounted(void) { return mounted; }
const char *fat_label(void) { return label; }
uint64_t fat_free_bytes(void) { return free_clusters * spc * 512; }

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void wr16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
static uint32_t clus_lba(uint32_t c) { return data_lba + (c - 2) * spc; }

static int is_fat32(const uint8_t *b) {
    return b[510] == 0x55 && b[511] == 0xAA && !kstrncmp((const char *)b + 82, "FAT32", 5) && rd16(b + 11) == 512;
}

static uint32_t fat_get(uint32_t c) {
    uint32_t lba = fat_lba + c * 4 / 512;
    if (lba != fatbuf_lba) { if (disk_read(lba, 1, fatbuf)) return EOC; fatbuf_lba = lba; }
    return rd32(fatbuf + (c * 4) % 512) & 0x0FFFFFFF;
}

static void fat_set(uint32_t c, uint32_t v) {
    uint32_t lba = fat_lba + c * 4 / 512;
    if (lba != fatbuf_lba) { disk_read(lba, 1, fatbuf); fatbuf_lba = lba; }
    uint8_t *p = fatbuf + (c * 4) % 512;
    uint32_t old = rd32(p);
    wr32(p, (old & 0xF0000000) | (v & 0x0FFFFFFF));
    for (uint32_t k = 0; k < nfats; k++) disk_write(lba + k * fat_size, 1, fatbuf);   /* всички копия на FAT */
    if ((old & 0x0FFFFFFF) == 0 && v) free_clusters--;
    if ((old & 0x0FFFFFFF) && !v) free_clusters++;
}

int fat_mount(void) {
    if (!disk.present || disk_read(0, 1, sec)) return 0;
    part_lba = 0;
    if (!is_fat32(sec)) {                       /* таблица на дяловете (MBR) */
        if (sec[510] != 0x55 || sec[511] != 0xAA) return 0;
        for (int i = 0; i < 4; i++) {
            uint8_t *e = sec + 446 + i * 16;
            if (e[4] == 0x0B || e[4] == 0x0C) { part_lba = rd32(e + 8); break; }
        }
        if (!part_lba || disk_read(part_lba, 1, sec) || !is_fat32(sec)) return 0;
    }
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
            if (disk_read(lba, 1, buf)) return;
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

int fat_stat(const char *path, struct fat_entry *e) {
    if (!mounted) return -1;
    struct fat_entry cur = { "/", root_cluster, 0, 1, 0, 0 };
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

int fat_list(const char *path, struct fat_entry *out, int max) {
    struct fat_entry d;
    if (fat_stat(path, &d) || !d.is_dir) return -1;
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

int fat_read(const struct fat_entry *e, void *buf, uint32_t max) {
    uint32_t left = e->size < max ? e->size : max, done = 0;
    uint8_t *out = buf;
    for (uint32_t c = e->cluster; left && c >= 2 && c < EOC; c = fat_get(c))
        for (uint32_t s = 0; s < spc && left; s++) {
            if (left >= 512) { if (disk_read(clus_lba(c) + s, 1, out + done)) return done; done += 512; left -= 512; }
            else { if (disk_read(clus_lba(c) + s, 1, sec)) return done; memcpy(out + done, sec, left); done += left; left = 0; }
        }
    return done;
}

/* Презаписва съдържанието на съществуващ файл */
int fat_write(const char *path, const void *data, uint32_t len) {
    struct fat_entry e;
    if (fat_stat(path, &e) || e.is_dir) return -1;
    uint32_t csize = spc * 512, need = (len + csize - 1) / csize;
    if (need > free_clusters + (e.size + csize - 1) / csize) return -1;   /* няма място */
    /* освобождаваме старите клъстери */
    for (uint32_t c = e.cluster; c >= 2 && c < EOC;) { uint32_t n = fat_get(c); fat_set(c, 0); c = n; }
    /* заемаме нови и записваме данните */
    uint32_t first = 0, prev = 0, hint = 2;
    const uint8_t *src = data;
    for (uint32_t k = 0; k < need; k++) {
        while (hint < nclusters + 2 && fat_get(hint) != 0) hint++;
        if (hint >= nclusters + 2) return -1;
        uint32_t c = hint++;
        fat_set(c, 0x0FFFFFFF);
        if (prev) fat_set(prev, c); else first = c;
        prev = c;
        for (uint32_t s = 0; s < spc; s++) {
            uint32_t off = k * csize + s * 512;
            memset(sec, 0, 512);
            if (off < len) memcpy(sec, src + off, len - off < 512 ? len - off : 512);
            disk_write(clus_lba(c) + s, 1, sec);
        }
    }
    /* обновяваме записа в директорията: първи клъстер и размер */
    if (disk_read(e.dirent_lba, 1, sec)) return -1;
    uint8_t *d = sec + e.dirent_off;
    wr16(d + 20, first >> 16);
    wr16(d + 26, first & 0xFFFF);
    wr32(d + 28, len);
    return disk_write(e.dirent_lba, 1, sec) ? -1 : (int)len;
}
