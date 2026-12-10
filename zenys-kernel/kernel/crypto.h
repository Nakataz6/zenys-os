/* Криптография за HTTPS: хешове, AES-GCM, X25519, RSA, ECDSA, X.509, TLS 1.3.
 * Кодът е преносим: с -DZENYS_HOST се компилира и като обикновена програма за тестове. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef ZENYS_HOST
#include <string.h>
#else
#include "kernel.h"
#endif

/* SHA-256 */
struct sha256 { uint32_t h[8]; uint8_t buf[64]; uint64_t len; };
void sha256_init(struct sha256 *c);
void sha256_update(struct sha256 *c, const void *data, size_t n);
void sha256_final(struct sha256 *c, uint8_t out[32]);
void sha256(const void *data, size_t n, uint8_t out[32]);

/* SHA-512 и SHA-384 */
struct sha512 { uint64_t h[8]; uint8_t buf[128]; uint64_t len; int outlen; };
void sha512_init(struct sha512 *c);
void sha384_init(struct sha512 *c);
void sha512_update(struct sha512 *c, const void *data, size_t n);
void sha512_final(struct sha512 *c, uint8_t *out);          /* 64 или 48 байта */
void sha384(const void *data, size_t n, uint8_t out[48]);
void sha512(const void *data, size_t n, uint8_t out[64]);

/* HMAC и HKDF със SHA-256 */
void hmac_sha256(const uint8_t *key, size_t klen, const void *data, size_t n, uint8_t out[32]);
void hkdf_extract(const uint8_t *salt, size_t slen, const uint8_t *ikm, size_t ilen, uint8_t out[32]);
void hkdf_expand_label(const uint8_t secret[32], const char *label, const uint8_t *ctx, size_t clen, uint8_t *out, size_t olen);

/* AES-128-GCM */
struct aes128 { uint32_t rk[44]; };
void aes128_init(struct aes128 *a, const uint8_t key[16]);
void aes128_block(const struct aes128 *a, const uint8_t in[16], uint8_t out[16]);
struct gcm { struct aes128 aes; uint64_t hh, hl; };
void gcm_init(struct gcm *g, const uint8_t key[16]);
void gcm_seal(const struct gcm *g, const uint8_t iv[12], const uint8_t *aad, size_t alen,
              const uint8_t *in, size_t n, uint8_t *out, uint8_t tag[16]);
int  gcm_open(const struct gcm *g, const uint8_t iv[12], const uint8_t *aad, size_t alen,
              const uint8_t *in, size_t n, uint8_t *out, const uint8_t tag[16]);   /* 0 = наред */

/* X25519 */
void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);
void x25519_base(uint8_t out[32], const uint8_t scalar[32]);

/* случайни числа */
void rng_seed(const void *data, size_t n);
void rng_bytes(void *out, size_t n);

/* подписи (pk.c) */
enum { HASH_SHA256 = 1, HASH_SHA384, HASH_SHA512 };
int hash_len(int alg);
void hash_data(int alg, const void *data, size_t n, uint8_t *out);
int rsa_verify_pkcs1(const uint8_t *n, size_t nlen, const uint8_t *e, size_t elen,
                     int hash, const uint8_t *digest, const uint8_t *sig, size_t slen);
int rsa_verify_pss(const uint8_t *n, size_t nlen, const uint8_t *e, size_t elen,
                   int hash, const uint8_t *digest, const uint8_t *sig, size_t slen);
enum { CURVE_P256 = 1, CURVE_P384 };
/* pub = 04 || X || Y; sig в DER (SEQUENCE { r, s }) */
int ecdsa_verify(int curve, const uint8_t *pub, size_t publen, const uint8_t *digest, size_t dlen,
                 const uint8_t *sig, size_t slen);

int ct_memcmp(const void *a, const void *b, size_t n);       /* сравнение за постоянно време */
