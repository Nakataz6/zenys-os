/* Криптография: SHA-256, SHA-384/512, HMAC, HKDF, AES-128-GCM, X25519, случайни числа */
#include "crypto.h"
#include "crypto_tables.h"

int ct_memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = a, *y = b; uint8_t d = 0;
    for (size_t i = 0; i < n; i++) d |= x[i] ^ y[i];
    return d;
}

/* ---------------- SHA-256 ---------------- */
#define ROR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha256_block(struct sha256 *c, const uint8_t *p) {
    uint32_t w[64], a, b, d, e, f, g, h, cc;
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROR32(w[i - 15], 7) ^ ROR32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR32(w[i - 2], 17) ^ ROR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3]; e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + (ROR32(e, 6) ^ ROR32(e, 11) ^ ROR32(e, 25)) + ((e & f) ^ (~e & g)) + K256[i] + w[i];
        uint32_t t2 = (ROR32(a, 2) ^ ROR32(a, 13) ^ ROR32(a, 22)) + ((a & b) ^ (a & cc) ^ (b & cc));
        h = g; g = f; f = e; e = d + t1; d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}
void sha256_init(struct sha256 *c) { memcpy(c->h, H256, 32); c->len = 0; }
void sha256_update(struct sha256 *c, const void *data, size_t n) {
    const uint8_t *p = data;
    while (n) {
        size_t used = c->len % 64, k = 64 - used < n ? 64 - used : n;
        memcpy(c->buf + used, p, k);
        c->len += k; p += k; n -= k;
        if (c->len % 64 == 0) sha256_block(c, c->buf);
    }
}
void sha256_final(struct sha256 *c, uint8_t out[32]) {
    uint64_t bits = c->len * 8;
    uint8_t pad = 0x80, z = 0, l[8];
    sha256_update(c, &pad, 1);
    while (c->len % 64 != 56) sha256_update(c, &z, 1);
    for (int i = 0; i < 8; i++) l[i] = bits >> (56 - 8 * i);
    sha256_update(c, l, 8);
    for (int i = 0; i < 8; i++) { out[4 * i] = c->h[i] >> 24; out[4 * i + 1] = c->h[i] >> 16; out[4 * i + 2] = c->h[i] >> 8; out[4 * i + 3] = c->h[i]; }
}
void sha256(const void *data, size_t n, uint8_t out[32]) { struct sha256 c; sha256_init(&c); sha256_update(&c, data, n); sha256_final(&c, out); }

