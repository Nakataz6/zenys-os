/* Проверка на подписи: големи числа (Монтгомъри), RSA (PKCS#1 v1.5 и PSS), ECDSA (P-256, P-384).
 * Тук има само публични данни, затова не е нужно постоянно време. */
#include "crypto.h"

#define L 132                                   /* до 4224 бита */
struct mont { int n; uint32_t m[L], r2[L], one[L]; uint32_t n0; };

static int from_be(uint32_t *x, int n, const uint8_t *b, size_t len) {
    while (len && !*b) { b++; len--; }
    if (len > (size_t)n * 4) return -1;
    memset(x, 0, n * 4);
    for (size_t i = 0; i < len; i++) x[i / 4] |= (uint32_t)b[len - 1 - i] << (8 * (i % 4));
    return 0;
}
static void to_be(uint8_t *b, size_t len, const uint32_t *x, int n) {
    for (size_t i = 0; i < len; i++) b[len - 1 - i] = i / 4 < (size_t)n ? x[i / 4] >> (8 * (i % 4)) : 0;
}
static int cmp(const uint32_t *a, const uint32_t *b, int n) {
    for (int i = n - 1; i >= 0; i--) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}
static uint32_t sub(uint32_t *r, const uint32_t *a, const uint32_t *b, int n) {
    uint64_t br = 0;
    for (int i = 0; i < n; i++) { uint64_t t = (uint64_t)a[i] - b[i] - br; r[i] = (uint32_t)t; br = t >> 63; }
    return (uint32_t)br;
}
static uint32_t add(uint32_t *r, const uint32_t *a, const uint32_t *b, int n) {
    uint64_t c = 0;
    for (int i = 0; i < n; i++) { uint64_t t = (uint64_t)a[i] + b[i] + c; r[i] = (uint32_t)t; c = t >> 32; }
    return (uint32_t)c;
}
static int is_zero(const uint32_t *a, int n) { uint32_t z = 0; for (int i = 0; i < n; i++) z |= a[i]; return !z; }

static void mmul(uint32_t *out, const uint32_t *a, const uint32_t *b, const struct mont *M) {
    int n = M->n;
    uint32_t t[L + 2] = { 0 };
    for (int i = 0; i < n; i++) {
        uint64_t c = 0;
        for (int j = 0; j < n; j++) { uint64_t v = (uint64_t)a[j] * b[i] + t[j] + c; t[j] = (uint32_t)v; c = v >> 32; }
        uint64_t v = (uint64_t)t[n] + c; t[n] = (uint32_t)v; t[n + 1] = (uint32_t)(v >> 32);
        uint32_t m = t[0] * M->n0;
        c = ((uint64_t)m * M->m[0] + t[0]) >> 32;
        for (int j = 1; j < n; j++) { v = (uint64_t)m * M->m[j] + t[j] + c; t[j - 1] = (uint32_t)v; c = v >> 32; }
        v = (uint64_t)t[n] + c; t[n - 1] = (uint32_t)v; t[n] = t[n + 1] + (uint32_t)(v >> 32);
    }
    if (t[n] || cmp(t, M->m, n) >= 0) sub(t, t, M->m, n);
    memcpy(out, t, n * 4);
}

