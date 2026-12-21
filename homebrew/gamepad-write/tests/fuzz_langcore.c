/*
 * Fuzzer for lc_check_file and lc_check_against_original_ex (core/langcore.c).
 *
 * lc_check_file: synthetic valid files (fuzz_common.h) get random damage (bits, TOC fields, counts, ids,
 * overlaps, sizes), and most of the time their CRCs are fixed again so that the checks behind the CRCs are
 * reached. The result must be LC_OK exactly when the reference validator (occupancy map, written from the
 * format) says valid; the same with out == NULL; on LC_OK the filled-in lc_file_info must match the file.
 *
 * lc_check_against_original_ex: a valid original and a changed copy (pixels, palettes, and forbidden bytes:
 * gaps, entry edges, CRC-slot neighbours, header, TOC, non-picture entries), CRCs fixed. LC_OK exactly when
 * every differing byte is a picture pixel, a CRC slot, or (with LC_CMP_PALETTE only) a palette byte; on
 * LC_OK the changed ids must be the pictures with a differing byte, in TOC order; on a DIFF error the
 * reported offset must be a differing byte that is not allowed.
 *
 * Standalone (gcc or clang):  fuzz_langcore [-n ITER] [-t SECONDS] [-s SEED] [FILE...]
 * libFuzzer (clang):          -DFUZZ_LIBFUZZER -fsanitize=fuzzer,address,undefined
 */
#define FUZZ_WANT_LANGFILE 1
#include "fuzz_common.h"

static long g_file_hits[LC_ERR__COUNT];
static long g_diff_hits[LC_ERR__COUNT];

/* ---------------------------------------------------------------- lc_check_file against the reference */

static void check_file(const uint8_t *data, size_t size)
{
    uint8_t *F = heap_copy(data, size);
    lc_file_info *info = xmalloc(sizeof *info);
    const lc_err e1 = lc_check_file(F, size, info);
    const lc_err e2 = lc_check_file(F, size, NULL);
    const int r = ref_valid(F, size);
    if (e1 != e2) FUZZ_FAIL("lc_check_file %s with info, %s without", lc_err_name(e1), lc_err_name(e2));
    if ((e1 == LC_OK) != r) FUZZ_FAIL("lc_check_file %s, reference says %s (size %zu)", lc_err_name(e1), r ? "valid" : "invalid", size);
    if ((unsigned)e1 < (unsigned)LC_ERR__COUNT) g_file_hits[e1]++;
    if (memcmp(F, data, size)) FUZZ_FAIL("lc_check_file wrote its input");
    if (e1 == LC_OK) {
        const uint8_t *img = F + 16;
        const uint32_t isz = (uint32_t)(size - 16u), cnt = get_le32(img + 0x5000);
        if (info->lang != F[0] || info->version != (uint16_t)(F[1] << 8 | F[2])) FUZZ_FAIL("info lang/version");
        if (info->image_size != isz || info->block_count != (isz + 4095u) / 4096u) FUZZ_FAIL("info image size / blocks");
        if (info->toc_count != cnt || info->data_base != 0x5004u + 24u * cnt) FUZZ_FAIL("info TOC count / data base");
        if (info->bad_block != LC_NO_BLOCK || info->bad_entry != UINT32_MAX) FUZZ_FAIL("info bad_* set on LC_OK");
        for (uint32_t i = 0; i < cnt; i++) {
            const uint8_t *p = img + 0x5004 + 24u * i;
            const lc_toc_entry *t = &info->entries[i];
            if (t->id != get_le32(p) || t->off != get_le32(p + 4) || t->size != get_le32(p + 8) || t->a != get_le32(p + 12) ||
                t->b != get_le32(p + 16) || t->c != get_le32(p + 20))
                FUZZ_FAIL("info entry %u differs from the TOC", i);
        }
    } else if (e1 == LC_ERR_CRC_BLOCK && (info->bad_block == 0 || info->bad_block == LC_NO_BLOCK || info->bad_block >= info->block_count)) {
        FUZZ_FAIL("LC_ERR_CRC_BLOCK with bad_block %u of %u", info->bad_block, info->block_count);
    } else if (e1 == LC_ERR_CRC_BLOCK0 && info->bad_block != 0) {
        FUZZ_FAIL("LC_ERR_CRC_BLOCK0 with bad_block %u", info->bad_block);
    }
    free(info);
    free(F);
}

/* ---------------------------------------------------------------- against the original */

