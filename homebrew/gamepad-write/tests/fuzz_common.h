/*
 * Shared helpers for the fuzzers (fuzz_kodiff.c, fuzz_langcore.c): a PRNG, byte writers, a synthetic
 * language-file generator and reference checkers written from the format description, independent of
 * core/langcore.c. Every input is generated here; no Nintendo file is read or embedded.
 *
 * Each fuzzer is one translation unit that includes this header, so everything here is static.
 *
 * Driver: the same LLVMFuzzerTestOneInput() runs under libFuzzer (build with -DFUZZ_LIBFUZZER and
 * -fsanitize=fuzzer), or under the standalone main() below, which generates its own inputs
 * (fuzz_generate()) and works with plain gcc:
 *   fuzz_x [-n ITER] [-t SECONDS] [-s SEED] [FILE...]   files are replayed through LLVMFuzzerTestOneInput
 * Any mismatch prints the case and calls abort(), so ASan/UBSan, libFuzzer and the mutant harness all see it.
 */
#ifndef FUZZ_COMMON_H
#define FUZZ_COMMON_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "langcore.h"

#ifdef FUZZ_LIBFUZZER
/* The generator side is not used under libFuzzer. */
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

/* ---------------------------------------------------------------- PRNG */

static uint64_t g_rng = 0x2545F4914F6CDD1Dull;

static inline uint64_t rnd64(void)
{
    g_rng ^= g_rng >> 12;
    g_rng ^= g_rng << 25;
    g_rng ^= g_rng >> 27;
    return g_rng * 0x2545F4914F6CDD1Dull;
}

static inline uint32_t rnd_below(uint32_t n) { return n ? (uint32_t)(rnd64() % n) : 0u; }
static inline int chance(uint32_t one_in) { return rnd_below(one_in) == 0; }

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1u);
    if (!p) { fprintf(stderr, "out of memory\n"); exit(2); }
    return p;
}

/* Exact-size heap copy, so that ASan sees any read past the end. */
static uint8_t *heap_copy(const uint8_t *p, size_t n)
{
    uint8_t *q = xmalloc(n);
    if (n) memcpy(q, p, n);
    return q;
}

#define FUZZ_FAIL(...) do { fprintf(stderr, "FUZZ FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); \
                            fprintf(stderr, "\n"); abort(); } while (0)

/* ---------------------------------------------------------------- bytes */

static inline void wr_be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static inline void wr_le32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static inline uint32_t get_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static inline uint32_t get_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static inline uint32_t interesting32(uint32_t near)
{
    static const uint32_t v[] = {0u, 1u, 2u, 3u, 7u, 8u, 0x3FFu, 0x400u, 0x401u, 0x7FFu, 0x800u, 0xFFFu, 0x1000u, 0x5004u,
                                 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFF0u, 0xFFFFFFFEu, 0xFFFFFFFFu};
    switch (rnd_below(4)) {
    case 0: return v[rnd_below((uint32_t)(sizeof v / sizeof *v))];
    case 1: return near + rnd_below(5) - 2u;        /* near-1 .. near+2, wrapping on purpose */
    case 2: return near;
    default: return (uint32_t)rnd64();
    }
}

/* ---------------------------------------------------------------- language file, from the spec */
#ifdef FUZZ_WANT_LANGFILE   /* defined by the fuzzers that build language files */

/* Image offset of the CRC slot of block n >= 1. */
static uint32_t t_slot(uint32_t n) { return n <= 4u ? 4u + 4u * (n - 1u) : 0xFECu + 4u * n; }

/* Recompute the CRCs of an image (slots of block m live in lower blocks: go from the top, block 0 last). Needs img_size >= 0x1000. */
static void t_fix_crcs(uint8_t *img, uint32_t img_size)
{
    if (img_size < 0x1000u) return;
    const uint32_t nb = (img_size + 4095u) / 4096u;
    for (uint32_t n = nb - 1u; n >= 1u; n--) {
        const uint32_t start = n * 4096u;
        uint32_t len = img_size - start;
        if (len > 4096u) len = 4096u;
        if (t_slot(n) + 4u <= img_size) wr_le32(img + t_slot(n), lc_crc32(0, img + start, len));
    }
    wr_le32(img + 0xFFC, lc_crc32(0, img, 0xFFC));
}

static void t_fix_file(uint8_t *f, size_t size, int fix_header)
{
    if (size < 16) return;
    if (fix_header) wr_be32(f + 12, (uint32_t)(size - 16u));
    t_fix_crcs(f + 16, (uint32_t)(size - 16u));
}