static int mont_init(struct mont *M, const uint8_t *mod, size_t len) {
    while (len && !*mod) { mod++; len--; }
    int n = (int)((len + 3) / 4);
    if (!n || n > L - 1 || !(mod[len - 1] & 1)) return -1;    /* модулът трябва да е нечетен */
    M->n = n;
    from_be(M->m, n, mod, len);
    uint32_t x = 1;
    for (int i = 0; i < 5; i++) x *= 2 - M->m[0] * x;
    M->n0 = -x;
    uint32_t r[L] = { 0 };
    r[0] = 1;
    for (int i = 0; i < 64 * n; i++) {                        /* 2^(64n) mod m = R^2 */
        uint32_t c = 0;
        for (int j = 0; j < n; j++) { uint32_t nc = r[j] >> 31; r[j] = r[j] << 1 | c; c = nc; }
        if (c || cmp(r, M->m, n) >= 0) sub(r, r, M->m, n);
    }
    memcpy(M->r2, r, n * 4);
    uint32_t one[L] = { 0 }; one[0] = 1;
    mmul(M->one, M->r2, one, M);                              /* R mod m = 1 в Монтгомъри */
    return 0;
}
/* r = a^e (a и r в Монтгомъри), e е обикновено число big-endian */
static void mpow(uint32_t *r, const uint32_t *a, const uint8_t *e, size_t elen, const struct mont *M) {
    uint32_t acc[L];
    memcpy(acc, M->one, M->n * 4);
    for (size_t i = 0; i < elen; i++)
        for (int b = 7; b >= 0; b--) {
            mmul(acc, acc, acc, M);
            if (e[i] >> b & 1) mmul(acc, acc, a, M);
        }
    memcpy(r, acc, M->n * 4);
}
static void to_m(uint32_t *r, const uint32_t *a, const struct mont *M) { mmul(r, a, M->r2, M); }
static void from_m(uint32_t *r, const uint32_t *a, const struct mont *M) { uint32_t one[L] = { 0 }; one[0] = 1; mmul(r, a, one, M); }

/* ---------------- хешове ---------------- */
int hash_len(int alg) { return alg == HASH_SHA256 ? 32 : alg == HASH_SHA384 ? 48 : alg == HASH_SHA512 ? 64 : 0; }
void hash_data(int alg, const void *d, size_t n, uint8_t *out) {
    if (alg == HASH_SHA256) sha256(d, n, out);
    else if (alg == HASH_SHA384) sha384(d, n, out);
    else sha512(d, n, out);
}

/* ---------------- RSA ---------------- */
static struct mont rsa_m;                                     /* голяма структура: не на стека */
static uint8_t em[L * 4];
static int rsa_public(const uint8_t *n, size_t nlen, const uint8_t *e, size_t elen, const uint8_t *sig, size_t slen, size_t *k) {
    while (nlen && !*n) { n++; nlen--; }
    if (nlen < 128 || mont_init(&rsa_m, n, nlen)) return -1;   /* поне 1024 бита */
    while (slen > nlen && !*sig) { sig++; slen--; }
    if (slen > nlen || elen > 8) return -1;
    uint32_t s[L], x[L];
    if (from_be(s, rsa_m.n, sig, slen) || cmp(s, rsa_m.m, rsa_m.n) >= 0) return -1;
    to_m(x, s, &rsa_m);
    mpow(x, x, e, elen, &rsa_m);
    from_m(s, x, &rsa_m);
    to_be(em, nlen, s, rsa_m.n);
    *k = nlen;
    return 0;
}

int rsa_verify_pkcs1(const uint8_t *n, size_t nlen, const uint8_t *e, size_t elen,
                     int hash, const uint8_t *digest, const uint8_t *sig, size_t slen) {
    static const uint8_t di256[] = { 0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20 };
    static const uint8_t di384[] = { 0x30, 0x41, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x02, 0x05, 0x00, 0x04, 0x30 };
    static const uint8_t di512[] = { 0x30, 0x51, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x03, 0x05, 0x00, 0x04, 0x40 };
    const uint8_t *di = hash == HASH_SHA256 ? di256 : hash == HASH_SHA384 ? di384 : di512;
    size_t k, hl = hash_len(hash), t = 19 + hl;
    if (!hl || rsa_public(n, nlen, e, elen, sig, slen, &k) || k < t + 11) return -1;
    /* очакваме точно 00 01 FF..FF 00 DigestInfo хеш */
    uint8_t d = em[0] | (em[1] ^ 1);
    for (size_t i = 2; i < k - t - 1; i++) d |= em[i] ^ 0xFF;
    d |= em[k - t - 1];
    d |= (uint8_t)ct_memcmp(em + k - t, di, 19) | (uint8_t)ct_memcmp(em + k - hl, digest, hl);
    return d ? -1 : 0;
}