static int is_diff_err(lc_err e)
{
    return e == LC_ERR_DIFF_SIZE || e == LC_ERR_DIFF_HEADER || e == LC_ERR_DIFF_TOC || e == LC_ERR_DIFF_PALETTE ||
           e == LC_ERR_DIFF_ENTRY || e == LC_ERR_DIFF_OUTSIDE;
}

static void check_pair(const uint8_t *orig, size_t os, const uint8_t *nw, size_t ns, unsigned flags)
{
    uint8_t *O = heap_copy(orig, os), *N = heap_copy(nw, ns);
    lc_diff *d = xmalloc(sizeof *d);
    const lc_err e = lc_check_against_original_ex(O, os, N, ns, flags, d);
    const lc_err e0 = lc_check_against_original_ex(O, os, N, ns, flags, NULL);
    if (e != e0) FUZZ_FAIL("against_original %s with out, %s without", lc_err_name(e), lc_err_name(e0));
    if (!flags && lc_check_against_original(O, os, N, ns, NULL) != e) FUZZ_FAIL("against_original and _ex(0) differ");
    if ((unsigned)e < (unsigned)LC_ERR__COUNT) g_diff_hits[e]++;

    uint8_t *kind = NULL;
    uint32_t *owner = NULL;
    const int ro = ref_valid_ex(O, os, &kind, &owner);
    if (!ro) {
        if (e != LC_ERR_ORIGINAL_INVALID) FUZZ_FAIL("original invalid for the reference, got %s", lc_err_name(e));
    } else if (!ref_valid(N, ns)) {
        if (e != LC_ERR_NEW_INVALID) FUZZ_FAIL("new file invalid for the reference, got %s", lc_err_name(e));
    } else if (os != ns) {
        if (e != LC_ERR_DIFF_SIZE) FUZZ_FAIL("sizes differ, got %s", lc_err_name(e));
    } else {
        const uint8_t *io = O + 16, *in = N + 16;
        const uint32_t isz = (uint32_t)(os - 16u), cnt = get_le32(io + 0x5000);
        int ok = memcmp(O, N, 16) == 0;
        uint8_t changed[LC_TOC_MAX_ENTRIES] = {0};
        for (uint32_t i = 0; i < isz; i++) {
            if (io[i] == in[i]) continue;
            const uint8_t k = kind[i];
            if (k == 1u || (k == 2u && (flags & LC_CMP_PALETTE))) changed[owner[i]] = 1;
            else if (k != 3u) ok = 0;
        }
        if ((e == LC_OK) != ok) FUZZ_FAIL("against_original %s, reference says %s (flags %u)", lc_err_name(e), ok ? "allowed" : "forbidden", flags);
        if (e == LC_OK) {
            uint32_t m = 0;
            for (uint32_t i = 0; i < cnt; i++) {
                if (!changed[i]) continue;
                if (m >= d->changed_count || d->changed_ids[m] != get_le32(io + 0x5004 + 24u * i)) FUZZ_FAIL("changed ids differ at %u", m);
                m++;
            }
            if (m != d->changed_count) FUZZ_FAIL("changed_count %u, reference %u", d->changed_count, m);
        } else {
            if (!is_diff_err(e)) FUZZ_FAIL("both files valid but got %s", lc_err_name(e));
            if (e == LC_ERR_DIFF_HEADER) {
                if (!memcmp(O, N, 16)) FUZZ_FAIL("LC_ERR_DIFF_HEADER with equal headers");
            } else {
                const uint32_t off = d->first_bad_offset;
                if (off >= isz || io[off] == in[off]) FUZZ_FAIL("%s at offset %u, which does not differ", lc_err_name(e), off);
                if (kind[off] == 1u || kind[off] == 3u || (kind[off] == 2u && (flags & LC_CMP_PALETTE)))
                    FUZZ_FAIL("%s at offset %u, which may differ (kind %u)", lc_err_name(e), off, kind[off]);
            }
        }
    }
    free(kind);
    free(owner);
    free(d);
    free(O);
    free(N);
}

/* ---------------------------------------------------------------- libFuzzer entry */

/*
 * Input: byte 0 options (1 fix CRCs, 2 fix the header size, 4 also compare with a copy that differs in
 * byte 1+ (data[1] % size)), then the file.
 */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 2) return 0;
    const uint8_t opt = data[0];
    const size_t n = size - 2u;
    uint8_t *f = heap_copy(data + 2, n);
    if (n >= 16u) t_fix_file(f, n, (opt & 2u) != 0);
    if (!(opt & 1u)) memcpy(f, data + 2, n);
    check_file(f, n);
    if ((opt & 4u) && n) {
        uint8_t *g = heap_copy(f, n);
        g[data[1] % n] ^= (uint8_t)(opt | 1u);
        if (n >= 16u) t_fix_file(g, n, 0);
        check_pair(f, n, g, n, opt & 8u ? LC_CMP_PALETTE : 0u);
        free(g);
    }
    free(f);
    return 0;
}