/* ---------------- SHA-512 / SHA-384 ---------------- */
#define ROR64(x, n) (((x) >> (n)) | ((x) << (64 - (n))))
static void sha512_block(struct sha512 *c, const uint8_t *p) {
    uint64_t w[80], v[8];
    for (int i = 0; i < 16; i++) { w[i] = 0; for (int j = 0; j < 8; j++) w[i] = w[i] << 8 | p[8 * i + j]; }
    for (int i = 16; i < 80; i++) {
        uint64_t s0 = ROR64(w[i - 15], 1) ^ ROR64(w[i - 15], 8) ^ (w[i - 15] >> 7);
        uint64_t s1 = ROR64(w[i - 2], 19) ^ ROR64(w[i - 2], 61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    memcpy(v, c->h, 64);
    for (int i = 0; i < 80; i++) {
        uint64_t t1 = v[7] + (ROR64(v[4], 14) ^ ROR64(v[4], 18) ^ ROR64(v[4], 41)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K512[i] + w[i];
        uint64_t t2 = (ROR64(v[0], 28) ^ ROR64(v[0], 34) ^ ROR64(v[0], 39)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + t1; v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) c->h[i] += v[i];
}
void sha512_init(struct sha512 *c) { memcpy(c->h, H512, 64); c->len = 0; c->outlen = 64; }
void sha384_init(struct sha512 *c) { memcpy(c->h, H384, 64); c->len = 0; c->outlen = 48; }
void sha512_update(struct sha512 *c, const void *data, size_t n) {
    const uint8_t *p = data;
    while (n) {
        size_t used = c->len % 128, k = 128 - used < n ? 128 - used : n;
        memcpy(c->buf + used, p, k);
        c->len += k; p += k; n -= k;
        if (c->len % 128 == 0) sha512_block(c, c->buf);
    }
}
void sha512_final(struct sha512 *c, uint8_t *out) {
    uint64_t bits = c->len * 8;
    uint8_t pad = 0x80, z = 0, l[16] = { 0 };
    sha512_update(c, &pad, 1);
    while (c->len % 128 != 112) sha512_update(c, &z, 1);
    for (int i = 0; i < 8; i++) l[8 + i] = bits >> (56 - 8 * i);
    sha512_update(c, l, 16);
    for (int i = 0; i < c->outlen; i++) out[i] = c->h[i / 8] >> (56 - 8 * (i % 8));
}
void sha384(const void *d, size_t n, uint8_t out[48]) { struct sha512 c; sha384_init(&c); sha512_update(&c, d, n); sha512_final(&c, out); }
void sha512(const void *d, size_t n, uint8_t out[64]) { struct sha512 c; sha512_init(&c); sha512_update(&c, d, n); sha512_final(&c, out); }

/* ---------------- HMAC / HKDF ---------------- */
void hmac_sha256(const uint8_t *key, size_t klen, const void *data, size_t n, uint8_t out[32]) {
    uint8_t k[64] = { 0 }, pad[64], ih[32];
    if (klen > 64) sha256(key, klen, k); else memcpy(k, key, klen);
    struct sha256 c;
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x36;
    sha256_init(&c); sha256_update(&c, pad, 64); sha256_update(&c, data, n); sha256_final(&c, ih);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x5c;
    sha256_init(&c); sha256_update(&c, pad, 64); sha256_update(&c, ih, 32); sha256_final(&c, out);
}
void hkdf_extract(const uint8_t *salt, size_t slen, const uint8_t *ikm, size_t ilen, uint8_t out[32]) {
    uint8_t zero[32] = { 0 };
    if (!salt) { salt = zero; slen = 32; }
    hmac_sha256(salt, slen, ikm, ilen, out);
}
void hkdf_expand_label(const uint8_t secret[32], const char *label, const uint8_t *ctx, size_t clen, uint8_t *out, size_t olen) {
    uint8_t info[300], t[32 + 300 + 1], prev[32];
    size_t ll = 0; while (label[ll]) ll++;
    size_t n = 0;
    info[n++] = olen >> 8; info[n++] = olen;
    info[n++] = 6 + ll; memcpy(info + n, "tls13 ", 6); n += 6; memcpy(info + n, label, ll); n += ll;
    info[n++] = clen; memcpy(info + n, ctx, clen); n += clen;
    size_t done = 0, plen = 0;
    for (uint8_t i = 1; done < olen; i++) {
        memcpy(t, prev, plen); memcpy(t + plen, info, n); t[plen + n] = i;
        hmac_sha256(secret, 32, t, plen + n + 1, prev);
        plen = 32;
        size_t k = olen - done < 32 ? olen - done : 32;
        memcpy(out + done, prev, k); done += k;
    }
}

/* ---------------- AES-128 ---------------- */
static uint8_t sbox[256];
static void aes_tables(void) {
    if (sbox[0]) return;
    uint8_t p = 1, q = 1;
    do {
        p = p ^ (uint8_t)(p << 1) ^ (p & 0x80 ? 0x1B : 0);     /* умножение по 3 */
        q ^= q << 1; q ^= q << 2; q ^= q << 4;                 /* деление на 3 */
        if (q & 0x80) q ^= 0x09;
        uint8_t x = q ^ (uint8_t)(q << 1 | q >> 7) ^ (uint8_t)(q << 2 | q >> 6) ^ (uint8_t)(q << 3 | q >> 5) ^ (uint8_t)(q << 4 | q >> 4);
        sbox[p] = x ^ 0x63;
    } while (p != 1);
    sbox[0] = 0x63;
}
void aes128_init(struct aes128 *a, const uint8_t key[16]) {
    aes_tables();
    uint8_t rc = 1;
    for (int i = 0; i < 4; i++) a->rk[i] = (uint32_t)key[4 * i] << 24 | key[4 * i + 1] << 16 | key[4 * i + 2] << 8 | key[4 * i + 3];
    for (int i = 4; i < 44; i++) {
        uint32_t t = a->rk[i - 1];
        if (i % 4 == 0) {
            t = (uint32_t)sbox[(t >> 16) & 255] << 24 | (uint32_t)sbox[(t >> 8) & 255] << 16 | (uint32_t)sbox[t & 255] << 8 | sbox[t >> 24];
            t ^= (uint32_t)rc << 24;
            rc = (uint8_t)(rc << 1) ^ (rc & 0x80 ? 0x1B : 0);
        }
        a->rk[i] = a->rk[i - 4] ^ t;
    }
}
static uint8_t xt(uint8_t x) { return (uint8_t)(x << 1) ^ (x & 0x80 ? 0x1B : 0); }
void aes128_block(const struct aes128 *a, const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16], t[16];
    for (int i = 0; i < 16; i++) s[i] = in[i] ^ (uint8_t)(a->rk[i / 4] >> (24 - 8 * (i % 4)));
    for (int r = 1; r <= 10; r++) {
        for (int i = 0; i < 16; i++) t[i] = sbox[s[(i + 4 * (i % 4)) % 16]];   /* SubBytes + ShiftRows */
        if (r < 10)
            for (int c = 0; c < 4; c++) {                                       /* MixColumns */
                uint8_t *m = t + 4 * c, a0 = m[0], a1 = m[1], a2 = m[2], a3 = m[3], x = a0 ^ a1 ^ a2 ^ a3;
                m[0] ^= x ^ xt(a0 ^ a1); m[1] ^= x ^ xt(a1 ^ a2); m[2] ^= x ^ xt(a2 ^ a3); m[3] ^= x ^ xt(a3 ^ a0);
            }
        for (int i = 0; i < 16; i++) s[i] = t[i] ^ (uint8_t)(a->rk[4 * r + i / 4] >> (24 - 8 * (i % 4)));
    }
    memcpy(out, s, 16);
}

/* ---------------- GCM ---------------- */
static uint64_t be64(const uint8_t *p) { uint64_t v = 0; for (int i = 0; i < 8; i++) v = v << 8 | p[i]; return v; }
static void put64(uint8_t *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = v >> (56 - 8 * i); }
static void gf_mul(const struct gcm *g, uint64_t *xh, uint64_t *xl) {
    uint64_t zh = 0, zl = 0, vh = g->hh, vl = g->hl, x[2] = { *xh, *xl };
    for (int i = 0; i < 128; i++) {
        uint64_t bit = (x[i / 64] >> (63 - i % 64)) & 1, m = -bit;
        zh ^= vh & m; zl ^= vl & m;
        uint64_t lsb = vl & 1;
        vl = (vl >> 1) | (vh << 63); vh >>= 1;
        vh ^= 0xE100000000000000ULL & -lsb;
    }
    *xh = zh; *xl = zl;
}
static void ghash(const struct gcm *g, uint64_t *yh, uint64_t *yl, const uint8_t *d, size_t n) {
    while (n) {
        uint8_t b[16] = { 0 };
        size_t k = n < 16 ? n : 16;
        memcpy(b, d, k);
        *yh ^= be64(b); *yl ^= be64(b + 8);
        gf_mul(g, yh, yl);
        d += k; n -= k;
    }
}
void gcm_init(struct gcm *g, const uint8_t key[16]) {
    uint8_t z[16] = { 0 }, h[16];
    aes128_init(&g->aes, key);
    aes128_block(&g->aes, z, h);
    g->hh = be64(h); g->hl = be64(h + 8);
}
static void gcm_ctr(const struct gcm *g, const uint8_t iv[12], const uint8_t *in, size_t n, uint8_t *out) {
    uint8_t ctr[16], ks[16];
    memcpy(ctr, iv, 12);
    uint32_t c = 2;
    for (size_t o = 0; o < n; o += 16, c++) {
        ctr[12] = c >> 24; ctr[13] = c >> 16; ctr[14] = c >> 8; ctr[15] = c;
        aes128_block(&g->aes, ctr, ks);
        size_t k = n - o < 16 ? n - o : 16;
        for (size_t i = 0; i < k; i++) out[o + i] = in[o + i] ^ ks[i];
    }
}
static void gcm_tag(const struct gcm *g, const uint8_t iv[12], const uint8_t *aad, size_t alen, const uint8_t *c, size_t n, uint8_t tag[16]) {
    uint64_t yh = 0, yl = 0;
    ghash(g, &yh, &yl, aad, alen);
    ghash(g, &yh, &yl, c, n);
    uint8_t l[16];
    put64(l, (uint64_t)alen * 8); put64(l + 8, (uint64_t)n * 8);
    ghash(g, &yh, &yl, l, 16);
    uint8_t j0[16], ek[16];
    memcpy(j0, iv, 12); j0[12] = j0[13] = j0[14] = 0; j0[15] = 1;
    aes128_block(&g->aes, j0, ek);
    put64(tag, yh); put64(tag + 8, yl);
    for (int i = 0; i < 16; i++) tag[i] ^= ek[i];
}
void gcm_seal(const struct gcm *g, const uint8_t iv[12], const uint8_t *aad, size_t alen,
              const uint8_t *in, size_t n, uint8_t *out, uint8_t tag[16]) {
    gcm_ctr(g, iv, in, n, out);
    gcm_tag(g, iv, aad, alen, out, n, tag);
}
int gcm_open(const struct gcm *g, const uint8_t iv[12], const uint8_t *aad, size_t alen,
             const uint8_t *in, size_t n, uint8_t *out, const uint8_t tag[16]) {
    uint8_t t[16];
    gcm_tag(g, iv, aad, alen, in, n, t);
    if (ct_memcmp(t, tag, 16)) return -1;
    gcm_ctr(g, iv, in, n, out);
    return 0;
}

/* ---------------- X25519 (по TweetNaCl) ---------------- */
typedef int64_t gf[16];
static void car25519(gf o) {
    for (int i = 0; i < 16; i++) {
        o[i] += 1LL << 16;
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c * 65536;
    }
}
static void sel25519(gf p, gf q, int b) {
    int64_t c = ~((int64_t)b - 1);
    for (int i = 0; i < 16; i++) { int64_t t = c & (p[i] ^ q[i]); p[i] ^= t; q[i] ^= t; }
}
static void pack25519(uint8_t *o, const gf n) {
    gf m, t;
    for (int i = 0; i < 16; i++) t[i] = n[i];
    car25519(t); car25519(t); car25519(t);
    for (int j = 0; j < 2; j++) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; i++) { m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1); m[i - 1] &= 0xffff; }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int b = (m[15] >> 16) & 1;
        m[14] &= 0xffff;
        sel25519(t, m, 1 - b);
    }
    for (int i = 0; i < 16; i++) { o[2 * i] = t[i] & 0xff; o[2 * i + 1] = t[i] >> 8; }
}
static void unpack25519(gf o, const uint8_t *n) {
    for (int i = 0; i < 16; i++) o[i] = n[2 * i] + ((int64_t)n[2 * i + 1] << 8);
    o[15] &= 0x7fff;
}
static void fA(gf o, const gf a, const gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] + b[i]; }
static void fZ(gf o, const gf a, const gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] - b[i]; }
static void fM(gf o, const gf a, const gf b) {
    int64_t t[31] = { 0 };
    for (int i = 0; i < 16; i++) for (int j = 0; j < 16; j++) t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; i++) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; i++) o[i] = t[i];
    car25519(o); car25519(o);
}
static void fS(gf o, const gf a) { fM(o, a, a); }
static void inv25519(gf o, const gf in) {
    gf c;
    for (int a = 0; a < 16; a++) c[a] = in[a];
    for (int a = 253; a >= 0; a--) { fS(c, c); if (a != 2 && a != 4) fM(c, c, in); }
    for (int a = 0; a < 16; a++) o[a] = c[a];
}
void x25519(uint8_t q[32], const uint8_t n[32], const uint8_t p[32]) {
    static const gf k121665 = { 0xDB41, 1 };
    uint8_t z[32];
    int64_t x[80];
    gf a, b, c, d, e, f;
    for (int i = 0; i < 31; i++) z[i] = n[i];
    z[31] = (n[31] & 127) | 64; z[0] &= 248;
    unpack25519(x, p);
    for (int i = 0; i < 16; i++) { b[i] = x[i]; d[i] = a[i] = c[i] = 0; }
    a[0] = d[0] = 1;
    for (int i = 254; i >= 0; --i) {
        int r = (z[i >> 3] >> (i & 7)) & 1;
        sel25519(a, b, r); sel25519(c, d, r);
        fA(e, a, c); fZ(a, a, c); fA(c, b, d); fZ(b, b, d);
        fS(d, e); fS(f, a); fM(a, c, a); fM(c, b, e);
        fA(e, a, c); fZ(a, a, c); fS(b, a); fZ(c, d, f);
        fM(a, c, k121665); fA(a, a, d); fM(c, c, a); fM(a, d, f); fM(d, b, x); fS(b, e);
        sel25519(a, b, r); sel25519(c, d, r);
    }
    for (int i = 0; i < 16; i++) { x[i + 16] = a[i]; x[i + 32] = c[i]; x[i + 48] = b[i]; x[i + 64] = d[i]; }
    inv25519(x + 32, x + 32);
    fM(x + 16, x + 16, x + 32);
    pack25519(q, x + 16);
}
void x25519_base(uint8_t out[32], const uint8_t scalar[32]) {
    static const uint8_t nine[32] = { 9 };
    x25519(out, scalar, nine);
}

/* ---------------- случайни числа ----------------
 * Събираме ентропия в SHA-256 „басейн“ (RDRAND, ако процесорът го има, броячът на
 * тактовете при събития, часовник); всеки изход минава отново през SHA-256. */
static uint8_t pool[32];
static uint64_t rng_ctr;
static uint64_t tsc(void) { uint32_t lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); return (uint64_t)hi << 32 | lo; }
void rng_seed(const void *data, size_t n) {
    struct sha256 c;
    uint64_t t = tsc();
    sha256_init(&c); sha256_update(&c, pool, 32); sha256_update(&c, &t, 8); sha256_update(&c, data, n); sha256_final(&c, pool);
}
void rng_bytes(void *out, size_t n) {
    uint8_t *o = out, blk[32];
    while (n) {
        struct sha256 c;
        uint64_t t = tsc(), k = rng_ctr++;
        sha256_init(&c); sha256_update(&c, pool, 32); sha256_update(&c, &k, 8); sha256_update(&c, &t, 8); sha256_final(&c, blk);
        size_t m = n < 32 ? n : 32;
        memcpy(o, blk, m); o += m; n -= m;
    }
    rng_seed("next", 4);                                       /* изходът не разкрива басейна */
}
