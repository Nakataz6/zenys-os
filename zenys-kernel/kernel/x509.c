/* X.509 сертификати: разчитане (DER), проверка на веригата до вграден коренен
 * сертификат, срок на валидност и името на сайта. */
#include "x509.h"

static const uint8_t *roots;
static size_t roots_len;
void x509_set_roots(const uint8_t *data, size_t len) { roots = data; roots_len = len; }

/* ---- DER ---- */
struct der { const uint8_t *p, *end; };
/* следващ елемент: таг, стойност, дължина; 0 = наред */
static int next(struct der *d, int *tag, const uint8_t **v, size_t *len) {
    if (d->end - d->p < 2) return -1;
    *tag = d->p[0];
    size_t l = d->p[1], h = 2;
    if (l & 0x80) {
        int k = l & 0x7F;
        if (k < 1 || k > 3 || d->end - d->p < 2 + k) return -1;
        l = 0;
        for (int i = 0; i < k; i++) l = l << 8 | d->p[2 + i];
        h += k;
    }
    if ((size_t)(d->end - d->p) - h < l) return -1;
    *v = d->p + h; *len = l;
    d->p += h + l;
    return 0;
}
static int expect(struct der *d, int want, struct der *inner) {
    int tag; const uint8_t *v; size_t l;
    if (next(d, &tag, &v, &l) || tag != want) return -1;
    if (inner) { inner->p = v; inner->end = v + l; }
    return 0;
}
static int oid_is(const uint8_t *v, size_t l, const char *hex) {
    size_t n = 0; while (hex[n]) n++;
    if (l * 2 != n) return 0;
    for (size_t i = 0; i < l; i++) {
        int x = 0;
        for (int j = 0; j < 2; j++) { char c = hex[2 * i + j]; x = x * 16 + (c <= '9' ? c - '0' : c - 'a' + 10); }
        if (v[i] != x) return 0;
    }
    return 1;
}

static int parse_time(struct der *d, char out[15]) {
    int tag; const uint8_t *v; size_t l;
    if (next(d, &tag, &v, &l)) return -1;
    if (tag == 0x17 && l >= 12) {                               /* UTCTime ГГММДДччммсс */
        out[0] = (v[0] - '0') * 10 + (v[1] - '0') >= 50 ? '1' : '2';
        out[1] = out[0] == '1' ? '9' : '0';
        memcpy(out + 2, v, 12);
    } else if (tag == 0x18 && l >= 14) memcpy(out, v, 14);    /* GeneralizedTime */
    else return -1;
    out[14] = 0;
    return 0;
}

static int alg_of(const uint8_t *v, size_t l) {
    if (oid_is(v, l, "2a864886f70d01010b")) return SIG_RSA_SHA256;
    if (oid_is(v, l, "2a864886f70d01010c")) return SIG_RSA_SHA384;
    if (oid_is(v, l, "2a864886f70d01010d")) return SIG_RSA_SHA512;
    if (oid_is(v, l, "2a8648ce3d040302")) return SIG_ECDSA_SHA256;
    if (oid_is(v, l, "2a8648ce3d040303")) return SIG_ECDSA_SHA384;
    if (oid_is(v, l, "2a8648ce3d040304")) return SIG_ECDSA_SHA512;
    return 0;
}

static void parse_ext(struct x509 *c, struct der *exts) {
    struct der e;
    while (exts->p < exts->end && !expect(exts, 0x30, &e)) {
        int tag; const uint8_t *oid, *v; size_t ol, l;
        if (next(&e, &tag, &oid, &ol) || tag != 6) continue;
        if (e.p < e.end && e.p[0] == 0x01) next(&e, &tag, &v, &l);  /* critical */
        if (next(&e, &tag, &v, &l) || tag != 0x04) continue;
        if (oid_is(oid, ol, "551d11")) { c->san = v; c->san_len = l; }          /* subjectAltName */
        else if (oid_is(oid, ol, "551d13")) {                                     /* basicConstraints */
            struct der b = { v, v + l }, s;
            if (!expect(&b, 0x30, &s) && s.p < s.end && s.p[0] == 0x01 && s.end - s.p >= 3 && s.p[2]) c->is_ca = 1;
        }
    }
}

