/* Потребителят: име и (по желание) парола, записани в /zenys.cfg.
 * Паролата не се пази като текст: само сол и SHA-256, повторен 20000 пъти. */
#include "kernel.h"
#include "fs.h"
#include "crypto.h"
#include "user.h"

#define CFG "/zenys.cfg"
struct user_cfg user;

static void hexs(char *o, const uint8_t *b, int n) { static const char h[] = "0123456789abcdef"; for (int i = 0; i < n; i++) { o[2 * i] = h[b[i] >> 4]; o[2 * i + 1] = h[b[i] & 15]; } o[2 * n] = 0; }
static int unhexs(const char *s, uint8_t *b, int n) {
    for (int i = 0; i < 2 * n; i++) {
        char c = s[i]; int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) return -1;
        if (i & 1) b[i / 2] |= v; else b[i / 2] = v << 4;
    }
    return 0;
}
static void derive(const uint8_t salt[16], const char *pw, uint8_t out[32]) {
    struct sha256 c;
    sha256_init(&c); sha256_update(&c, salt, 16); sha256_update(&c, pw, kstrlen(pw)); sha256_final(&c, out);
    for (int i = 0; i < 20000; i++) { sha256_init(&c); sha256_update(&c, out, 32); sha256_update(&c, salt, 16); sha256_final(&c, out); }
}

void user_load(void) {
    memset(&user, 0, sizeof(user));
    memcpy(user.name, "Потребител", sizeof("Потребител"));
    struct fat_entry e;
    char buf[512];
    if (fat_stat(CFG, &e) || e.is_dir) return;
    int n = fat_read(&e, buf, sizeof(buf) - 1);
    if (n <= 0) return;
    buf[n] = 0;
    for (char *l = buf; *l;) {
        char *end = l; while (*end && *end != '\n') end++;
        char save = *end; *end = 0;
        if (end > l && end[-1] == '\r') end[-1] = 0;
        if (!kstrncmp(l, "name=", 5) && l[5]) { int k = kstrlen(l + 5); if (k > 60) k = 60; memcpy(user.name, l + 5, k); user.name[k] = 0; }
        if (!kstrncmp(l, "salt=", 5)) unhexs(l + 5, user.salt, 16);
        if (!kstrncmp(l, "password=", 9) && !unhexs(l + 9, user.hash, 32)) user.has_pw = 1;
        *end = save; l = *end ? end + 1 : end;
    }
}

int user_save(void) {
    char buf[300], s[40], h[70];
    hexs(s, user.salt, 16); hexs(h, user.hash, 32);
    if (user.has_pw) ksprintf(buf, "name=%s\nsalt=%s\npassword=%s\n", user.name, s, h);
    else ksprintf(buf, "name=%s\n", user.name);
    if (fat_stat(CFG, &(struct fat_entry){0}) && fat_create(CFG, 0)) return -1;
    return fat_write(CFG, buf, kstrlen(buf)) < 0 ? -1 : 0;
}

int user_check(const char *pw) {
    if (!user.has_pw) return 1;
    uint8_t h[32];
    derive(user.salt, pw, h);
    return !ct_memcmp(h, user.hash, 32);
}

int user_set_password(const char *pw) {
    if (!pw || !*pw) { user.has_pw = 0; return user_save(); }
    rng_bytes(user.salt, 16);
    derive(user.salt, pw, user.hash);
    user.has_pw = 1;
    return user_save();
}

int user_set_name(const char *name) {
    int k = kstrlen(name);
    if (!k || k > 60) return -1;
    memcpy(user.name, name, k + 1);
    return user_save();
}
