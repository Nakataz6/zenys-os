/* TLS 1.3 клиент (RFC 8446): шифър TLS_AES_128_GCM_SHA256, обмяна на ключове X25519,
 * сертификатите се проверяват до вградените коренни (Mozilla). */
#include "tls.h"

enum { CT_CCS = 20, CT_ALERT = 21, CT_HS = 22, CT_APP = 23 };
enum { HS_SH = 2, HS_TICKET = 4, HS_EE = 8, HS_CERT = 11, HS_CREQ = 13, HS_CV = 15, HS_FIN = 20, HS_KEYUPD = 24 };

static int fail(struct tls *t, const char *why) { if (!t->err) t->err = why; t->closed = 1; return -1; }

static int read_full(struct tls *t, uint8_t *p, int n) {
    int first = 1;
    while (n > 0) {
        int r = t->io.recv(t->io.ctx, p, n);
        if (r == 0 && first && t->hs_done) { t->closed = 1; t->eof = 1; return -1; }   /* затворено без close_notify */
        if (r <= 0) return r == 0 ? fail(t, "connection closed by server") : fail(t, "network error or timeout");
        first = 0;
        p += r; n -= r;
    }
    return 0;
}

static void nonce(const uint8_t iv[12], uint64_t seq, uint8_t out[12]) {
    memcpy(out, iv, 12);
    for (int i = 0; i < 8; i++) out[11 - i] ^= seq >> (8 * i);
}

static void set_keys(struct gcm *k, uint8_t iv[12], const uint8_t secret[32]) {
    uint8_t key[16];
    hkdf_expand_label(secret, "key", 0, 0, key, 16);
    hkdf_expand_label(secret, "iv", 0, 0, iv, 12);
    gcm_init(k, key);
}

/* приема следващия запис; връща вида му, съдържанието е в t->pt */
static int read_record(struct tls *t) {
    for (;;) {
        if (read_full(t, t->rec, 5)) return -1;
        int type = t->rec[0], len = t->rec[3] << 8 | t->rec[4];
        if (len > TLS_REC + 256) return fail(t, "record too large");
        if (read_full(t, t->rec + 5, len)) return -1;
        if (type == CT_CCS && !t->hs_done) continue;           /* за съвместимост; пропускаме */
        if (!t->senc || type != CT_APP) {
            if (t->senc && type != CT_ALERT) return fail(t, "unexpected plaintext record");
            memcpy(t->pt, t->rec + 5, len);
            t->pt_len = len; t->pt_pos = 0;
            if (type == CT_ALERT) return fail(t, len >= 2 && t->pt[1] == 70 ? "server does not support TLS 1.3" :
                                                 len >= 2 && t->pt[1] == 40 ? "server refused the handshake" : "server sent an alert");
            return type;
        }
        if (len < 17) return fail(t, "bad encrypted record");
        uint8_t n[12];
        nonce(t->siv, t->sseq++, n);
        if (gcm_open(&t->sk, n, t->rec, 5, t->rec + 5, len - 16, t->pt, t->rec + 5 + len - 16)) return fail(t, "decryption failed");
        int l = len - 16;
        while (l > 0 && !t->pt[l - 1]) l--;                    /* махаме допълването */
        if (!l) return fail(t, "bad record");
        int real = t->pt[--l];
        t->pt_len = l; t->pt_pos = 0;
        if (real == CT_ALERT) {
            if (l >= 2 && t->pt[1] == 0) { t->closed = 1; return CT_ALERT; }   /* close_notify */
            return fail(t, "server sent an alert");
        }
        return real;
    }
}

