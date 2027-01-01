/* AES-128-CBC decryption (FIPS-197), for the contents of Nintendo's server (nus.c). Tables are built into the
 * context, so the engine keeps no globals. */
#include <string.h>
#include "kp_internal.h"

static uint8_t xt(uint8_t a) { return (uint8_t)((a << 1) ^ ((a & 0x80) ? 0x1B : 0)); }
static uint8_t gmul(uint8_t a, uint8_t b)
{
    uint8_t r = 0;
    for (; b; b >>= 1, a = xt(a))
        if (b & 1) r ^= a;
    return r;
}

void kp_aes_init(kp_aes *c, const uint8_t key[16])
{
    uint8_t p = 1, q = 1, rcon = 1;
    int i;
    /* S-box: walk p through all non-zero elements (times 3) with q its inverse (divided by 3) */
    do {
        uint8_t x;
        p = (uint8_t)(p ^ xt(p));
        q ^= (uint8_t)(q << 1); q ^= (uint8_t)(q << 2); q ^= (uint8_t)(q << 4);
        if (q & 0x80) q ^= 0x09;
        x = (uint8_t)(q ^ (q << 1 | q >> 7) ^ (q << 2 | q >> 6) ^ (q << 3 | q >> 5) ^ (q << 4 | q >> 4) ^ 0x63);
        c->sbox[p] = x;
    } while (p != 1);
    c->sbox[0] = 0x63;
    for (i = 0; i < 256; i++) {
        c->inv[c->sbox[i]] = (uint8_t)i;
        c->m9[i] = gmul((uint8_t)i, 9); c->m11[i] = gmul((uint8_t)i, 11);
        c->m13[i] = gmul((uint8_t)i, 13); c->m14[i] = gmul((uint8_t)i, 14);
    }
    memcpy(c->rk, key, 16);
    for (i = 16; i < 176; i += 4) {
        uint8_t t[4];
        memcpy(t, c->rk + i - 4, 4);
        if (i % 16 == 0) {
            uint8_t first = t[0];
            t[0] = (uint8_t)(c->sbox[t[1]] ^ rcon); t[1] = c->sbox[t[2]]; t[2] = c->sbox[t[3]]; t[3] = c->sbox[first];
            rcon = xt(rcon);
        }
        c->rk[i] = (uint8_t)(c->rk[i - 16] ^ t[0]); c->rk[i + 1] = (uint8_t)(c->rk[i - 15] ^ t[1]);
        c->rk[i + 2] = (uint8_t)(c->rk[i - 14] ^ t[2]); c->rk[i + 3] = (uint8_t)(c->rk[i - 13] ^ t[3]);
    }
}

static void decrypt_block(const kp_aes *c, const uint8_t in[16], uint8_t out[16])
{
    uint8_t s[16], t[16];
    int r, i;
    for (i = 0; i < 16; i++) s[i] = (uint8_t)(in[i] ^ c->rk[160 + i]);
    for (r = 9; r >= 0; r--) {
        /* inverse shift rows and inverse sub bytes; the state is stored column after column */
        for (i = 0; i < 16; i++) t[i] = c->inv[s[(i + 16 - 4 * (i % 4)) % 16]];
        for (i = 0; i < 16; i++) t[i] ^= c->rk[16 * r + i];
        if (r == 0) break;
        for (i = 0; i < 16; i += 4) {
            uint8_t a = t[i], b = t[i + 1], d = t[i + 2], e = t[i + 3];
            s[i]     = (uint8_t)(c->m14[a] ^ c->m11[b] ^ c->m13[d] ^ c->m9[e]);
            s[i + 1] = (uint8_t)(c->m9[a] ^ c->m14[b] ^ c->m11[d] ^ c->m13[e]);
            s[i + 2] = (uint8_t)(c->m13[a] ^ c->m9[b] ^ c->m14[d] ^ c->m11[e]);
            s[i + 3] = (uint8_t)(c->m11[a] ^ c->m13[b] ^ c->m9[d] ^ c->m14[e]);
        }
    }
    memcpy(out, t, 16);
}

void kp_aes_cbc_decrypt(const kp_aes *c, const uint8_t iv[16], uint8_t *data, size_t len)
{
    uint8_t prev[16], cur[16];
    size_t off;
    int i;
    memcpy(prev, iv, 16);
    for (off = 0; off + 16 <= len; off += 16) {
        memcpy(cur, data + off, 16);
        decrypt_block(c, cur, data + off);
        for (i = 0; i < 16; i++) data[off + i] ^= prev[i];
        memcpy(prev, cur, 16);
    }
}