int rsa_verify_pss(const uint8_t *n, size_t nlen, const uint8_t *e, size_t elen,
                   int hash, const uint8_t *digest, const uint8_t *sig, size_t slen) {
    size_t k, hl = hash_len(hash);
    if (!hl || rsa_public(n, nlen, e, elen, sig, slen, &k)) return -1;
    while (nlen && !*n) { n++; nlen--; }
    int top = 7; while (top >= 0 && !(n[0] >> top & 1)) top--;
    size_t modbits = (nlen - 1) * 8 + top + 1, embits = modbits - 1, emlen = (embits + 7) / 8;
    uint8_t *m = em + (k - emlen);
    if (emlen < k && em[0]) return -1;
    if (emlen < 2 * hl + 2 || m[emlen - 1] != 0xBC) return -1;
    size_t dblen = emlen - hl - 1;
    uint8_t *H = m + dblen, db[L * 4];
    int unused = 8 * emlen - embits;
    if (m[0] >> (8 - unused)) return -1;
    for (size_t o = 0, ctr = 0; o < dblen; ctr++) {               /* MGF1 */
        uint8_t seed[64 + 4], mask[64];
        memcpy(seed, H, hl); seed[hl] = ctr >> 24; seed[hl + 1] = ctr >> 16; seed[hl + 2] = ctr >> 8; seed[hl + 3] = ctr;
        hash_data(hash, seed, hl + 4, mask);
        for (size_t i = 0; i < hl && o < dblen; i++, o++) db[o] = m[o] ^ mask[i];
    }
    db[0] &= 0xFF >> unused;
    size_t ps = emlen - 2 * hl - 2;
    for (size_t i = 0; i < ps; i++) if (db[i]) return -1;
    if (db[ps] != 1) return -1;
    uint8_t mp[8 + 64 + 64], h2[64];
    memset(mp, 0, 8); memcpy(mp + 8, digest, hl); memcpy(mp + 8 + hl, db + ps + 1, hl);
    hash_data(hash, mp, 8 + 2 * hl, h2);
    return ct_memcmp(h2, H, hl) ? -1 : 0;
}

/* ---------------- ECDSA ---------------- */
struct curve { int bytes; const char *p, *n, *gx, *gy, *b; };
static const struct curve curves[] = {
    { 0 },
    { 32, "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff",
          "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551",
          "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296",
          "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5",
          "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b" },
    { 48, "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000ffffffff",
          "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973",
          "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7",
          "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f",
          "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef" },
};
static void unhex(const char *s, uint8_t *o, int n) {
    for (int i = 0; i < n; i++) {
        int v = 0;
        for (int j = 0; j < 2; j++) { char c = s[2 * i + j]; v = v * 16 + (c <= '9' ? c - '0' : c - 'a' + 10); }
        o[i] = v;
    }
}

#define F 12                                    /* лимбове за до 384 бита */
static struct mont fp, fn;
static int fl;
struct pt { uint32_t x[F], y[F], z[F]; };       /* Якобиеви координати, Монтгомъри; z = 0 е безкрайност */

static void fadd(uint32_t *r, const uint32_t *a, const uint32_t *b) { if (add(r, a, b, fl) || cmp(r, fp.m, fl) >= 0) sub(r, r, fp.m, fl); }
static void fsub(uint32_t *r, const uint32_t *a, const uint32_t *b) { if (sub(r, a, b, fl)) add(r, r, fp.m, fl); }
static void fmul(uint32_t *r, const uint32_t *a, const uint32_t *b) { mmul(r, a, b, &fp); }