int x509_parse(const uint8_t *der, size_t len, struct x509 *c) {
    memset(c, 0, sizeof(*c));
    struct der d = { der, der + len }, cert, tbs, alg, x;
    int tag; const uint8_t *v; size_t l;
    if (expect(&d, 0x30, &cert)) return -1;
    const uint8_t *tbs_start = cert.p;
    if (expect(&cert, 0x30, &tbs)) return -1;
    c->tbs = tbs_start; c->tbs_len = tbs.end - tbs_start;
    if (expect(&cert, 0x30, &alg) || next(&alg, &tag, &v, &l) || tag != 6) return -1;
    c->sig_alg = alg_of(v, l);
    if (next(&cert, &tag, &v, &l) || tag != 0x03 || l < 2 || v[0]) return -1;   /* подписът: BIT STRING */
    c->sig = v + 1; c->sig_len = l - 1;
    /* tbsCertificate */
    if (tbs.p < tbs.end && tbs.p[0] == 0xA0) next(&tbs, &tag, &v, &l);        /* версия */
    if (next(&tbs, &tag, &v, &l) || tag != 0x02) return -1;                     /* сериен номер */
    if (expect(&tbs, 0x30, 0)) return -1;                                        /* алгоритъм (повторен) */
    const uint8_t *is = tbs.p;
    if (expect(&tbs, 0x30, 0)) return -1;
    c->issuer = is; c->issuer_len = tbs.p - is;
    if (expect(&tbs, 0x30, &x) || parse_time(&x, c->not_before) || parse_time(&x, c->not_after)) return -1;
    const uint8_t *su = tbs.p;
    if (expect(&tbs, 0x30, 0)) return -1;
    c->subject = su; c->subject_len = tbs.p - su;
    /* публичният ключ */
    struct der spki, ka;
    if (expect(&tbs, 0x30, &spki) || expect(&spki, 0x30, &ka) || next(&ka, &tag, &v, &l) || tag != 6) return -1;
    int is_rsa = oid_is(v, l, "2a864886f70d010101"), is_ec = oid_is(v, l, "2a8648ce3d0201");
    if (is_ec) {
        if (next(&ka, &tag, &v, &l) || tag != 6) return -1;
        c->curve = oid_is(v, l, "2a8648ce3d030107") ? CURVE_P256 : oid_is(v, l, "2b81040022") ? CURVE_P384 : 0;
    }
    if (next(&spki, &tag, &v, &l) || tag != 0x03 || l < 2 || v[0]) return -1;
    if (is_rsa) {
        struct der k = { v + 1, v + l }, kk;
        if (expect(&k, 0x30, &kk)) return -1;
        if (next(&kk, &tag, &c->rsa_n, &c->rsa_n_len) || tag != 2) return -1;
        if (next(&kk, &tag, &c->rsa_e, &c->rsa_e_len) || tag != 2) return -1;
        c->key_type = KEY_RSA;
    } else if (is_ec && c->curve) {
        c->ec_pub = v + 1; c->ec_pub_len = l - 1;
        c->key_type = KEY_EC;
    }
    /* разширения [3] */
    while (tbs.p < tbs.end) {
        if (next(&tbs, &tag, &v, &l)) break;
        if (tag == 0xA3) {
            struct der e = { v, v + l }, seq;
            if (!expect(&e, 0x30, &seq)) parse_ext(c, &seq);
        }
    }
    return 0;
}

