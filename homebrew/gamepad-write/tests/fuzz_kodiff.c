/*
 * Fuzzer for kd_apply (core/kodiff.c). Every call is compared with a reference applier written from the
 * KOGP 1 description below, independent of kodiff.c:
 *   - the error code must be the reference's (same order of checks as documented in kodiff.h/kodiff.c);
 *   - on KD_OK, out[0..orig_size) must be the reference result and out[orig_size..out_cap) untouched;
 *   - on any error but KD_ERR_OVERLAP, out[0..out_cap) must be all zero; on KD_ERR_OVERLAP nothing may change;
 *   - patch and orig are never written; every buffer is an exact-size heap block, so ASan sees any stray access.
 *
 * KOGP 1 (big endian): "KOGP", u8 1, u8 lang, u16 version, u32 size, sha256(original), sha256(result), u32 count,
 * then count pieces of u32 pos, u32 len, len XOR bytes; len > 0, pieces in ascending order, not overlapping
 * (touching is fine), inside the file, and nothing after the last piece.
 *
 * Standalone (gcc or clang):  fuzz_kodiff [-n ITER] [-t SECONDS] [-s SEED] [FILE...]
 * libFuzzer (clang):          -DFUZZ_LIBFUZZER -fsanitize=fuzzer,address,undefined
 */
#include "kodiff.h"

#include "fuzz_common.h"

#define N_ERR ((int)KD_ERR_OVERLAP + 1)
static long g_hits[N_ERR];

/* ---------------------------------------------------------------- reference */

/* The piece rules only (patch_size >= 80). res (orig_size bytes) gets the XOR result when the pieces are valid. */
static kd_err ref_pieces(const uint8_t *p, size_t ps, const uint8_t *orig, size_t os, uint8_t *res)
{
    const uint64_t count = get_be32(p + 76);
    uint64_t at = 80, end_prev = 0;
    if (os) memcpy(res, orig, os);
    for (uint64_t i = 0; i < count; i++) {
        if (at + 8u > ps) return KD_ERR_PIECE;
        const uint64_t pos = get_be32(p + at), len = get_be32(p + at + 4u);
        at += 8u;
        if (len == 0 || pos < end_prev || pos + len > os || at + len > ps) return KD_ERR_PIECE;
        for (uint64_t j = 0; j < len; j++) res[pos + j] ^= p[at + j];
        at += len;
        end_prev = pos + len;
    }
    return at == ps ? KD_OK : KD_ERR_TRAILING;
}

static kd_err ref_apply(const uint8_t *p, size_t ps, const uint8_t *orig, size_t os, int out_ok,
                        const uint8_t *eo, const uint8_t *en, uint8_t *res)
{
    uint8_t sha[32];
    if (!p || ps < 80u) return KD_ERR_SHORT;
    if (p[0] != 'K' || p[1] != 'O' || p[2] != 'G' || p[3] != 'P' || p[4] != 1u) return KD_ERR_MAGIC;
    if (!orig || os < 3u || get_be32(p + 8) != os || !out_ok) return KD_ERR_SIZE;
    if (p[5] != orig[0] || p[6] != orig[1] || p[7] != orig[2]) return KD_ERR_LANG;
    if (!eo || memcmp(p + 12, eo, 32)) return KD_ERR_ORIGINAL;
    if (!en || memcmp(p + 44, en, 32)) return KD_ERR_RESULT_NAME;
    lc_sha256(orig, os, sha);
    if (memcmp(sha, eo, 32)) return KD_ERR_ORIGINAL;
    const kd_err e = ref_pieces(p, ps, orig, os, res);
    if (e != KD_OK) return e;
    lc_sha256(res, os, sha);
    return memcmp(sha, en, 32) ? KD_ERR_RESULT : KD_OK;
}

/* ---------------------------------------------------------------- one checked call */

enum { OUT_NORMAL, OUT_SHORT, OUT_NULL, OUT_ON_ORIG, OUT_ON_PATCH };

