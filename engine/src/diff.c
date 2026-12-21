/* .kdf diff application (docs/package-format.md, "차분 파일").
 * KDF1: "KDF1", varint target_size, varint source_count, ops..., 00, 20-byte sha1 of the result.
 * KDF2: as KDF1, plus after source_count the derived sources (parts of a source unpacked: zlib, Yaz0, LH)
 *       and the GROUP op (ops build a plain part, which is compressed again: zlib, the engine's Yaz0, LH).
 * Any error discards the partial output. Arithmetic is done in uint64_t / with subtraction-based
 * bounds checks so that a 32-bit size_t (the console) cannot overflow. */
#include <stdlib.h>
#include <string.h>
#include "kp_internal.h"

enum { OP_END = 0, OP_COPY = 1, OP_ADD = 2, OP_FILL = 3, OP_GROUP = 4 };
enum { K_ZLIB = 1, K_YAZ0 = 2, K_LH = 3 };
#define MAX_DERIVED 4096u
#define MAX_GROUP_DEPTH 8

/* unsigned LEB128, at most 5 bytes, value <= 0xFFFFFFFF */
static int rd_varint(const uint8_t *d, size_t n, size_t *pos, uint32_t *out)
{
    uint64_t v = 0;
    unsigned shift = 0;
    int i;
    for (i = 0; i < 5; i++) {
        uint8_t b;
        if (*pos >= n) return KP_E_FORMAT;
        b = d[(*pos)++];
        v |= (uint64_t)(b & 0x7Fu) << shift;
        shift += 7;
        if (!(b & 0x80u)) {
            if (v > 0xFFFFFFFFu) return KP_E_FORMAT;
            *out = (uint32_t)v;
            return KP_OK;
        }
    }
    return KP_E_FORMAT; /* continuation bit on the 5th byte */
}

typedef struct {
    const uint8_t *diff;
    size_t len, pos;
    int kdf2;
    const uint8_t *const *src; /* base sources, then derived ones */
    const size_t *srclen;
    size_t nsrc;
} dctx;

static int pack_group(unsigned kind, uint32_t arg, const uint8_t *plain, size_t n, kp_buf *out)
{
    switch (kind) {
    case K_ZLIB:
        if (arg > 9) return KP_E_FORMAT;
        return kp_zlib_wrap(plain, n, 0, (int)arg, out);
    case K_YAZ0: return kp_yaz0_compress(plain, n, arg, out);
    case K_LH:
        if (arg != 0) return KP_E_FORMAT;
        return kp_lh_compress(plain, n, out);
    default: return KP_E_FORMAT;
    }
}

/* ops until END into o[0 .. cap), which they must fill exactly */
static int run_ops(dctx *c, uint8_t *o, size_t cap, int depth)
{
    size_t op = 0;
    int rc;
    for (;;) {
        uint32_t a, b, l;
        uint8_t code;
        if (c->pos >= c->len) return KP_E_FORMAT;
        code = c->diff[c->pos++];
        if (code == OP_END) break;
        switch (code) {
        case OP_COPY:
            if ((rc = rd_varint(c->diff, c->len, &c->pos, &a)) != KP_OK ||
                (rc = rd_varint(c->diff, c->len, &c->pos, &b)) != KP_OK ||
                (rc = rd_varint(c->diff, c->len, &c->pos, &l)) != KP_OK) return rc;
            if ((size_t)a >= c->nsrc || l == 0) return KP_E_FORMAT;
            if ((uint64_t)b > (uint64_t)c->srclen[a] || (uint64_t)l > (uint64_t)c->srclen[a] - b ||
                (uint64_t)l > (uint64_t)cap - op) return KP_E_RANGE;
            if (!c->src[a]) return KP_E_ARG;
            memcpy(o + op, c->src[a] + b, l);
            op += l;
            break;
        case OP_ADD:
            if ((rc = rd_varint(c->diff, c->len, &c->pos, &a)) != KP_OK) return rc;
            if (a == 0) return KP_E_FORMAT;
            if ((uint64_t)a > (uint64_t)(c->len - c->pos)) return KP_E_FORMAT;
            if ((uint64_t)a > (uint64_t)cap - op) return KP_E_RANGE;
            memcpy(o + op, c->diff + c->pos, a);
            c->pos += a; op += a;
            break;
        case OP_FILL:
            if ((rc = rd_varint(c->diff, c->len, &c->pos, &a)) != KP_OK) return rc;
            if (a == 0 || c->pos >= c->len) return KP_E_FORMAT;
            if ((uint64_t)a > (uint64_t)cap - op) return KP_E_RANGE;
            memset(o + op, c->diff[c->pos++], a);
            op += a;
            break;
        case OP_GROUP: {
            unsigned kind;
            uint8_t *plain;
            kp_buf z;
            if (!c->kdf2 || depth >= MAX_GROUP_DEPTH || c->pos >= c->len) return KP_E_FORMAT;
            kind = c->diff[c->pos++];
            if ((rc = rd_varint(c->diff, c->len, &c->pos, &a)) != KP_OK ||
                (rc = rd_varint(c->diff, c->len, &c->pos, &l)) != KP_OK) return rc;
            if (kind < K_ZLIB || kind > K_LH || l == 0) return KP_E_FORMAT;
            if ((size_t)l > KP_MAX_SIZE) return KP_E_RANGE;
            plain = (uint8_t *)malloc(l);
            if (!plain) return KP_E_NOMEM;
            rc = run_ops(c, plain, l, depth + 1);
            if (rc == KP_OK) rc = pack_group(kind, a, plain, l, &z);
            free(plain);
            if (rc != KP_OK) return rc;
            if ((uint64_t)z.size > (uint64_t)cap - op) { kp_buf_free(&z); return KP_E_RANGE; }
            memcpy(o + op, z.data, z.size);
            op += z.size;
            kp_buf_free(&z);
            break;
        }
        default:
            return KP_E_FORMAT;
        }
    }
    return op == cap ? KP_OK : KP_E_RANGE;
}