static int send_record(struct tls *t, int type, const uint8_t *d, int n) {
    while (n > 0 || type == CT_HS) {
        int k = n > TLS_REC ? TLS_REC : n;
        uint8_t *o = t->out;
        if (!t->cenc) {                                        /* без ключове (само ClientHello) */
            o[0] = type; o[1] = 3; o[2] = 1; o[3] = k >> 8; o[4] = k;
            memcpy(o + 5, d, k);
            if (t->io.send(t->io.ctx, o, 5 + k)) return fail(t, "send failed");
        } else {
            uint8_t *inner = t->inner, n12[12];
            memcpy(inner, d, k); inner[k] = type;
            int cl = k + 1 + 16;
            o[0] = CT_APP; o[1] = 3; o[2] = 3; o[3] = cl >> 8; o[4] = cl;
            nonce(t->civ, t->cseq++, n12);
            gcm_seal(&t->ck, n12, o, 5, inner, k + 1, o + 5, o + 5 + k + 1);
            if (t->io.send(t->io.ctx, o, 5 + cl)) return fail(t, "send failed");
        }
        d += k; n -= k;
        if (type == CT_HS && n <= 0) break;
    }
    return 0;
}

/* следващото съобщение от ръкостискането (цяло) */
static int get_hs(struct tls *t, int *type, uint8_t **body, int *len) {
    if (t->hs_used) { memmove(t->hs, t->hs + t->hs_used, t->hs_len - t->hs_used); t->hs_len -= t->hs_used; t->hs_used = 0; }
    while (t->hs_len < 4 || t->hs_len < 4 + (t->hs[1] << 16 | t->hs[2] << 8 | t->hs[3])) {
        if (t->hs_len >= 4 && 4 + (t->hs[1] << 16 | t->hs[2] << 8 | t->hs[3]) > (int)sizeof(t->hs)) return fail(t, "handshake message too large");
        int ty = read_record(t);
        if (ty < 0) return -1;
        if (ty != CT_HS) return fail(t, "unexpected record during handshake");
        if (t->hs_len + t->pt_len > (int)sizeof(t->hs)) return fail(t, "handshake too large");
        memcpy(t->hs + t->hs_len, t->pt, t->pt_len);
        t->hs_len += t->pt_len;
    }
    *type = t->hs[0];
    *len = t->hs[1] << 16 | t->hs[2] << 8 | t->hs[3];
    *body = t->hs + 4;
    t->hs_used = 4 + *len;
    return 0;
}
static void th_hash(struct tls *t, uint8_t out[32]) { struct sha256 c = t->th; sha256_final(&c, out); }

static void put16(uint8_t *p, int v) { p[0] = v >> 8; p[1] = v; }

