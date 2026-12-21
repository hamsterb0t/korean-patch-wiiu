/* zlib / szlib wrapping (through the system zlib) and bfttf XOR wrapping. */
#define ZLIB_CONST
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "kp_internal.h"

#define CHUNK ((size_t)1 << 16)

int kp_zlib_unwrap(const uint8_t *in, size_t in_len, int with_size, kp_buf *out)
{
    z_stream z;
    size_t expect = 0;
    int ret, rc = KP_E_FORMAT;
    kp_buf_init(out);
    if (!in && in_len) return KP_E_ARG;
    if (in_len > KP_MAX_SIZE) return KP_E_RANGE;
    if (with_size) {
        if (in_len < 4) return KP_E_FORMAT;
        expect = kp_rd32be(in);
        if (expect > KP_MAX_SIZE) return KP_E_RANGE;
        in += 4; in_len -= 4;
        /* one spare byte so that a stream longer than declared shows up as total_out > expect */
        if ((rc = kp_buf_reserve(out, expect + 1)) != KP_OK) return rc;
        rc = KP_E_FORMAT;
    }
    memset(&z, 0, sizeof z);
    if (inflateInit(&z) != Z_OK) { kp_buf_free(out); return KP_E_NOMEM; }
    z.next_in = in;
    z.avail_in = (uInt)in_len;
    for (;;) {
        size_t before;
        if (!with_size && out->cap - out->size < CHUNK) {
            int r2 = kp_buf_reserve(out, out->size + CHUNK);
            if (r2 != KP_OK) { rc = r2; goto fail; }
        }
        if (out->cap == out->size) goto fail; /* szlib: more output than declared */
        before = out->cap - out->size;
        z.next_out = out->data + out->size;
        z.avail_out = (uInt)before;
        ret = inflate(&z, Z_NO_FLUSH);
        out->size += before - z.avail_out;
        if (ret == Z_STREAM_END) break;
        if (ret == Z_MEM_ERROR) { rc = KP_E_NOMEM; goto fail; }
        /* we always offer at least one byte of output, so Z_BUF_ERROR means no progress is
         * possible: the stream is truncated */
        if (ret != Z_OK) goto fail;
        if (!with_size && out->size > KP_MAX_SIZE) { rc = KP_E_RANGE; goto fail; }
    }
    if (z.avail_in != 0) goto fail;                     /* trailing bytes after the stream */
    if (with_size && out->size != expect) goto fail;    /* size field disagrees */
    inflateEnd(&z);
    return KP_OK;
fail:
    inflateEnd(&z);
    kp_buf_free(out);
    return rc;
}

int kp_zlib_wrap(const uint8_t *in, size_t in_len, int with_size, int level, kp_buf *out)
{
    z_stream z;
    size_t hdr = with_size ? 4 : 0, bound;
    int ret;
    kp_buf_init(out);
    if (level < 0 || level > 9 || (!in && in_len)) return KP_E_ARG;
    if (in_len > KP_MAX_SIZE) return KP_E_RANGE;
    memset(&z, 0, sizeof z);
    if (deflateInit(&z, level) != Z_OK) return KP_E_NOMEM;
    bound = (size_t)deflateBound(&z, (uLong)in_len) + hdr;
    if (kp_buf_reserve(out, bound) != KP_OK) { deflateEnd(&z); return KP_E_NOMEM; }
    if (with_size) kp_wr32be(out->data, (uint32_t)in_len);
    z.next_in = in;
    z.avail_in = (uInt)in_len;
    z.next_out = out->data + hdr;
    z.avail_out = (uInt)(bound - hdr);
    ret = deflate(&z, Z_FINISH);
    if (ret != Z_STREAM_END) { deflateEnd(&z); kp_buf_free(out); return KP_E_FORMAT; }
    out->size = hdr + (size_t)z.total_out;
    deflateEnd(&z);
    return KP_OK;
}

/* key bytes in big-endian order: content byte j is XORed with kb[j % 4] (whole words are then
 * "BE word XOR key", and a short tail uses the leading key bytes, as the format says) */
static void xor_key(uint8_t *dst, const uint8_t *src, size_t n, uint32_t key)
{
    uint8_t kb[4];
    size_t j;
    kp_wr32be(kb, key);
    for (j = 0; j < n; j++) dst[j] = (uint8_t)(src[j] ^ kb[j & 3]);
}

int kp_bfttf_decrypt(const uint8_t *in, size_t in_len, uint32_t key, uint32_t *magic, kp_buf *out)
{
    uint32_t size;
    kp_buf_init(out);
    if (!in || in_len < 8) return KP_E_FORMAT;
    if (in_len - 8 > KP_MAX_SIZE) return KP_E_RANGE;
    size = kp_rd32be(in + 4) ^ key;
    if ((size_t)size != in_len - 8) return KP_E_FORMAT; /* wrong key or damaged file */
    if (kp_buf_reserve(out, (size_t)size + 1) != KP_OK) return KP_E_NOMEM;
    xor_key(out->data, in + 8, size, key);
    out->size = size;
    if (magic) *magic = kp_rd32be(in) ^ key;
    return KP_OK;
}

int kp_bfttf_encrypt(const uint8_t *in, size_t in_len, uint32_t key, uint32_t magic, kp_buf *out)
{
    kp_buf_init(out);
    if (!in && in_len) return KP_E_ARG;
    if (in_len > KP_MAX_SIZE) return KP_E_RANGE;
    if (kp_buf_reserve(out, in_len + 8) != KP_OK) return KP_E_NOMEM;
    kp_wr32be(out->data, magic ^ key);
    kp_wr32be(out->data + 4, (uint32_t)in_len ^ key);
    xor_key(out->data + 8, in, in_len, key);
    out->size = in_len + 8;
    return KP_OK;
}