static int unpack_derived(unsigned kind, const uint8_t *in, size_t n, uint32_t plain_size, kp_buf *out)
{
    int rc;
    switch (kind) {
    case K_ZLIB: rc = kp_zlib_unwrap(in, n, 0, out); break;   /* the stream must end exactly at n */
    case K_YAZ0: rc = kp_yaz0_decompress(in, n, out); break;
    case K_LH: rc = kp_lh_decompress(in, n, out); break;
    default: return KP_E_FORMAT;
    }
    if (rc == KP_OK && out->size != (size_t)plain_size) { kp_buf_free(out); rc = KP_E_FORMAT; }
    return rc;
}

int kp_diff_apply(const uint8_t *diff, size_t diff_len, const uint8_t *const *sources, const size_t *source_lens,
                  size_t source_count, kp_buf *out)
{
    size_t pos = 4, i;
    uint32_t target, nsrc, nder = 0;
    uint8_t *o = NULL;
    uint8_t digest[20];
    const uint8_t **src = NULL;
    size_t *srclen = NULL;
    kp_buf *der = NULL;
    dctx c;
    int rc, kdf2;
    kp_buf_init(out);
    if (!diff || (source_count && (!sources || !source_lens))) return KP_E_ARG;
    if (diff_len < 4) return KP_E_FORMAT;
    if (memcmp(diff, "KDF1", 4) == 0) kdf2 = 0;
    else if (memcmp(diff, "KDF2", 4) == 0) kdf2 = 1;
    else return KP_E_FORMAT;
    if ((rc = rd_varint(diff, diff_len, &pos, &target)) != KP_OK) return rc;
    if ((rc = rd_varint(diff, diff_len, &pos, &nsrc)) != KP_OK) return rc;
    if (nsrc == 0 || (size_t)nsrc != source_count) return KP_E_FORMAT;
    if ((size_t)target > KP_MAX_SIZE) return KP_E_RANGE;
    if (kdf2) {
        if ((rc = rd_varint(diff, diff_len, &pos, &nder)) != KP_OK) return rc;
        if (nder > MAX_DERIVED) return KP_E_FORMAT;
    }
    src = (const uint8_t **)malloc((source_count + nder) * sizeof *src);
    srclen = (size_t *)malloc((source_count + nder) * sizeof *srclen);
    der = (kp_buf *)calloc(nder ? nder : 1, sizeof *der);
    if (!src || !srclen || !der) { rc = KP_E_NOMEM; goto fail; }
    for (i = 0; i < source_count; i++) { src[i] = sources[i]; srclen[i] = source_lens[i]; }
    for (i = 0; i < nder; i++) {
        uint32_t par, off, len, psize;
        unsigned kind;
        if (pos >= diff_len) { rc = KP_E_FORMAT; goto fail; }
        kind = diff[pos++];
        if ((rc = rd_varint(diff, diff_len, &pos, &par)) != KP_OK ||
            (rc = rd_varint(diff, diff_len, &pos, &off)) != KP_OK ||
            (rc = rd_varint(diff, diff_len, &pos, &len)) != KP_OK ||
            (rc = rd_varint(diff, diff_len, &pos, &psize)) != KP_OK) goto fail;
        if ((size_t)par >= source_count + i || len == 0 || kind < K_ZLIB || kind > K_LH) { rc = KP_E_FORMAT; goto fail; }
        if ((size_t)psize > KP_MAX_SIZE) { rc = KP_E_RANGE; goto fail; }
        if ((uint64_t)off > (uint64_t)srclen[par] || (uint64_t)len > (uint64_t)srclen[par] - off) { rc = KP_E_RANGE; goto fail; }
        if (!src[par]) { rc = KP_E_ARG; goto fail; }
        if ((rc = unpack_derived(kind, src[par] + off, len, psize, &der[i])) != KP_OK) goto fail;
        src[source_count + i] = der[i].data;
        srclen[source_count + i] = der[i].size;
    }
    o = (uint8_t *)malloc(target ? target : 1);
    if (!o) { rc = KP_E_NOMEM; goto fail; }
    c.diff = diff; c.len = diff_len; c.pos = pos; c.kdf2 = kdf2;
    c.src = src; c.srclen = srclen; c.nsrc = source_count + nder;
    if ((rc = run_ops(&c, o, target, 0)) != KP_OK) goto fail;
    pos = c.pos;
    if (diff_len - pos != 20) { rc = KP_E_FORMAT; goto fail; }
    kp_sha1(o, target, digest);
    if (memcmp(digest, diff + pos, 20) != 0) { rc = KP_E_HASH; goto fail; }
    out->data = o; out->size = target; out->cap = target ? target : 1;
    o = NULL;
    rc = KP_OK;
fail:
    free(o);
    if (der) for (i = 0; i < nder; i++) kp_buf_free(&der[i]);
    free(der);
    free(src);
    free(srclen);
    return rc;
}