/* A valid file: n entries (about 2/3 pictures), random gaps, shuffled TOC order, random tail. Caller frees *out. */
static size_t gen_file(uint8_t **out, uint32_t n, uint32_t max_dim, uint32_t max_tail)
{
    uint32_t start[LC_TOC_MAX_ENTRIES], size[LC_TOC_MAX_ENTRIES], b[LC_TOC_MAX_ENTRIES], c[LC_TOC_MAX_ENTRIES], id[LC_TOC_MAX_ENTRIES];
    int pic[LC_TOC_MAX_ENTRIES];
    const uint32_t toc_end = 0x5004u + 24u * n;
    uint32_t pos = toc_end;
    for (uint32_t k = 0; k < n; k++) {
        pos += chance(3) ? 0u : rnd_below(24);
        pic[k] = !chance(3);
        if (pic[k]) {
            b[k] = 1u + rnd_below(max_dim);
            c[k] = 1u + rnd_below(max_dim);
            size[k] = 1024u + b[k] * c[k];
            id[k] = 0x80000000u | k << 8 | rnd_below(256);
        } else {
            size[k] = chance(4) ? 0u : rnd_below(200);
            b[k] = (uint32_t)rnd64();
            c[k] = (uint32_t)rnd64();
            id[k] = (chance(3) ? 0x81000000u : 0u) | 0x10000u | k << 8 | rnd_below(256);
        }
        start[k] = pos;
        pos += size[k];
    }
    const uint32_t img_size = pos + rnd_below(max_tail + 1u);
    const size_t fsize = 16u + img_size;
    uint8_t *f = xmalloc(fsize), *img = f + 16;
    for (size_t i = 0; i < fsize; i++) f[i] = (uint8_t)rnd64();
    f[0] = (uint8_t)rnd_below(13);
    f[1] = 0x17; f[2] = (uint8_t)rnd_below(4); f[3] = 0;
    wr_be32(f + 4, 0x400u);
    wr_be32(f + 8, 4u);
    wr_be32(img, 0x101u);
    uint32_t perm[LC_TOC_MAX_ENTRIES];
    for (uint32_t k = 0; k < n; k++) perm[k] = k;
    for (uint32_t k = n; k > 1u; k--) { const uint32_t j = rnd_below(k), t = perm[k - 1u]; perm[k - 1u] = perm[j]; perm[j] = t; }
    wr_le32(img + 0x5000, n);
    for (uint32_t t = 0; t < n; t++) {
        const uint32_t k = perm[t];
        uint8_t *p = img + 0x5004 + 24u * t;
        wr_le32(p + 0, id[k]);
        wr_le32(p + 4, start[k] - toc_end);
        wr_le32(p + 8, size[k]);
        wr_le32(p + 12, pic[k] ? 8u : (uint32_t)rnd64());
        wr_le32(p + 16, b[k]);
        wr_le32(p + 20, c[k]);
    }
    t_fix_file(f, fsize, 1);
    *out = f;
    return fsize;
}

/*
 * Reference validator, written from the format description (occupancy map, no shortcuts).
 * If kind is not NULL it gets, for every image byte of a valid file, what that byte is:
 * 0 fixed (header area, gaps, TOC, tail), 1 picture pixel, 2 picture palette, 3 CRC slot, 4 non-picture entry (fixed). pic_of (optional) gets the TOC index of the
 * picture owning a pixel/palette byte. Both are allocated here (img_size bytes / entries); caller frees.
 */