int tls_connect(struct tls *t, const char *host, const char *now) {
    struct tls_io io = t->io;
    memset(t, 0, sizeof(*t));
    t->io = io;
    uint8_t priv[32], pub[32], rnd[64];
    rng_bytes(priv, 32);
    rng_bytes(rnd, 64);
    x25519_base(pub, priv);
    /* ---- ClientHello ---- */
    static const uint8_t sigalgs[] = { 0x04, 0x03, 0x05, 0x03, 0x08, 0x04, 0x08, 0x05, 0x08, 0x06, 0x04, 0x01, 0x05, 0x01, 0x06, 0x01 };
    uint8_t ch[512];
    int hl = 0; while (host[hl]) hl++;
    if (hl > 200) return fail(t, "host name too long");
    int o = 4;
    ch[o++] = 3; ch[o++] = 3;
    memcpy(ch + o, rnd, 32); o += 32;
    ch[o++] = 32; memcpy(ch + o, rnd + 32, 32); o += 32;          /* session id (съвместимост) */
    ch[o++] = 0; ch[o++] = 2; ch[o++] = 0x13; ch[o++] = 0x01;      /* TLS_AES_128_GCM_SHA256 */
    ch[o++] = 1; ch[o++] = 0;
    int ext = o; o += 2;
    put16(ch + o, 0); put16(ch + o + 2, hl + 5); put16(ch + o + 4, hl + 3); ch[o + 6] = 0; put16(ch + o + 7, hl);
    memcpy(ch + o + 9, host, hl); o += 9 + hl;                      /* server_name */
    static const uint8_t groups[] = { 0x00, 0x0a, 0x00, 0x04, 0x00, 0x02, 0x00, 0x1d };
    memcpy(ch + o, groups, 8); o += 8;
    put16(ch + o, 0x0d); put16(ch + o + 2, sizeof(sigalgs) + 2); put16(ch + o + 4, sizeof(sigalgs));
    memcpy(ch + o + 6, sigalgs, sizeof(sigalgs)); o += 6 + sizeof(sigalgs);
    static const uint8_t versions[] = { 0x00, 0x2b, 0x00, 0x03, 0x02, 0x03, 0x04 };
    memcpy(ch + o, versions, 7); o += 7;
    put16(ch + o, 0x33); put16(ch + o + 2, 38); put16(ch + o + 4, 36); put16(ch + o + 6, 0x1d); put16(ch + o + 8, 32);
    memcpy(ch + o + 10, pub, 32); o += 42;                          /* key_share */
    put16(ch + ext, o - ext - 2);
    ch[0] = 1; ch[1] = 0; put16(ch + 2, o - 4);
    sha256_init(&t->th);
    sha256_update(&t->th, ch, o);
    if (send_record(t, CT_HS, ch, o)) return -1;

    /* ---- ServerHello ---- */
    int type, len;
    uint8_t *b;
    if (get_hs(t, &type, &b, &len)) return -1;
    if (type != HS_SH || len < 38) return fail(t, "bad server hello");
    static const uint8_t hrr[32] = { 0xCF, 0x21, 0xAD, 0x74, 0xE5, 0x9A, 0x61, 0x11, 0xBE, 0x1D, 0x8C, 0x02, 0x1E, 0x65, 0xB8, 0x91,
                                     0xC2, 0xA2, 0x11, 0x16, 0x7A, 0xBB, 0x8C, 0x5E, 0x07, 0x9E, 0x09, 0xE2, 0xC8, 0xA8, 0x33, 0x9C };
    if (!memcmp(b + 2, hrr, 32)) return fail(t, "server wants a key exchange other than X25519");
    int p = 34, sidl = b[p++];
    p += sidl;
    if (p + 5 > len) return fail(t, "bad server hello");
    int suite = b[p] << 8 | b[p + 1]; p += 3;
    int el = b[p] << 8 | b[p + 1]; p += 2;
    int tls13 = 0; const uint8_t *spub = 0;
    for (int e = p; e + 4 <= p + el && e + 4 <= len;) {
        int et = b[e] << 8 | b[e + 1], elen = b[e + 2] << 8 | b[e + 3];
        const uint8_t *ed = b + e + 4;
        if (e + 4 + elen > len) break;
        if (et == 0x2b && elen == 2 && ed[0] == 3 && ed[1] == 4) tls13 = 1;
        if (et == 0x33 && elen == 36 && ed[0] == 0 && ed[1] == 0x1d && ed[3] == 32) spub = ed + 4;
        e += 4 + elen;
    }
    if (!tls13) return fail(t, "server supports only TLS 1.2 or older");
    if (suite != 0x1301) return fail(t, "server chose an unsupported cipher");
    if (!spub) return fail(t, "server did not send an X25519 key");
    sha256_update(&t->th, b - 4, len + 4);
    /* ---- ключове за ръкостискането ---- */
    uint8_t shared[32], zero[32] = { 0 }, early[32], derived[32], hs[32], h[32], empty[32];
    x25519(shared, priv, spub);
    if (!ct_memcmp(shared, zero, 32)) return fail(t, "bad server key");
    sha256("", 0, empty);
    hkdf_extract(0, 0, zero, 32, early);
    hkdf_expand_label(early, "derived", empty, 32, derived, 32);
    hkdf_extract(derived, 32, shared, 32, hs);
    th_hash(t, h);
    hkdf_expand_label(hs, "c hs traffic", h, 32, t->csec, 32);
    hkdf_expand_label(hs, "s hs traffic", h, 32, t->ssec, 32);
    set_keys(&t->sk, t->siv, t->ssec);
    set_keys(&t->ck, t->civ, t->csec);
    t->senc = 1; t->cenc = 1;
    memset(priv, 0, 32);

    /* ---- EncryptedExtensions, Certificate, CertificateVerify, Finished ---- */
    if (get_hs(t, &type, &b, &len)) return -1;
    if (type != HS_EE) return fail(t, "expected encrypted extensions");
    sha256_update(&t->th, b - 4, len + 4);
    if (get_hs(t, &type, &b, &len)) return -1;
    if (type == HS_CREQ) return fail(t, "server asks for a client certificate");
    if (type != HS_CERT || len < 4) return fail(t, "expected certificate");
    {
        const uint8_t *der[X509_MAX_CHAIN]; size_t dl[X509_MAX_CHAIN]; int n = 0;
        int q = 1 + b[0];
        int total = b[q] << 16 | b[q + 1] << 8 | b[q + 2]; q += 3;
        int end = q + total; if (end > len) return fail(t, "bad certificate message");
        while (q + 3 <= end && n < X509_MAX_CHAIN) {
            int cl = b[q] << 16 | b[q + 1] << 8 | b[q + 2]; q += 3;
            if (q + cl + 2 > end) return fail(t, "bad certificate message");
            der[n] = b + q; dl[n++] = cl; q += cl;
            q += 2 + (b[q] << 8 | b[q + 1]);
        }
        const char *why = x509_verify_chain(der, dl, n, host, now, &t->leaf);
        if (why) return fail(t, why);
        /* t->leaf сочи в t->hs, който ще бъде преместен: правим копие на ключа */
    }
    static uint8_t keybuf[1100];
    {
        struct x509 *L = &t->leaf;
        if (L->key_type == KEY_RSA) {
            if (L->rsa_n_len + L->rsa_e_len > sizeof(keybuf)) return fail(t, "key too large");
            memcpy(keybuf, L->rsa_n, L->rsa_n_len); memcpy(keybuf + L->rsa_n_len, L->rsa_e, L->rsa_e_len);
            L->rsa_n = keybuf; L->rsa_e = keybuf + L->rsa_n_len;
        } else {
            if (L->ec_pub_len > sizeof(keybuf)) return fail(t, "key too large");
            memcpy(keybuf, L->ec_pub, L->ec_pub_len); L->ec_pub = keybuf;
        }
        L->tbs = L->sig = L->issuer = L->subject = L->san = 0;
    }
    sha256_update(&t->th, b - 4, len + 4);
    th_hash(t, h);
    if (get_hs(t, &type, &b, &len)) return -1;
    if (type != HS_CV || len < 4) return fail(t, "expected certificate verify");
    {
        int scheme = b[0] << 8 | b[1], sl = b[2] << 8 | b[3];
        if (4 + sl > len) return fail(t, "bad certificate verify");
        uint8_t content[64 + 34 + 32], dg[64];
        memset(content, 0x20, 64);
        memcpy(content + 64, "TLS 1.3, server CertificateVerify", 34);   /* с нулевия байт */
        memcpy(content + 98, h, 32);
        struct x509 *L = &t->leaf;
        int ok = -1, hh = 0;
        if (scheme == 0x0403 || scheme == 0x0804) hh = HASH_SHA256;
        else if (scheme == 0x0503 || scheme == 0x0805) hh = HASH_SHA384;
        else if (scheme == 0x0806) hh = HASH_SHA512;
        if (hh) hash_data(hh, content, sizeof(content), dg);
        if ((scheme == 0x0403 && L->key_type == KEY_EC && L->curve == CURVE_P256) ||
            (scheme == 0x0503 && L->key_type == KEY_EC && L->curve == CURVE_P384))
            ok = ecdsa_verify(L->curve, L->ec_pub, L->ec_pub_len, dg, hash_len(hh), b + 4, sl);
        else if (scheme >= 0x0804 && scheme <= 0x0806 && L->key_type == KEY_RSA)
            ok = rsa_verify_pss(L->rsa_n, L->rsa_n_len, L->rsa_e, L->rsa_e_len, hh, dg, b + 4, sl);
        if (ok) return fail(t, "server signature is not valid");
        const char *kn = L->key_type == KEY_RSA ? "RSA" : L->curve == CURVE_P256 ? "ECDSA P-256" : "ECDSA P-384";
        int k = 0; const char *pre = "TLS 1.3, AES-128-GCM, X25519, ";
        while (*pre) t->cipher[k++] = *pre++;
        while (*kn && k < 63) t->cipher[k++] = *kn++;
        t->cipher[k] = 0;
    }
    sha256_update(&t->th, b - 4, len + 4);
    th_hash(t, h);
    if (get_hs(t, &type, &b, &len)) return -1;
    if (type != HS_FIN || len != 32) return fail(t, "expected finished");
    uint8_t fk[32], vd[32];
    hkdf_expand_label(t->ssec, "finished", 0, 0, fk, 32);
    hmac_sha256(fk, 32, h, 32, vd);
    if (ct_memcmp(vd, b, 32)) return fail(t, "server finished is not valid");
    sha256_update(&t->th, b - 4, len + 4);
    /* ---- ключове за данните ---- */
    uint8_t master[32], csap[32], ssap[32];
    th_hash(t, h);
    hkdf_expand_label(hs, "derived", empty, 32, derived, 32);
    hkdf_extract(derived, 32, zero, 32, master);
    hkdf_expand_label(master, "c ap traffic", h, 32, csap, 32);
    hkdf_expand_label(master, "s ap traffic", h, 32, ssap, 32);
    /* нашият Finished (с ключа за ръкостискането) */
    static const uint8_t ccs[6] = { 20, 3, 3, 0, 1, 1 };
    if (t->io.send(t->io.ctx, ccs, 6)) return fail(t, "send failed");
    uint8_t fin[36];
    hkdf_expand_label(t->csec, "finished", 0, 0, fk, 32);
    fin[0] = HS_FIN; fin[1] = 0; fin[2] = 0; fin[3] = 32;
    hmac_sha256(fk, 32, h, 32, fin + 4);
    if (send_record(t, CT_HS, fin, 36)) return -1;
    memcpy(t->csec, csap, 32); memcpy(t->ssec, ssap, 32);
    set_keys(&t->ck, t->civ, t->csec); t->cseq = 0;
    set_keys(&t->sk, t->siv, t->ssec); t->sseq = 0;
    if (t->hs_len > t->hs_used) return fail(t, "unexpected data after handshake");
    t->hs_len = t->hs_used = 0;
    t->hs_done = 1;
    t->pt_len = t->pt_pos = 0;
    return 0;
}