/* проверява подписа на child с публичния ключ на parent */
static int verify_by(const struct x509 *child, const struct x509 *parent) {
    int h = 0;
    switch (child->sig_alg) {
    case SIG_RSA_SHA256: case SIG_ECDSA_SHA256: h = HASH_SHA256; break;
    case SIG_RSA_SHA384: case SIG_ECDSA_SHA384: h = HASH_SHA384; break;
    case SIG_RSA_SHA512: case SIG_ECDSA_SHA512: h = HASH_SHA512; break;
    default: return -1;
    }
    uint8_t dg[64];
    hash_data(h, child->tbs, child->tbs_len, dg);
    int rsa = child->sig_alg <= SIG_RSA_SHA512;
    if (rsa && parent->key_type == KEY_RSA)
        return rsa_verify_pkcs1(parent->rsa_n, parent->rsa_n_len, parent->rsa_e, parent->rsa_e_len, h, dg, child->sig, child->sig_len);
    if (!rsa && parent->key_type == KEY_EC)
        return ecdsa_verify(parent->curve, parent->ec_pub, parent->ec_pub_len, dg, hash_len(h), child->sig, child->sig_len);
    return -1;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int name_eq(const char *a, size_t al, const uint8_t *b, size_t bl) {
    if (al != bl) return 0;
    for (size_t i = 0; i < al; i++) if (lower(a[i]) != lower(b[i])) return 0;
    return 1;
}
static int parse_ipv4(const char *h, uint8_t ip[4]) {
    int n = 0, v = -1;
    for (;; h++) {
        if (*h >= '0' && *h <= '9') { v = (v < 0 ? 0 : v) * 10 + *h - '0'; if (v > 255) return 0; }
        else if ((*h == '.' || !*h) && v >= 0 && n < 4) { ip[n++] = v; v = -1; if (!*h) break; }
        else return 0;
    }
    return n == 4;
}
/* името на сайта срещу subjectAltName (DNS имена, „*.пример.bg“ или IP адрес) */
static int host_ok(const struct x509 *c, const char *host) {
    size_t hl = 0; while (host[hl]) hl++;
    uint8_t ip[4]; int is_ip = parse_ipv4(host, ip);
    struct der d = { c->san, c->san + c->san_len }, s;
    if (!c->san || expect(&d, 0x30, &s)) return 0;
    while (s.p < s.end) {
        int tag; const uint8_t *v; size_t l;
        if (next(&s, &tag, &v, &l)) return 0;
        if (is_ip) { if (tag == 0x87 && l == 4 && !memcmp(v, ip, 4)) return 1; continue; }
        if (tag != 0x82) continue;
        if (name_eq(host, hl, v, l)) return 1;
        if (l > 2 && v[0] == '*' && v[1] == '.') {             /* *.пример.bg покрива точно едно ниво */
            const char *dot = host; while (*dot && *dot != '.') dot++;
            if (*dot && dot != host && name_eq(dot, hl - (dot - host), v + 1, l - 1)) return 1;
        }
    }
    return 0;
}
static int time_ok(const struct x509 *c, const char *now) {
    return memcmp(now, c->not_before, 14) >= 0 && memcmp(now, c->not_after, 14) <= 0;
}

/* търси вграден коренен сертификат, който е издал cur */
static int by_root(const struct x509 *cur) {
    size_t o = 0;
    while (o + 4 <= roots_len) {
        size_t l = roots[o] | roots[o + 1] << 8 | roots[o + 2] << 16 | (size_t)roots[o + 3] << 24;
        o += 4;
        if (o + l > roots_len) break;
        struct x509 r;
        if (!x509_parse(roots + o, l, &r) && r.subject_len == cur->issuer_len &&
            !memcmp(r.subject, cur->issuer, r.subject_len) && !verify_by(cur, &r)) return 0;
        o += l;
    }
    return -1;
}

const char *x509_verify_chain(const uint8_t *const *der, const size_t *len, int n, const char *host, const char *now,
                              struct x509 *leaf_out) {
    static struct x509 c[X509_MAX_CHAIN];
    if (n < 1) return "no certificate";
    if (n > X509_MAX_CHAIN) n = X509_MAX_CHAIN;
    for (int i = 0; i < n; i++)
        if (x509_parse(der[i], len[i], &c[i])) { if (!i) return "bad certificate"; c[i].subject_len = 0; }
    if (!host_ok(&c[0], host)) return "certificate is for another site";
    if (!time_ok(&c[0], now)) return "certificate expired or not yet valid (check the clock)";
    if (!c[0].key_type) return "unsupported key type";
    *leaf_out = c[0];
    int used = 1;                                               /* битове: кои сертификати вече са във веригата */
    const struct x509 *cur = &c[0];
    for (int depth = 0; depth < X509_MAX_CHAIN; depth++) {
        if (!by_root(cur)) return 0;                            /* стигнахме до доверен корен */
        int found = -1;
        for (int i = 1; i < n; i++)
            if (!(used >> i & 1) && c[i].subject_len == cur->issuer_len && !memcmp(c[i].subject, cur->issuer, cur->issuer_len) &&
                c[i].is_ca && time_ok(&c[i], now) && !verify_by(cur, &c[i])) { found = i; break; }
        if (found < 0) return depth == 0 && c[0].issuer_len == c[0].subject_len && !memcmp(c[0].issuer, c[0].subject, c[0].subject_len)
                              ? "self-signed certificate" : "certificate is not from a trusted authority";
        used |= 1 << found;
        cur = &c[found];
    }
    return "certificate chain too long";
}