#ifndef FUZZ_LIBFUZZER
/* ---------------------------------------------------------------- generator */

static uint32_t toc_count_of(const uint8_t *f, size_t size) { return size >= 16u + 0x5004u ? get_le32(f + 16 + 0x5000) : 0u; }

static uint8_t *toc_field(uint8_t *f, uint32_t i, uint32_t field) { return f + 16 + 0x5004 + 24u * i + 4u * field; }

/* Damage aimed at lc_check_file. May reallocate *pf; returns the new size. */
static size_t damage_file(uint8_t **pf, size_t size)
{
    uint8_t *f = *pf;
    const uint32_t cnt = toc_count_of(f, size);
    /* TOC records that lie inside the file (the file may have been cut by an earlier damage) */
    const uint32_t room = size >= 16u + 0x5004u ? (uint32_t)((size - 16u - 0x5004u) / 24u) : 0u;
    const uint32_t real = cnt <= 256u ? (cnt < room ? cnt : room) : 0u;
    switch (rnd_below(10)) {
    case 0: if (size) f[rnd_below((uint32_t)size)] ^= (uint8_t)(1u << rnd_below(8)); break;
    case 1: if (size >= 16u) f[rnd_below(16)] ^= (uint8_t)(1u + rnd_below(255)); break;
    case 2: if (real) { uint8_t *p = toc_field(f, rnd_below(real), rnd_below(6)); wr_le32(p, interesting32(get_le32(p))); } break;
    case 3:  /* count: around the real one, around the 256 limit, or anything */
        if (size >= 16u + 0x5004u) {
            static const uint32_t lim[] = {0u, 1u, 255u, 256u, 257u, 258u};
            const uint32_t v = chance(3) ? lim[rnd_below(6)] : chance(2) ? interesting32(cnt) : cnt + (chance(2) ? 1u : (uint32_t)-1);
            wr_le32(f + 16 + 0x5000, v);
        }
        break;
    case 4:  /* ids: picture flag on/off, or a copy of another id */
        if (real) {
            uint8_t *p = toc_field(f, rnd_below(real), 0);
            if (chance(2)) p[3] ^= 0x80u ^ (uint8_t)(chance(2) ? 0x01u : 0u);
            else wr_le32(p, get_le32(toc_field(f, rnd_below(real), 0)));
        }
        break;
    case 5:  /* move an entry onto another one, partly or exactly */
        if (real >= 2u) {
            const uint32_t i = rnd_below(real), j = rnd_below(real);
            const uint32_t off = get_le32(toc_field(f, i, 1)), sz = get_le32(toc_field(f, i, 2));
            const uint32_t szj = get_le32(toc_field(f, j, 2));
            uint32_t v;
            switch (rnd_below(4)) {
            case 0: v = off + sz - 1u; break;                    /* j starts on i's last byte: one shared byte */
            case 1: v = off + sz; break;                         /* j starts right after i: fine */
            case 2: v = off + 1u - szj; break;                   /* j ends on i's first byte: one shared byte */
            default: v = off + (sz ? rnd_below(sz + 1u) : 0u) - (chance(4) ? 1u : 0u); break;
            }
            wr_le32(toc_field(f, j, 1), v);
        }
        break;
    case 6: {  /* new size: cut or grow (tail bytes random) */
        static const uint32_t marks[] = {0u, 15u, 16u, 17u, 16u + 0x5003u, 16u + 0x5004u, 16u + 0x5005u, 16u + 0x6804u};
        size_t ns = chance(3) ? marks[rnd_below(8)] : (chance(2) ? rnd_below((uint32_t)size + 1u) : size + 1u + rnd_below(9000));
        if (ns > size && ns < 16u) ns = size;
        uint8_t *g = xmalloc(ns);
        memcpy(g, f, ns < size ? ns : size);
        for (size_t i = size; i < ns; i++) g[i] = (uint8_t)rnd64();
        if (ns >= 16u && !chance(4)) wr_be32(g + 12, (uint32_t)(ns - 16u));
        free(f);
        *pf = g;
        return ns;
    }
    case 7:
        if (chance(2)) { if (size >= 20u) f[16 + rnd_below(4)] ^= (uint8_t)(1u + rnd_below(255)); }   /* image magic */
        else if (real && size >= 16u + 0x5004u) {      /* an entry ending at the image end, one past it, or two past it */
            const uint32_t i = rnd_below(real), isz = (uint32_t)(size - 16u), base = 0x5004u + 24u * cnt;
            wr_le32(toc_field(f, i, 1), isz - base - get_le32(toc_field(f, i, 2)) + rnd_below(3));
        }
        break;
    case 8:  /* picture dimensions; sometimes keep the size consistent */
        if (real) {
            const uint32_t i = rnd_below(real);
            const uint32_t b = chance(3) ? interesting32(1024u) : 1u + rnd_below(64), c = chance(3) ? interesting32(1u) : 1u + rnd_below(64);
            wr_le32(toc_field(f, i, 4), b);
            wr_le32(toc_field(f, i, 5), c);
            if (chance(2)) wr_le32(toc_field(f, i, 2), 1024u + b * c);
            if (chance(4)) wr_le32(toc_field(f, i, 3), interesting32(8u));
        }
        break;
    default: if (size > 16u + 0x5004u) f[16 + 0x5000 + rnd_below((uint32_t)(size - 16u - 0x5000u < 0x1804u ? size - 16u - 0x5000u : 0x1804u))] ^= (uint8_t)(1u + rnd_below(255)); break;
    }
    return size;
}