static void check_case(const uint8_t *patch, size_t ps, const uint8_t *orig, size_t os, int orig_null,
                       int out_mode, size_t extra, const uint8_t *eo, const uint8_t *en)
{
    uint8_t *P = patch ? heap_copy(patch, ps) : NULL;
    uint8_t *O = orig_null ? NULL : heap_copy(orig, os);
    uint8_t *res = xmalloc(os);
    uint8_t *out = NULL, *arena = NULL;      /* arena: one block holding out and an input (P or O) */
    size_t cap = os + extra, arena_len = 0;

    if ((out_mode == OUT_ON_ORIG && O && os) || (out_mode == OUT_ON_PATCH && P && ps)) {
        uint8_t **in = out_mode == OUT_ON_ORIG ? &O : &P;
        const size_t in_len = out_mode == OUT_ON_ORIG ? os : ps;
        const size_t shift = rnd_below((uint32_t)in_len);  /* out starts inside the input */
        arena_len = shift + cap > in_len ? shift + cap : in_len;
        arena = xmalloc(arena_len);
        memset(arena, 0xAA, arena_len);
        memcpy(arena, *in, in_len);
        free(*in);
        *in = arena;
        out = arena + shift;
    } else if (out_mode != OUT_NULL) {
        if (out_mode == OUT_SHORT && os) cap = os - 1u - rnd_below((uint32_t)(os < 8u ? os : 8u));
        out = xmalloc(cap);
        memset(out, 0xAA, cap ? cap : 1u);
    }
    const int overlap = arena && cap > 0;

    /* snapshots of every input byte, to prove that nothing but out is written */
    uint8_t *snapP = P ? heap_copy(P, ps) : NULL, *snapO = O ? heap_copy(O, os) : NULL;
    uint8_t *snapA = arena ? heap_copy(arena, arena_len) : NULL;

    const kd_err e = kd_apply(P, ps, O, os, out, cap, eo, en);
    const kd_err r = overlap ? KD_ERR_OVERLAP : ref_apply(P, ps, O, os, out != NULL && cap >= os, eo, en, res);
    if (e != r)
        FUZZ_FAIL("kd_apply %s, reference %s (patch %zu bytes, orig %zu, cap %zu, mode %d)", kd_err_name(e), kd_err_name(r), ps, os, cap, out_mode);
    if ((unsigned)e < (unsigned)N_ERR) g_hits[e]++;

    if (overlap) {
        if (memcmp(arena, snapA, arena_len)) FUZZ_FAIL("KD_ERR_OVERLAP but the buffers changed");
    } else {
        if (P && memcmp(P, snapP, ps)) FUZZ_FAIL("patch written");
        if (O && memcmp(O, snapO, os)) FUZZ_FAIL("orig written");
        if (e == KD_OK) {
            if (memcmp(out, res, os)) FUZZ_FAIL("KD_OK but out is not the reference result");
            for (size_t i = os; i < cap; i++) if (out[i] != 0xAA) FUZZ_FAIL("KD_OK but out written past orig_size at %zu", i);
        } else if (out) {
            for (size_t i = 0; i < cap; i++) if (out[i]) FUZZ_FAIL("%s but out[%zu] = 0x%02X (not cleared)", kd_err_name(e), i, out[i]);
        }
    }
    free(snapP); free(snapO); free(snapA);
    if (arena) { if (P != arena) free(P); if (O != arena) free(O); free(arena); }
    else { free(P); free(O); free(out); }
    free(res);
}

/* ---------------------------------------------------------------- libFuzzer entry */

