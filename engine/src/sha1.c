/* SHA-1 written from the FIPS 180-4 description. All words are assembled byte by byte, so the
 * result does not depend on host endianness (the console is big-endian PowerPC). */
#include <string.h>
#include "kp_internal.h"

static uint32_t rol(uint32_t x, unsigned n) { return (x << n) | (x >> (32u - n)); }

static void block(uint32_t h[5], const uint8_t *p)
{
    uint32_t w[80];
    uint32_t a, b, c, d, e, f, k, t;
    int i;
    for (i = 0; i < 16; i++) w[i] = kp_rd32be(p + 4 * i);
    for (i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4];
    for (i = 0; i < 80; i++) {
        if (i < 20)      { f = (b & c) | (~b & d);           k = 0x5A827999u; }
        else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ED9EBA1u; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDCu; }
        else             { f = b ^ c ^ d;                    k = 0xCA62C1D6u; }
        t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

void kp_sha1_init(kp_sha1_ctx *c)
{
    c->h[0] = 0x67452301u; c->h[1] = 0xEFCDAB89u; c->h[2] = 0x98BADCFEu;
    c->h[3] = 0x10325476u; c->h[4] = 0xC3D2E1F0u;
    c->len = 0; c->n = 0;
}

void kp_sha1_update(kp_sha1_ctx *c, const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    c->len += (uint64_t)len;
    if (c->n) {
        size_t take = 64 - c->n;
        if (take > len) take = len;
        memcpy(c->buf + c->n, p, take);
        c->n += take; p += take; len -= take;
        if (c->n < 64) return;
        block(c->h, c->buf);
        c->n = 0;
    }
    while (len >= 64) { block(c->h, p); p += 64; len -= 64; }
    if (len) { memcpy(c->buf, p, len); c->n = len; }
}

void kp_sha1_final(kp_sha1_ctx *c, uint8_t out[20])
{
    uint64_t bits = c->len * 8u;
    int i;
    c->buf[c->n++] = 0x80;
    if (c->n > 56) {
        memset(c->buf + c->n, 0, 64 - c->n);
        block(c->h, c->buf);
        c->n = 0;
    }
    memset(c->buf + c->n, 0, 56 - c->n);
    for (i = 0; i < 8; i++) c->buf[56 + i] = (uint8_t)(bits >> (56 - 8 * i));
    block(c->h, c->buf);
    for (i = 0; i < 5; i++) kp_wr32be(out + 4 * i, c->h[i]);
    memset(c, 0, sizeof *c);
}

void kp_sha1(const void *data, size_t len, uint8_t out[20])
{
    kp_sha1_ctx c;
    kp_sha1_init(&c);
    kp_sha1_update(&c, data, len);
    kp_sha1_final(&c, out);
}

void kp_sha1_hex(const uint8_t digest[20], char out[41])
{
    static const char hx[] = "0123456789abcdef";
    int i;
    for (i = 0; i < 20; i++) { out[2 * i] = hx[digest[i] >> 4]; out[2 * i + 1] = hx[digest[i] & 15]; }
    out[40] = '\0';
}

int kp_hex_digest(const char *hex, uint8_t out[20])
{
    int i;
    for (i = 0; i < 40; i++) {
        char ch = hex[i];
        int v;
        if (ch >= '0' && ch <= '9') v = ch - '0';
        else if (ch >= 'a' && ch <= 'f') v = ch - 'a' + 10;
        else if (ch >= 'A' && ch <= 'F') v = ch - 'A' + 10;
        else return -1;
        if (i & 1) out[i / 2] = (uint8_t)(out[i / 2] | v);
        else out[i / 2] = (uint8_t)(v << 4);
    }
    return hex[40] == '\0' ? 0 : -1;
}