/* One image offset of the wanted kind (see ref_valid_ex), or UINT32_MAX. */
static uint32_t pick_kind(const uint8_t *kind, uint32_t isz, uint8_t want)
{
    for (int t = 0; t < 64; t++) { const uint32_t i = rnd_below(isz); if (kind[i] == want) return i; }
    for (uint32_t i = rnd_below(isz), n = 0; n < isz; n++, i = (i + 1u) % isz) if (kind[i] == want) return i;
    return UINT32_MAX;
}

/* An offset at the edge of two kinds (entry starts/ends, gaps), or UINT32_MAX. */
static uint32_t pick_edge(const uint8_t *kind, uint32_t isz)
{
    for (int t = 0; t < 4096; t++) {
        const uint32_t i = 0x5004u + rnd_below(isz - 0x5005u);
        if (kind[i] != kind[i + 1u]) return chance(2) ? i : i + 1u;
    }
    return UINT32_MAX;
}

static void gen_pair(void)
{
    uint8_t *o;
    const size_t os = gen_file(&o, 1u + rnd_below(chance(10) ? 256 : 12), chance(5) ? 160u : 40u, chance(4) ? 0u : 6000u);
    uint8_t *kind = NULL;
    uint32_t *owner = NULL;
    if (!ref_valid_ex(o, os, &kind, &owner)) FUZZ_FAIL("generator made an invalid file");
    const uint32_t isz = (uint32_t)(os - 16u);
    size_t ns = os;
    uint8_t *n = heap_copy(o, os);
    const uint32_t changes = 1u + rnd_below(4);
    for (uint32_t c = 0; c < changes; c++) {
        uint32_t at = UINT32_MAX;
        switch (rnd_below(14)) {
        case 0: case 1: case 2: case 12: at = pick_kind(kind, isz, 1u); break; /* pixels: allowed */
        case 13: at = pick_kind(kind, isz, 4u); break;                         /* a non-picture entry */
        case 3: at = pick_kind(kind, isz, 2u); break;                          /* palette: only with the flag */
        case 4: at = pick_edge(kind, isz); break;                              /* an entry's first/last byte or its neighbour */
        case 5: at = pick_kind(kind, isz, 0u); break;                          /* fixed: gap, TOC, non-picture entry, ... */
        case 6: at = 0x10u + rnd_below(16); break;                             /* around the slots of blocks 1-4 */
        case 7: { const uint32_t nb = (isz + 4095u) / 4096u; at = 0x1000u + 4u * (nb - 5u) - 4u + rnd_below(8); } break; /* end of the slot table */
        case 8: at = 0xFF8u + rnd_below(8); break;                             /* around block 0's slot */
        case 9: n[rnd_below(16)] ^= (uint8_t)(1u + rnd_below(255)); break;     /* file header */
        case 10: at = 0x5000u + rnd_below(4u + 24u * get_le32(o + 16 + 0x5000)); break;  /* TOC */
        default: if (chance(8)) { ns = os + (chance(2) ? 4096u : 1u); uint8_t *g = xmalloc(ns); memcpy(g, n, os); memset(g + os, 0, ns - os); free(n); n = g; } break;
        }
        if (at != UINT32_MAX && at < isz) n[16 + at] ^= (uint8_t)(1u + rnd_below(255));
    }
    if (!chance(10)) t_fix_file(n, ns, ns != os);
    if (chance(30)) { o[16 + 0x5000 + rnd_below(4)] ^= 1u; t_fix_file(o, os, 0); }   /* broken original */
    check_pair(o, os, n, ns, chance(2) ? LC_CMP_PALETTE : 0u);
    free(kind);
    free(owner);
    free(n);
    free(o);
}

