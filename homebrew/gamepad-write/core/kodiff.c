/* See kodiff.h. */
#include "kodiff.h"

#include <string.h>

#include "langcore.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

const char *kd_err_name(kd_err e)
{
    static const char *const N[] = {"KD_OK", "KD_ERR_SHORT", "KD_ERR_MAGIC", "KD_ERR_SIZE", "KD_ERR_LANG", "KD_ERR_ORIGINAL", "KD_ERR_RESULT_NAME",
                                    "KD_ERR_PIECE", "KD_ERR_TRAILING", "KD_ERR_RESULT", "KD_ERR_OVERLAP"};
    return (unsigned)e < sizeof N / sizeof *N ? N[e] : "KD_ERR_?";
}

/* Do [a, a+an) and [b, b+bn) share a byte? Compared as addresses, without forming a + an (which could wrap). */
static int overlaps(const void *a, size_t an, const void *b, size_t bn)
{
    if (!a || !b || !an || !bn) return 0;
    const uintptr_t x = (uintptr_t)a, y = (uintptr_t)b;
    return x <= y ? y - x < an : x - y < bn;
}

/* The checks and the work. May leave anything in out; kd_apply clears out on every error. */
static kd_err apply(const uint8_t *patch, size_t patch_size, const uint8_t *orig, size_t orig_size, uint8_t *out, size_t out_cap,
                    const uint8_t expect_orig[32], const uint8_t expect_new[32])
{
    uint8_t sha[32];
    if (!patch || patch_size < KD_HEAD_SIZE) return KD_ERR_SHORT;
    if (memcmp(patch, "KOGP", 4) || patch[4] != 1) return KD_ERR_MAGIC;
    const uint32_t size = be32(patch + 8);
    if (!orig || size != orig_size || orig_size < 3 || !out || out_cap < orig_size) return KD_ERR_SIZE;
    if (orig[0] != patch[5] || orig[1] != patch[6] || orig[2] != patch[7]) return KD_ERR_LANG;
    if (!expect_orig || memcmp(patch + 12, expect_orig, 32)) return KD_ERR_ORIGINAL;
    if (!expect_new || memcmp(patch + 44, expect_new, 32)) return KD_ERR_RESULT_NAME;
    lc_sha256(orig, orig_size, sha);
    if (memcmp(sha, expect_orig, 32)) return KD_ERR_ORIGINAL;
    memcpy(out, orig, orig_size);
    const uint32_t count = be32(patch + 76);
    size_t at = KD_HEAD_SIZE;                    /* invariant: at <= patch_size */
    uint64_t prev = 0;                           /* end of the last piece */
    for (uint32_t i = 0; i < count; i++) {       /* each piece eats >= 9 bytes, so a huge count ends at the patch end */
        if (patch_size - at < 8) return KD_ERR_PIECE;
        const uint32_t pos = be32(patch + at), len = be32(patch + at + 4);
        at += 8;
        if (!len || pos < prev || (uint64_t)pos + len > size || patch_size - at < len) return KD_ERR_PIECE;
        for (uint32_t j = 0; j < len; j++) out[pos + j] ^= patch[at + j];
        at += len;
        prev = (uint64_t)pos + len;
    }
    if (at != patch_size) return KD_ERR_TRAILING;
    lc_sha256(out, orig_size, sha);
    if (memcmp(sha, expect_new, 32)) return KD_ERR_RESULT;
    return KD_OK;
}

kd_err kd_apply(const uint8_t *patch, size_t patch_size, const uint8_t *orig, size_t orig_size, uint8_t *out, size_t out_cap,
                const uint8_t expect_orig[32], const uint8_t expect_new[32])
{
    if (!out) out_cap = 0;
    /* In place (out == orig) would be a memcpy onto itself, and the error path would wipe the console's original. */
    if (overlaps(out, out_cap, patch, patch_size) || overlaps(out, out_cap, orig, orig_size)) return KD_ERR_OVERLAP;
    const kd_err e = apply(patch, patch_size, orig, orig_size, out, out_cap, expect_orig, expect_new);
    if (e != KD_OK && out_cap) memset(out, 0, out_cap);   /* every error, early ones too: nothing usable is left in out */
    return e;
}