static int ref_valid_ex(const uint8_t *f, size_t size, uint8_t **kind, uint32_t **pic_of)
{
    if (kind) *kind = NULL;
    if (pic_of) *pic_of = NULL;
    if (!f || size < 16) return 0;
    if (f[3] != 0 || get_be32(f + 4) != 0x400u || get_be32(f + 8) != 4u) return 0;
    const uint64_t isz = size - 16u;
    if (get_be32(f + 12) != isz) return 0;
    const uint8_t *img = f + 16;
    if (isz < 0x5004u || get_be32(img) != 0x101u) return 0;
    const uint64_t nb = (isz + 4095u) / 4096u;
    if (0xFECu + 4u * (nb - 1u) + 4u > 0x3000u) return 0;            /* nb >= 6 here, so the slot formula applies */
    if (get_le32(img + 0xFFC) != lc_crc32(0, img, 0xFFC)) return 0;
    for (uint64_t n = 1; n < nb; n++) {
        const uint64_t st = n * 4096u, len = isz - st > 4096u ? 4096u : isz - st;
        if (get_le32(img + t_slot((uint32_t)n)) != lc_crc32(0, img + st, (size_t)len)) return 0;
    }
    const uint32_t cnt = get_le32(img + 0x5000);
    if (cnt < 1u || cnt > 256u) return 0;
    const uint64_t base = 0x5004u + 24u * (uint64_t)cnt;
    if (base > isz) return 0;
    uint8_t *occ = calloc((size_t)isz, 1);
    uint32_t *owner = pic_of ? calloc((size_t)isz, sizeof *owner) : NULL;
    if (!occ || (pic_of && !owner)) exit(2);
    int ok = 1;
    for (uint32_t i = 0; i < cnt && ok; i++) {
        const uint8_t *p = img + 0x5004 + 24u * i;
        const uint32_t id = get_le32(p), off = get_le32(p + 4), sz = get_le32(p + 8);
        const uint32_t a = get_le32(p + 12), b = get_le32(p + 16), c = get_le32(p + 20);
        for (uint32_t j = 0; j < i; j++)
            if (get_le32(img + 0x5004 + 24u * j) == id) ok = 0;
        if (base + off + sz > isz) { ok = 0; break; }
        const int is_pic = (id >> 24) == 0x80u;
        if (is_pic && (a != 8u || b < 1u || b > 1024u || c < 1u || c > 1024u || (uint64_t)sz != 1024u + (uint64_t)b * c)) ok = 0;
        for (uint64_t k = base + off; ok && k < base + off + sz; k++) {
            if (occ[k]) ok = 0;
            occ[k] = is_pic ? (k - (base + off) < 1024u ? 2u : 1u) : 4u;
            if (owner) owner[k] = i;
        }
    }
    if (ok && kind) {
        for (uint32_t k = 0; k < 4u; k++) occ[0xFFCu + k] = 3u;
        for (uint64_t n = 1; n < nb; n++) for (uint32_t k = 0; k < 4u; k++) occ[t_slot((uint32_t)n) + k] = 3u;
        *kind = occ;
        if (pic_of) *pic_of = owner;
        return 1;
    }
    free(occ);
    free(owner);
    return ok;
}

static int ref_valid(const uint8_t *f, size_t size) { return ref_valid_ex(f, size, NULL, NULL); }
#endif /* FUZZ_WANT_LANGFILE */

/* ---------------------------------------------------------------- driver */

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

#ifndef FUZZ_LIBFUZZER
/* Defined by each fuzzer. */
static void fuzz_generate(void);           /* one generated case */
static void fuzz_report(int iterations);   /* prints counters; aborts if a default run missed a whole class of results */
static long fuzz_default_iterations(void);
int main(int argc, char **argv)
{
    long iters = -1;
    double seconds = 0;
    uint64_t seed = 0x5EEDu;
    int files = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-n") && i + 1 < argc) iters = strtol(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) seconds = strtod(argv[++i], NULL);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) seed = strtoull(argv[++i], NULL, 0);
        else {
            FILE *fp = fopen(argv[i], "rb");
            if (!fp) { fprintf(stderr, "cannot open %s\n", argv[i]); return 2; }
            uint8_t *buf = xmalloc(1u << 24);
            const size_t n = fread(buf, 1, 1u << 24, fp);
            fclose(fp);
            uint8_t *exact = heap_copy(buf, n);
            free(buf);
            LLVMFuzzerTestOneInput(exact, n);
            free(exact);
            files++;
        }
    }
    if (files && iters < 0 && seconds <= 0) { printf("%d file(s) replayed, no mismatch\n", files); return 0; }
    if (iters < 0) iters = seconds > 0 ? 0x7FFFFFFFL : fuzz_default_iterations();
    g_rng ^= seed * 0x9E3779B97F4A7C15ull;
    if (!g_rng) g_rng = 1;
    const clock_t t0 = clock();
    long i = 0;
    for (; i < iters; i++) {
        if (seconds > 0 && (i & 63) == 0 && (double)(clock() - t0) / CLOCKS_PER_SEC >= seconds) break;
        fuzz_generate();
    }
    fuzz_report((int)i);
    printf("%ld iterations in %.1f s, seed %llu, no mismatch\n", i, (double)(clock() - t0) / CLOCKS_PER_SEC, (unsigned long long)seed);
    return 0;
}
#endif

#endif /* FUZZ_COMMON_H */