/* Block-count limit: 2053 blocks is the most a valid file may have. Done once per run (8 MiB files). */
static void block_limit_cases(void)
{
    static const uint32_t sizes[] = {2052u * 4096u + 1u, 2053u * 4096u, 2053u * 4096u + 1u};
    for (int k = 0; k < 3; k++) {
        uint8_t *f;
        const size_t s = gen_file(&f, 3u, 8u, 0u);
        uint8_t *g = xmalloc(16u + sizes[k]);
        memcpy(g, f, s);
        memset(g + s, 0x33, 16u + sizes[k] - s);
        t_fix_file(g, 16u + sizes[k], 1);
        check_file(g, 16u + sizes[k]);
        if ((lc_check_file(g, 16u + sizes[k], NULL) == LC_OK) != (k < 2)) FUZZ_FAIL("block limit case %d", k);
        free(g);
        free(f);
    }
}

static void fuzz_generate(void)
{
    static int once;
    if (!once) { once = 1; block_limit_cases(); }
    if (chance(3)) { gen_pair(); return; }
    uint8_t *f;
    size_t size = gen_file(&f, 1u + rnd_below(chance(10) ? 256 : 10), chance(5) ? 120u : 32u, chance(3) ? 0u : 5000u);
    const uint32_t hits = chance(8) ? 0u : 1u + rnd_below(3);
    for (uint32_t k = 0; k < hits; k++) size = damage_file(&f, size);
    if (!chance(4)) t_fix_file(f, size, 0);
    check_file(f, size);
    free(f);
}

static long fuzz_default_iterations(void) { return 8000; }

static void fuzz_report(int iterations)
{
    printf("lc_check_file results:");
    for (int i = 0; i < LC_ERR__COUNT; i++) if (g_file_hits[i]) printf(" %s=%ld", lc_err_name((lc_err)i) + 3, g_file_hits[i]);
    printf("\nlc_check_against_original_ex results:");
    for (int i = 0; i < LC_ERR__COUNT; i++) if (g_diff_hits[i]) printf(" %s=%ld", lc_err_name((lc_err)i) + 3, g_diff_hits[i]);
    printf("\n");
    /* A default-size run must reach every file result behind the CRCs and every comparison result. */
    if (iterations >= 4000) {
        static const lc_err need_file[] = {LC_OK, LC_ERR_TRUNCATED_HEADER, LC_ERR_HEADER_RESERVED, LC_ERR_HEADER_FIELD_04, LC_ERR_HEADER_FIELD_08,
                                           LC_ERR_HEADER_IMAGE_SIZE, LC_ERR_IMAGE_TOO_SMALL, LC_ERR_IMAGE_MAGIC, LC_ERR_CRC_BLOCK0, LC_ERR_CRC_BLOCK,
                                           LC_ERR_TOC_COUNT, LC_ERR_TOC_TRUNCATED, LC_ERR_ENTRY_RANGE, LC_ERR_ENTRY_OVERLAP, LC_ERR_ENTRY_DUP_ID,
                                           LC_ERR_PICTURE_DEPTH, LC_ERR_PICTURE_DIM, LC_ERR_PICTURE_SIZE, LC_ERR_TOO_MANY_BLOCKS};
        static const lc_err need_diff[] = {LC_OK, LC_ERR_ORIGINAL_INVALID, LC_ERR_NEW_INVALID, LC_ERR_DIFF_SIZE, LC_ERR_DIFF_HEADER,
                                           LC_ERR_DIFF_TOC, LC_ERR_DIFF_PALETTE, LC_ERR_DIFF_ENTRY, LC_ERR_DIFF_OUTSIDE};
        for (size_t i = 0; i < sizeof need_file / sizeof *need_file; i++)
            if (!g_file_hits[need_file[i]]) FUZZ_FAIL("no file case ended in %s", lc_err_name(need_file[i]));
        for (size_t i = 0; i < sizeof need_diff / sizeof *need_diff; i++)
            if (!g_diff_hits[need_diff[i]]) FUZZ_FAIL("no comparison ended in %s", lc_err_name(need_diff[i]));
    }
}
#endif