static void pdbl(struct pt *r, const struct pt *p) {
    if (is_zero(p->z, fl)) { *r = *p; return; }
    uint32_t d[F], g[F], be[F], al[F], t[F], t2[F], x3[F], y3[F], z3[F];
    fmul(d, p->z, p->z);                       /* delta = Z^2 */
    fmul(g, p->y, p->y);                       /* gamma = Y^2 */
    fmul(be, p->x, g);                         /* beta = X*gamma */
    fsub(t, p->x, d); fadd(t2, p->x, d); fmul(al, t, t2);
    fadd(t, al, al); fadd(al, t, al);          /* alpha = 3(X-delta)(X+delta) */
    fmul(x3, al, al);
    fadd(t, be, be); fadd(t, t, t); fadd(t2, t, t);   /* t = 4beta, t2 = 8beta */
    fsub(x3, x3, t2);
    fadd(z3, p->y, p->z); fmul(z3, z3, z3); fsub(z3, z3, g); fsub(z3, z3, d);
    fsub(t, t, x3); fmul(y3, al, t);
    fmul(g, g, g); fadd(g, g, g); fadd(g, g, g); fadd(g, g, g);   /* 8 gamma^2 */
    fsub(y3, y3, g);
    memcpy(r->x, x3, fl * 4); memcpy(r->y, y3, fl * 4); memcpy(r->z, z3, fl * 4);
}
static void padd(struct pt *r, const struct pt *p, const struct pt *q) {
    if (is_zero(p->z, fl)) { *r = *q; return; }
    if (is_zero(q->z, fl)) { *r = *p; return; }
    uint32_t z1[F], z2[F], u1[F], u2[F], s1[F], s2[F], h[F], i[F], j[F], rr[F], v[F], t[F], x3[F], y3[F], z3[F];
    fmul(z1, p->z, p->z); fmul(z2, q->z, q->z);
    fmul(u1, p->x, z2); fmul(u2, q->x, z1);
    fmul(s1, p->y, q->z); fmul(s1, s1, z2);
    fmul(s2, q->y, p->z); fmul(s2, s2, z1);
    fsub(h, u2, u1); fsub(rr, s2, s1);
    if (is_zero(h, fl)) {
        if (is_zero(rr, fl)) { pdbl(r, p); return; }
        memset(r, 0, sizeof(*r)); return;      /* P + (-P) = безкрайност */
    }
    fadd(i, h, h); fmul(i, i, i);
    fmul(j, h, i);
    fadd(rr, rr, rr);
    fmul(v, u1, i);
    fmul(x3, rr, rr); fsub(x3, x3, j); fsub(x3, x3, v); fsub(x3, x3, v);
    fsub(t, v, x3); fmul(y3, rr, t); fmul(t, s1, j); fadd(t, t, t); fsub(y3, y3, t);
    fadd(z3, p->z, q->z); fmul(z3, z3, z3); fsub(z3, z3, z1); fsub(z3, z3, z2); fmul(z3, z3, h);
    memcpy(r->x, x3, fl * 4); memcpy(r->y, y3, fl * 4); memcpy(r->z, z3, fl * 4);
}

static int der_int(const uint8_t **p, const uint8_t *end, const uint8_t **v, size_t *len) {
    if (end - *p < 2 || (*p)[0] != 0x02) return -1;
    size_t l = (*p)[1]; *p += 2;
    if (l & 0x80 || (size_t)(end - *p) < l || !l) return -1;
    *v = *p; *len = l; *p += l;
    return 0;
}

