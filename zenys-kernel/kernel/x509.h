/* X.509 сертификати */
#pragma once
#include "crypto.h"

enum { SIG_RSA_SHA256 = 1, SIG_RSA_SHA384, SIG_RSA_SHA512, SIG_ECDSA_SHA256, SIG_ECDSA_SHA384, SIG_ECDSA_SHA512 };
enum { KEY_RSA = 1, KEY_EC };
#define X509_MAX_CHAIN 10

struct x509 {
    const uint8_t *tbs; size_t tbs_len;              /* подписаната част */
    int sig_alg; const uint8_t *sig; size_t sig_len;
    const uint8_t *issuer, *subject; size_t issuer_len, subject_len;
    char not_before[15], not_after[15];              /* ГГГГММДДччммсс (UTC) */
    int key_type, curve;
    const uint8_t *rsa_n, *rsa_e; size_t rsa_n_len, rsa_e_len;
    const uint8_t *ec_pub; size_t ec_pub_len;
    const uint8_t *san; size_t san_len;
    int is_ca;
};

void x509_set_roots(const uint8_t *data, size_t len);   /* [дължина 4 байта LE][DER]... */
int  x509_parse(const uint8_t *der, size_t len, struct x509 *c);
/* 0 = веригата е наред; иначе текст с причината. now = "ГГГГММДДччммсс" UTC */
const char *x509_verify_chain(const uint8_t *const *der, const size_t *len, int n, const char *host, const char *now,
                              struct x509 *leaf);