int tls_write(struct tls *t, const void *data, int n) {
    if (t->closed) return -1;
    return send_record(t, CT_APP, data, n);
}

int tls_read(struct tls *t, void *data, int max) {
    while (t->pt_pos >= t->pt_len) {
        if (t->closed) return t->err ? -1 : 0;
        int ty = read_record(t);
        if (ty < 0) return t->eof && !t->err ? 0 : -1;
        if (ty == CT_ALERT) return 0;
        if (ty == CT_HS) {                                     /* след ръкостискането: билети и обновяване на ключа */
            uint8_t *m = t->pt;
            int l = t->pt_len;
            while (l >= 4) {
                int mt = m[0], ml = m[1] << 16 | m[2] << 8 | m[3];
                if (4 + ml > l) break;
                if (mt == HS_KEYUPD && ml == 1) {
                    hkdf_expand_label(t->ssec, "traffic upd", 0, 0, t->ssec, 32);
                    set_keys(&t->sk, t->siv, t->ssec); t->sseq = 0;
                    if (m[4] == 1) {
                        uint8_t ku[5] = { HS_KEYUPD, 0, 0, 1, 0 };
                        if (send_record(t, CT_HS, ku, 5)) return -1;
                        hkdf_expand_label(t->csec, "traffic upd", 0, 0, t->csec, 32);
                        set_keys(&t->ck, t->civ, t->csec); t->cseq = 0;
                    }
                }
                m += 4 + ml; l -= 4 + ml;
            }
            t->pt_len = 0;
            continue;
        }
        if (ty != CT_APP) { t->pt_len = 0; continue; }
    }
    int k = t->pt_len - t->pt_pos;
    if (k > max) k = max;
    memcpy(data, t->pt + t->pt_pos, k);
    t->pt_pos += k;
    return k;
}

void tls_close(struct tls *t) {
    if (!t->closed) { uint8_t a[2] = { 1, 0 }; send_record(t, CT_ALERT, a, 2); }
    t->closed = 1;
}