int ecdsa_verify(int curve, const uint8_t *pub, size_t publen, const uint8_t *digest, size_t dlen,
                 const uint8_t *sig, size_t slen) {
    if (curve != CURVE_P256 && curve != CURVE_P384) return -1;
    const struct curve *c = &curves[curve];
    int nb = c->bytes;
    if (publen != (size_t)(1 + 2 * nb) || pub[0] != 4) return -1;
    /* подпис: SEQUENCE { INTEGER r, INTEGER s } */
    const uint8_t *p = sig, *end = sig + slen, *rv, *sv;
    size_t rl, sl;
    if (slen < 8 || p[0] != 0x30) return -1;
    if (p[1] == 0x81) p += 3; else if (p[1] < 0x80) p += 2; else return -1;
    if (der_int(&p, end, &rv, &rl) || der_int(&p, end, &sv, &sl)) return -1;
    uint8_t buf[64] = { 0 };
    unhex(c->p, buf, nb); mont_init(&fp, buf, nb);
    unhex(c->n, buf, nb); mont_init(&fn, buf, nb);
    fl = fp.n;
    uint32_t r[F], s[F], e[F], w[F], u1[F], u2[F], t[F];
    if (from_be(r, fl, rv, rl) || from_be(s, fl, sv, sl)) return -1;
    if (is_zero(r, fl) || is_zero(s, fl) || cmp(r, fn.m, fl) >= 0 || cmp(s, fn.m, fl) >= 0) return -1;
    from_be(e, fl, digest, dlen < (size_t)nb ? dlen : (size_t)nb);
    if (cmp(e, fn.m, fl) >= 0) sub(e, e, fn.m, fl);
    /* w = s^-1 mod n (Ферма: s^(n-2)) */
    uint8_t nm2[48] = { 0 }; unhex(c->n, nm2, nb);
    for (int i = nb - 1, br = 2; i >= 0 && br; i--) { int v = nm2[i] - br; br = v < 0; nm2[i] = (uint8_t)v; }
    to_m(t, s, &fn); mpow(w, t, nm2, nb, &fn);                  /* w в Монтгомъри */
    mmul(u1, e, w, &fn);                                          /* e*w (обикновено число) */
    mmul(u2, r, w, &fn);
    /* точките G и Q в Монтгомъри */
    struct pt G, Q, GQ, R;
    uint32_t b[F], y2[F], x3[F];
    unhex(c->gx, buf, nb); from_be(t, fl, buf, nb); to_m(G.x, t, &fp);
    unhex(c->gy, buf, nb); from_be(t, fl, buf, nb); to_m(G.y, t, &fp);
    memcpy(G.z, fp.one, fl * 4);
    from_be(t, fl, pub + 1, nb); if (cmp(t, fp.m, fl) >= 0) return -1; to_m(Q.x, t, &fp);
    from_be(t, fl, pub + 1 + nb, nb); if (cmp(t, fp.m, fl) >= 0) return -1; to_m(Q.y, t, &fp);
    memcpy(Q.z, fp.one, fl * 4);
    /* Q трябва да е на кривата: y^2 = x^3 - 3x + b */
    unhex(c->b, buf, nb); from_be(t, fl, buf, nb); to_m(b, t, &fp);
    fmul(y2, Q.y, Q.y);
    fmul(x3, Q.x, Q.x); fmul(x3, x3, Q.x);
    fsub(x3, x3, Q.x); fsub(x3, x3, Q.x); fsub(x3, x3, Q.x); fadd(x3, x3, b);
    if (cmp(y2, x3, fl)) return -1;
    /* R = u1*G + u2*Q (трикът на Шамир) */
    padd(&GQ, &G, &Q);
    memset(&R, 0, sizeof(R));
    for (int i = nb * 8 - 1; i >= 0; i--) {
        pdbl(&R, &R);
        int b1 = u1[i / 32] >> (i % 32) & 1, b2 = u2[i / 32] >> (i % 32) & 1;
        if (b1 && b2) padd(&R, &R, &GQ);
        else if (b1) padd(&R, &R, &G);
        else if (b2) padd(&R, &R, &Q);
    }
    if (is_zero(R.z, fl)) return -1;
    /* x = X / Z^2 */
    uint8_t pm2[48] = { 0 }; unhex(c->p, pm2, nb);
    for (int i = nb - 1, br = 2; i >= 0 && br; i--) { int v = pm2[i] - br; br = v < 0; pm2[i] = (uint8_t)v; }
    uint32_t zi[F], x[F];
    mpow(zi, R.z, pm2, nb, &fp);
    fmul(zi, zi, zi);
    fmul(x, R.x, zi);
    from_m(x, x, &fp);
    if (cmp(x, fn.m, fl) >= 0) sub(x, x, fn.m, fl);
    return cmp(x, r, fl) ? -1 : 0;
}
