/* Yaz0: 16-byte header ("Yaz0", u32 BE unpacked size, u32 BE align, u32 0) followed by groups of
 * one flag byte (MSB first; 1 = literal byte, 0 = back-reference) and up to eight items.
 * Back-reference: 2 bytes "NR RR" -> length N+2 (N = 1..15), distance R+1 (1..0x1000);
 *                 3 bytes "0R RR MM" -> length MM+0x12 (0x12..0x111). */
#include <stdlib.h>
#include <string.h>
#include "kp_internal.h"

#define WIN 0x1000u
#define MINLEN 3u
#define MAXLEN 0x111u
#define HBITS 15
#define HSIZE (1u << HBITS)
#define CHAIN_DEPTH 96

int kp_yaz0_decompress(const uint8_t *in, size_t in_len, kp_buf *out)
{
    size_t size, ip = 16, op = 0;
    uint8_t *o;
    kp_buf_init(out);
    if (!in || in_len < 16 || memcmp(in, "Yaz0", 4) != 0) return KP_E_FORMAT;
    size = kp_rd32be(in + 4);
    if (size > KP_MAX_SIZE) return KP_E_RANGE;
    o = (uint8_t *)malloc(size ? size : 1);
    if (!o) return KP_E_NOMEM;
    while (op < size) {
        unsigned flags, bit;
        if (ip >= in_len) goto bad;
        flags = in[ip++];
        for (bit = 0; bit < 8 && op < size; bit++, flags <<= 1) {
            if (flags & 0x80u) {
                if (ip >= in_len) goto bad;
                o[op++] = in[ip++];
            } else {
                size_t len, dist, i;
                unsigned b1, b2;
                if (in_len - ip < 2) goto bad;
                b1 = in[ip]; b2 = in[ip + 1]; ip += 2;
                dist = ((size_t)(b1 & 0x0Fu) << 8 | b2) + 1;
                if (b1 >> 4) len = (b1 >> 4) + 2;
                else {
                    if (ip >= in_len) goto bad;
                    len = (size_t)in[ip++] + 0x12;
                }
                if (dist > op) goto bad;
                /* a match running past the declared size is clipped (decoders in the wild do the
                 * same); the result is always checked by sha1 afterwards */
                if (len > size - op) len = size - op;
                for (i = 0; i < len; i++, op++) o[op] = o[op - dist];
            }
        }
    }
    /* bytes after the stream are padding (files are often aligned) and are ignored */
    out->data = o; out->size = size; out->cap = size ? size : 1;
    return KP_OK;
bad:
    free(o);
    return KP_E_FORMAT;
}

static uint32_t hash3(const uint8_t *p)
{
    uint32_t v = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
    return (v * 2654435761u) >> (32 - HBITS);
}

typedef struct {
    const uint8_t *in;
    size_t n;
    int32_t *head;   /* hash -> last position (or -1) */
    int32_t *prev;   /* pos % WIN -> previous position with the same hash (or -1) */
    size_t inserted; /* positions < inserted are in the chains */
} mf;

static void mf_insert_upto(mf *m, size_t upto)
{
    while (m->inserted < upto) {
        size_t p = m->inserted++;
        uint32_t h;
        if (p + MINLEN > m->n) continue;
        h = hash3(m->in + p);
        m->prev[p % WIN] = m->head[h];
        m->head[h] = (int32_t)p;
    }
}

/* longest match for position pos within the window; returns length (0 if < MINLEN) */
static size_t mf_find(mf *m, size_t pos, size_t *dist_out)
{
    size_t best = 0, bestd = 0, maxlen = m->n - pos;
    int32_t cand;
    int depth = CHAIN_DEPTH;
    if (maxlen < MINLEN) return 0;
    if (maxlen > MAXLEN) maxlen = MAXLEN;
    mf_insert_upto(m, pos);
    cand = m->head[hash3(m->in + pos)];
    while (cand >= 0 && depth-- > 0) {
        size_t c = (size_t)cand, l = 0;
        int32_t next;
        if (pos - c > WIN) break;
        if (m->in[c + best] == m->in[pos + best]) {
            while (l < maxlen && m->in[c + l] == m->in[pos + l]) l++;
            if (l > best) { best = l; bestd = pos - c; if (l == maxlen) break; }
        }
        next = m->prev[c % WIN];
        if (next >= cand) break; /* slot was reused by a newer position: chain ends here */
        cand = next;
    }
    if (best < MINLEN) return 0;
    *dist_out = bestd;
    return best;
}

int kp_yaz0_compress(const uint8_t *in, size_t in_len, uint32_t align, kp_buf *out)
{
    mf m;
    size_t pos = 0, flag_at, cap, op;
    unsigned nitems = 0;
    uint8_t *o;
    kp_buf_init(out);
    if (in_len > KP_MAX_SIZE) return KP_E_RANGE; /* also keeps it below 4 GiB for the header */
    if (!in && in_len) return KP_E_ARG;
    cap = 16 + in_len + in_len / 8 + 2;
    o = (uint8_t *)malloc(cap);
    m.head = (int32_t *)malloc(HSIZE * sizeof(int32_t));
    m.prev = (int32_t *)malloc(WIN * sizeof(int32_t));
    if (!o || !m.head || !m.prev) { free(o); free(m.head); free(m.prev); return KP_E_NOMEM; }
    memset(m.head, 0xFF, HSIZE * sizeof(int32_t));
    memset(m.prev, 0xFF, WIN * sizeof(int32_t));
    m.in = in; m.n = in_len; m.inserted = 0;

    memcpy(o, "Yaz0", 4);
    kp_wr32be(o + 4, (uint32_t)in_len);
    kp_wr32be(o + 8, align);
    kp_wr32be(o + 12, 0);
    op = 16;
    flag_at = op;
    while (pos < in_len) {
        size_t len, dist = 0;
        if (nitems == 0) { flag_at = op; o[op++] = 0; }
        len = mf_find(&m, pos, &dist);
        if (len && len < MAXLEN && pos + 1 < in_len) {
            /* one-step lazy matching: prefer a literal now if the next position matches longer */
            size_t d2 = 0, l2 = mf_find(&m, pos + 1, &d2);
            if (l2 > len + 1) len = 0;
        }
        if (len) {
            size_t r = dist - 1;
            if (len < 0x12) {
                o[op++] = (uint8_t)(((len - 2) << 4) | (r >> 8));
                o[op++] = (uint8_t)(r & 0xFF);
            } else {
                o[op++] = (uint8_t)(r >> 8);
                o[op++] = (uint8_t)(r & 0xFF);
                o[op++] = (uint8_t)(len - 0x12);
            }
            pos += len;
        } else {
            o[flag_at] |= (uint8_t)(0x80u >> nitems);
            o[op++] = in[pos++];
        }
        if (++nitems == 8) nitems = 0;
    }
    free(m.head); free(m.prev);
    out->data = o; out->size = op; out->cap = cap;
    return KP_OK;
}
