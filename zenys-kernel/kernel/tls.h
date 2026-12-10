/* TLS 1.3 клиент (TLS_AES_128_GCM_SHA256, X25519; сертификати RSA и ECDSA) */
#pragma once
#include "crypto.h"
#include "x509.h"

struct tls_io {
    void *ctx;
    int (*send)(void *ctx, const uint8_t *data, int n);     /* 0 = наред */
    int (*recv)(void *ctx, uint8_t *data, int max);         /* прочетени байтове; 0 = затворено; -1 = грешка */
};

#define TLS_REC 16384
struct tls {
    struct tls_io io;
    const char *err;                     /* причина за грешка (на английски, за терминала) */
    int closed, eof;                     /* eof: сървърът затвори връзката без close_notify */
    struct gcm ck, sk;                   /* ключове: клиент -> сървър, сървър -> клиент */
    uint8_t civ[12], siv[12], csec[32], ssec[32];
    uint64_t cseq, sseq;
    int senc, cenc, hs_done;             /* шифроване в двете посоки; ръкостискането е готово */
    struct sha256 th;                    /* хеш на ръкостискането */
    uint8_t rec[5 + TLS_REC + 256];      /* приет запис */
    uint8_t pt[TLS_REC + 256];           /* разшифрованото съдържание */
    int pt_pos, pt_len;
    uint8_t hs[65536];                   /* съобщения от ръкостискането */
    int hs_len, hs_used;
    uint8_t out[5 + TLS_REC + 32], inner[TLS_REC + 1];
    char cipher[64];
    struct x509 leaf;
};

int  tls_connect(struct tls *t, const char *host, const char *now);   /* now: ГГГГММДДччммсс UTC; 0 = наред */
int  tls_write(struct tls *t, const void *data, int n);              /* 0 = наред */
int  tls_read(struct tls *t, void *data, int max);                   /* байтове; 0 = край; -1 = грешка */
void tls_close(struct tls *t);