/*
 * Input: byte 0 options, bytes 1-2 the original's length (mod what is left), then the original, then the patch.
 * Options make the deep paths reachable: 1 fill the head from the original, 2 expect the original's real hash,
 * 4 name the reference result as the expected result, 8/16 out mode.
 */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 3) return 0;
    const uint8_t opt = data[0];
    const size_t rest = size - 3;
    const size_t os = ((size_t)data[1] << 8 | data[2]) % (rest + 1u);
    const uint8_t *orig = data + 3;
    size_t ps = rest - os;
    uint8_t *p = xmalloc(ps > 80u ? ps : 80u);
    memcpy(p, data + 3 + os, ps);
    uint8_t eo[32], en[32], *res = xmalloc(os);
    lc_sha256(orig, os, eo);
    memset(en, 0, 32);
    if ((opt & 1u) && ps >= 80u && os >= 3u) {
        memcpy(p, "KOGP", 4); p[4] = 1; memcpy(p + 5, orig, 3); wr_be32(p + 8, (uint32_t)os);
    }
    if ((opt & 2u) && ps >= 80u) memcpy(p + 12, eo, 32);
    if ((opt & 4u) && ps >= 80u && ref_pieces(p, ps, orig, os, res) == KD_OK) { lc_sha256(res, os, en); memcpy(p + 44, en, 32); }
    else if (ps >= 80u) memcpy(en, p + 44, 32);
    check_case(p, ps, orig, os, 0, (opt >> 3) % 5, (opt >> 6) & 3u, eo, en);
    free(p);
    free(res);
    return 0;
}

#ifndef FUZZ_LIBFUZZER
/* ---------------------------------------------------------------- generator */

typedef struct piece { uint32_t pos, len; const uint8_t *x; } piece;

/* Pieces where a and b differ, gaps up to `join` bytes joined (as ko_regions.py does with 32). */
static size_t diff_pieces(const uint8_t *a, const uint8_t *b, size_t n, size_t join, piece *pc, uint8_t *pool)
{
    size_t i = 0, k = 0, used = 0;
    while (i < n) {
        if (a[i] == b[i]) { i++; continue; }
        size_t s = i, last = i;
        while (i < n && i - last <= join) { if (a[i] != b[i]) last = i; i++; }
        pc[k].pos = (uint32_t)s;
        pc[k].len = (uint32_t)(last + 1u - s);
        pc[k].x = pool + used;
        for (size_t j = s; j <= last; j++) pool[used++] = a[j] ^ b[j];
        i = last + 1u;
        k++;
    }
    return k;
}

/* Patch bytes from a head (80 bytes) and pieces; the count field is the real count. field_off gets the offset of each piece head. */
static size_t emit(uint8_t *p, const uint8_t head[80], const piece *pc, size_t k, uint32_t *field_off)
{
    size_t at = 80;
    memcpy(p, head, 80);
    wr_be32(p + 76, (uint32_t)k);
    for (size_t i = 0; i < k; i++) {
        if (field_off) field_off[i] = (uint32_t)at;
        wr_be32(p + at, pc[i].pos);
        wr_be32(p + at + 4, pc[i].len);
        at += 8;
        if (pc[i].len) memcpy(p + at, pc[i].x, pc[i].len);
        at += pc[i].len;
    }
    return at;
}

static uint8_t g_zero[4096];
static long g_rehashed_ok;

static void fuzz_generate(void)
{
    /* original and result */
    size_t os;
    switch (rnd_below(20)) {
    case 0: os = rnd_below(4); break;                         /* 0..3: below and at the 3-byte minimum */
    case 1: case 2: os = 2000u + rnd_below(60000); break;
    default: os = 3u + rnd_below(1500); break;
    }
    uint8_t *a = xmalloc(os), *b = xmalloc(os);
    for (size_t i = 0; i < os; i++) a[i] = (uint8_t)rnd64();
    memcpy(b, a, os);
    const uint32_t edits = chance(10) ? 0u : 1u + rnd_below(12);
    for (uint32_t k = 0; k < edits && os; k++) {
        const size_t at = chance(8) ? rnd_below(3) : rnd_below((uint32_t)os);
        const size_t len = 1u + rnd_below(chance(4) ? 200 : 8);
        for (size_t j = at; j < at + len && j < os; j++) b[j] = (uint8_t)rnd64();
    }
    if (chance(30) && os) memset(b, 0, os);                   /* everything changed */

    uint8_t eo[32], en[32];
    lc_sha256(a, os, eo);
    lc_sha256(b, os, en);
    uint8_t head[80];
    memcpy(head, "KOGP", 4);
    head[4] = 1;
    for (int i = 0; i < 3; i++) head[5 + i] = (size_t)i < os ? a[i] : 0u;
    wr_be32(head + 8, (uint32_t)os);
    memcpy(head + 12, eo, 32);
    memcpy(head + 44, en, 32);

    /* pieces, and structural changes on the piece list */
    const size_t maxk = os + 16u;
    piece *pc = xmalloc(sizeof *pc * maxk);
    uint8_t *pool = xmalloc(os + 1u);
    size_t k = diff_pieces(a, b, os, rnd_below(41), pc, pool);
    const uint32_t nstruct = chance(3) ? 1u + rnd_below(3) : 0u;
    for (uint32_t s = 0; s < nstruct && k + 2u < maxk; s++) {
        const size_t i = k ? rnd_below((uint32_t)k) : 0u;
        switch (rnd_below(8)) {
        case 0:  /* swap two neighbours: same XOR result, wrong order -> must be refused */
            if (k >= 2u) { const size_t j = i + 1u < k ? i + 1u : i - 1u; const piece t = pc[i]; pc[i] = pc[j]; pc[j] = t; }
            break;
        case 1:  /* insert an empty piece: same result, refused */
            memmove(pc + i + 1u, pc + i, sizeof *pc * (k - i));
            pc[i].len = 0; pc[i].pos = i < k && k ? pc[i + 1u].pos : (uint32_t)os; pc[i].x = g_zero;
            k++;
            break;
        case 2:  /* split a piece in two touching pieces: same result, valid */
            if (k && pc[i].len >= 2u) {
                memmove(pc + i + 1u, pc + i, sizeof *pc * (k - i));
                const uint32_t cut = 1u + rnd_below(pc[i].len - 1u);
                pc[i].len = cut;
                pc[i + 1u].pos += cut; pc[i + 1u].len -= cut; pc[i + 1u].x += cut;
                k++;
            }
            break;
        case 3:  /* an all-zero piece overlapping the next: same result, refused */
            if (k && pc[i].len <= sizeof g_zero) {
                memmove(pc + i + 1u, pc + i, sizeof *pc * (k - i));
                pc[i + 1u].pos = pc[i].pos + rnd_below(pc[i].len);
                pc[i + 1u].len = 1u + rnd_below(pc[i].len);
                pc[i + 1u].x = g_zero;
                const piece t = pc[i]; pc[i] = pc[i + 1u]; pc[i + 1u] = t;   /* the zero piece first, the real one overlaps it */
                if (pc[i].pos > pc[i + 1u].pos) { const piece u = pc[i]; pc[i] = pc[i + 1u]; pc[i + 1u] = u; }
                k++;
            }
            break;
        case 4:  /* zero piece at the very end, past the end, or at the last byte */
            if (os && os <= sizeof g_zero) {
                pc[k].pos = (uint32_t)(os - rnd_below((uint32_t)(os < 4u ? os : 4u)));
                pc[k].len = 1u + rnd_below(4);
                pc[k].x = g_zero;
                if (!k || pc[k].pos >= pc[k - 1u].pos + pc[k - 1u].len) k++;
            }
            break;
        case 5:  /* shift a piece by one: another result */
            if (k) pc[i].pos += chance(2) ? 1u : (uint32_t)-1;
            break;
        case 6:  /* drop a piece: another result (or the same, if it was all zero) */
            if (k) { memmove(pc + i, pc + i + 1u, sizeof *pc * (k - i - 1u)); k--; }
            break;
        default: /* huge len / pos */
            if (k) { if (chance(2)) pc[i].len = interesting32(pc[i].len); else pc[i].pos = interesting32(pc[i].pos); if (pc[i].len > os) pc[i].len = (uint32_t)(os ? os : 1u); pc[i].x = pool; }
            break;
        }
    }
    size_t cap_patch = 80u;
    for (size_t i = 0; i < k; i++) cap_patch += 8u + pc[i].len;
    cap_patch += 64u;
    uint8_t *p = xmalloc(cap_patch);
    uint32_t *fo = xmalloc(sizeof *fo * (k + 1u));
    size_t ps = emit(p, head, pc, k, fo);

    /* byte-level damage */
    const uint32_t nbyte = chance(2) ? 0u : 1u + rnd_below(3);
    for (uint32_t s = 0; s < nbyte; s++) {
        switch (rnd_below(9)) {
        case 0: if (ps) p[rnd_below((uint32_t)ps)] ^= (uint8_t)(1u << rnd_below(8)); break;
        case 1: if (ps) p[rnd_below((uint32_t)ps)] = (uint8_t)rnd64(); break;
        case 2: if (k) { const uint32_t f = fo[rnd_below((uint32_t)k)] + (chance(2) ? 4u : 0u); wr_be32(p + f, interesting32(get_be32(p + f))); } break;
        case 3: wr_be32(p + 76, interesting32((uint32_t)k)); break;
        case 4: ps = rnd_below((uint32_t)ps + 1u); break;                                         /* cut */
        case 5: { const size_t add = 1u + rnd_below(40); if (ps + add <= cap_patch) { for (size_t i = 0; i < add; i++) p[ps + i] = (uint8_t)rnd64(); ps += add; } } break;
        case 6: p[rnd_below(8)] ^= (uint8_t)(1u + rnd_below(255)); break;                          /* magic, version, lang */
        case 7: wr_be32(p + 8, interesting32((uint32_t)os)); break;                                /* size field */
        default: p[12 + rnd_below(64)] ^= 1u; break;                                               /* a hash in the head */
        }
    }

    /* Often name the result the pieces really make, so that structurally valid patches reach KD_OK
     * and the XOR itself is compared byte by byte with the reference. */
    if (ps >= 80u && chance(2)) {
        uint8_t *res = xmalloc(os);
        if (ref_pieces(p, ps, a, os, res) == KD_OK) {
            lc_sha256(res, os, en);
            memcpy(p + 44, en, 32);
            g_rehashed_ok++;
        }
        free(res);
    }

    /* what the caller passes */
    uint8_t wrong[32];
    memset(wrong, 0x5A, sizeof wrong);
    const uint8_t *peo = eo, *pen = en;
    int orig_null = 0;
    switch (rnd_below(24)) {
    case 0: peo = wrong; break;
    case 1: pen = wrong; break;
    case 2: peo = NULL; break;
    case 3: pen = NULL; break;
    case 4: if (os > 3u) a[3u + rnd_below((uint32_t)os - 3u)] ^= 1u; break;   /* console file is not the known one */
    case 5: orig_null = 1; break;
    default: break;
    }
    int mode = OUT_NORMAL;
    switch (rnd_below(16)) {
    case 0: mode = OUT_SHORT; break;
    case 1: mode = OUT_NULL; break;
    case 2: mode = OUT_ON_ORIG; break;
    case 3: mode = OUT_ON_PATCH; break;
    default: break;
    }
    check_case(chance(200) ? NULL : p, ps, a, os, orig_null, mode, chance(2) ? 0u : rnd_below(17), peo, pen);

    free(fo); free(p); free(pool); free(pc); free(a); free(b);
}

static long fuzz_default_iterations(void) { return 50000; }

static void fuzz_report(int iterations)
{
    printf("kd_apply results:");
    for (int i = 0; i < N_ERR; i++) printf(" %s=%ld", kd_err_name((kd_err)i), g_hits[i]);
    printf(" (rehashed to a valid result: %ld)\n", g_rehashed_ok);
    /* A default-size run must have reached every result, or the generator has rotted. */
    if (iterations >= 20000)
        for (int i = 0; i < N_ERR; i++)
            if (!g_hits[i]) FUZZ_FAIL("no case ended in %s", kd_err_name((kd_err)i));
}
#endif
