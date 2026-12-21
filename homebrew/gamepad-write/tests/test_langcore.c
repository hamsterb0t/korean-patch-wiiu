/*
 * PC tests for langcore. Every input file is generated here (random pictures,
 * correct CRCs); no Nintendo file is read or embedded.
 *
 *   make -C homebrew/gamepad-write/tests test        (-O2)
 *   make -C homebrew/gamepad-write/tests test-asan   (ASan + UBSan)
 */
#include "langcore.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Tiny test framework                                                       */
/* ------------------------------------------------------------------------ */

static long g_checks;
static long g_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        g_checks++;                                                          \
        if (!(cond)) {                                                       \
            g_failures++;                                                    \
            if (g_failures <= 60)                                            \
                fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__,       \
                        __LINE__, #cond);                                    \
        }                                                                    \
    } while (0)

#define CHECK_ERR(got, want)                                                 \
    do {                                                                     \
        lc_err got_ = (got), want_ = (want);                                 \
        g_checks++;                                                          \
        if (got_ != want_) {                                                 \
            g_failures++;                                                    \
            if (g_failures <= 60)                                            \
                fprintf(stderr, "%s:%d: got %s, want %s\n", __FILE__,        \
                        __LINE__, lc_err_name(got_), lc_err_name(want_));    \
        }                                                                    \
    } while (0)

/* ------------------------------------------------------------------------ */
/* Deterministic PRNG (xorshift64*)                                          */
/* ------------------------------------------------------------------------ */

static uint64_t g_rng = 0x9E3779B97F4A7C15ull;

static uint64_t rnd64(void)
{
    g_rng ^= g_rng >> 12;
    g_rng ^= g_rng << 25;
    g_rng ^= g_rng >> 27;
    return g_rng * 0x2545F4914F6CDD1Dull;
}

static uint32_t rnd_below(uint32_t n)
{
    return n == 0 ? 0 : (uint32_t)(rnd64() % n);
}

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (p == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(2);
    }
    return p;
}

static uint8_t *dup_bytes(const uint8_t *p, size_t n)
{
    uint8_t *q = xmalloc(n);
    if (n)
        memcpy(q, p, n);
    return q;
}

/* ------------------------------------------------------------------------ */
/* Byte writers / readers (test-side, independent of langcore internals)     */
/* ------------------------------------------------------------------------ */

static void wr_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}

static void wr_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;         p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

/* ------------------------------------------------------------------------ */
/* Synthetic file generator                                                  */
/* ------------------------------------------------------------------------ */

/* Image offset of the CRC slot of block n >= 1, written from the spec. */
static uint32_t t_slot(uint32_t n)
{
    return n <= 4 ? 0x0004u + 4u * (n - 1u) : 0x0FECu + 4u * n;
}

/* Recompute every block CRC of an image. Slots of block m live in blocks
 * lower than m, so going from the last block down to block 1 and finishing
 * with block 0 fills each slot before the block holding it is hashed. */
static void t_fix_crcs(uint8_t *img, uint32_t img_size)
{
    uint32_t nb = (img_size + 4095u) / 4096u;
    for (uint32_t n = nb - 1u; n >= 1u; n--) {
        uint32_t start = n * 4096u, len = img_size - start;
        if (len > 4096u) len = 4096u;
        uint32_t slot = t_slot(n);
        if (slot + 4u <= img_size)
            wr_le32(img + slot, lc_crc32(0, img + start, len));
    }
    wr_le32(img + 0xFFC, lc_crc32(0, img, 0xFFC));
}

/* Set the header image size to match `size` and recompute all CRCs. */
static void t_fix_file(uint8_t *f, size_t size)
{
    wr_be32(f + 12, (uint32_t)(size - 16u));
    t_fix_crcs(f + 16, (uint32_t)(size - 16u));
}

typedef struct gen_ent {
    uint32_t id, start, size, b, c; /* start: image offset of the data */
    uint32_t slot;                  /* TOC index */
    int pic;
} gen_ent;

typedef struct gen_file {
    uint8_t *buf;
    size_t size;
    uint32_t n;
    uint32_t toc_end;
    uint32_t max_end;               /* largest entry end (image offset) */
    gen_ent ent[LC_TOC_MAX_ENTRIES];
} gen_file;

/*
 * Build a valid file with n entries (about 2/3 pictures), random gaps between
 * entries, entries listed in the TOC in shuffled order, random tail bytes.
 */
static void gen_make(gen_file *g, uint32_t n, uint32_t max_dim, uint32_t max_tail,
                     uint8_t lang, uint16_t version)
{
    memset(g, 0, sizeof *g);
    g->n = n;
    g->toc_end = 0x5004u + 24u * n;
    uint32_t pos = g->toc_end;
    for (uint32_t k = 0; k < n; k++) {
        gen_ent *e = &g->ent[k];
        pos += rnd_below(16);
        e->pic = rnd_below(3) != 0;
        if (e->pic) {
            e->b = 1u + rnd_below(max_dim);
            e->c = 1u + rnd_below(max_dim);
            e->size = 1024u + e->b * e->c;
            e->id = 0x80000000u | (k << 4) | rnd_below(16);
        } else {
            e->size = rnd_below(4) == 0 ? 0u : rnd_below(300);
            e->b = rnd64() & 0xFFFFFFFFu;  /* arbitrary for non-pictures */
            e->c = rnd64() & 0xFFFFFFFFu;
            uint32_t top = rnd_below(3) == 0 ? 0x81u : 0x00u;
            e->id = (top << 24) | 0x10000u | (k << 4) | rnd_below(16);
        }
        e->start = pos;
        pos += e->size;
        if (pos > g->max_end) g->max_end = pos;
    }
    if (g->max_end < g->toc_end) g->max_end = g->toc_end;
    uint32_t img_size = pos + rnd_below(max_tail + 1u);
    g->size = 16u + img_size;
    g->buf = xmalloc(g->size);
    for (size_t i = 0; i < g->size; i++)
        g->buf[i] = (uint8_t)rnd64();

    uint8_t *f = g->buf, *img = f + 16;
    f[0] = lang;
    f[1] = (uint8_t)(version >> 8);
    f[2] = (uint8_t)version;
    f[3] = 0;
    wr_be32(f + 4, 0x400u);
    wr_be32(f + 8, 4u);
    wr_be32(img, 0x101u);

    /* Shuffle TOC order. */
    uint32_t perm[LC_TOC_MAX_ENTRIES];
    for (uint32_t k = 0; k < n; k++) perm[k] = k;
    for (uint32_t k = n; k > 1; k--) {
        uint32_t j = rnd_below(k);
        uint32_t t = perm[k - 1]; perm[k - 1] = perm[j]; perm[j] = t;
    }
    wr_le32(img + 0x5000, n);
    for (uint32_t t = 0; t < n; t++) {
        gen_ent *e = &g->ent[perm[t]];
        e->slot = t;
        uint8_t *p = img + 0x5004 + 24u * t;
        wr_le32(p + 0, e->id);
        wr_le32(p + 4, e->start - g->toc_end);
        wr_le32(p + 8, e->size);
        wr_le32(p + 12, e->pic ? 8u : (uint32_t)rnd64());
        wr_le32(p + 16, e->b);
        wr_le32(p + 20, e->c);
    }
    t_fix_file(f, g->size);
}

static void gen_free(gen_file *g)
{
    free(g->buf);
    g->buf = NULL;
}

/* ------------------------------------------------------------------------ */
/* Independent reference validator (simple, slow, uses an occupancy map)     */
/* ------------------------------------------------------------------------ */

static int ref_valid(const uint8_t *f, size_t size)
{
    if (size < 16) return 0;
    if (f[3] != 0) return 0;
    if ((((uint32_t)f[4] << 24) | ((uint32_t)f[5] << 16) | ((uint32_t)f[6] << 8) | f[7]) != 0x400u) return 0;
    if ((((uint32_t)f[8] << 24) | ((uint32_t)f[9] << 16) | ((uint32_t)f[10] << 8) | f[11]) != 4u) return 0;
    uint64_t isz = size - 16u;
    uint32_t hs = ((uint32_t)f[12] << 24) | ((uint32_t)f[13] << 16) | ((uint32_t)f[14] << 8) | f[15];
    if (hs != isz) return 0;
    const uint8_t *img = f + 16;
    if (isz < 0x5004) return 0;
    if (img[0] != 0 || img[1] != 0 || img[2] != 1 || img[3] != 1) return 0;
    uint64_t nb = (isz + 4095u) / 4096u;
    if (0xFECu + 4u * (nb - 1u) + 4u > 0x3000u) return 0;
    if (get_le32(img + 0xFFC) != lc_crc32(0, img, 0xFFC)) return 0;
    for (uint64_t n = 1; n < nb; n++) {
        uint64_t st = n * 4096u, len = isz - st > 4096u ? 4096u : isz - st;
        if (get_le32(img + t_slot((uint32_t)n)) != lc_crc32(0, img + st, (size_t)len)) return 0;
    }
    uint32_t cnt = get_le32(img + 0x5000);
    if (cnt < 1 || cnt > 256) return 0;
    uint64_t base = 0x5004u + 24u * (uint64_t)cnt;
    if (base > isz) return 0;
    uint8_t *occ = calloc((size_t)isz, 1);
    if (!occ) exit(2);
    int ok = 1;
    for (uint32_t i = 0; i < cnt && ok; i++) {
        const uint8_t *p = img + 0x5004 + 24u * i;
        uint32_t id = get_le32(p), off = get_le32(p + 4), sz = get_le32(p + 8);
        uint32_t a = get_le32(p + 12), b = get_le32(p + 16), c = get_le32(p + 20);
        for (uint32_t j = 0; j < i; j++)
            if (get_le32(img + 0x5004 + 24u * j) == id) ok = 0;
        if (base + off + sz > isz) { ok = 0; break; }
        if ((id >> 24) == 0x80) {
            if (a != 8 || b < 1 || b > 1024 || c < 1 || c > 1024) ok = 0;
            else if ((uint64_t)sz != 1024u + (uint64_t)b * c) ok = 0;
        }
        for (uint64_t k = base + off; ok && k < base + off + sz; k++) {
            if (occ[k]) ok = 0;
            occ[k] = 1;
        }
    }
    free(occ);
    return ok;
}

/* ------------------------------------------------------------------------ */
/* Checksum test vectors                                                     */
/* ------------------------------------------------------------------------ */

static int hex_eq(const uint8_t d[32], const char *hex)
{
    char buf[65];
    for (int i = 0; i < 32; i++)
        snprintf(buf + 2 * i, 3, "%02x", d[i]);
    return strcmp(buf, hex) == 0;
}

static void test_crc32(void)
{
    const char *s1 = "123456789";
    const char *s2 = "The quick brown fox jumps over the lazy dog";
    CHECK(lc_crc32(0, (const uint8_t *)"", 0) == 0x00000000u);
    CHECK(lc_crc32(0, (const uint8_t *)s1, strlen(s1)) == 0xCBF43926u);
    CHECK(lc_crc32(0, (const uint8_t *)s2, strlen(s2)) == 0x414FA339u);
    /* Incremental use matches one shot. */
    uint32_t c = lc_crc32(0, (const uint8_t *)s2, 10);
    c = lc_crc32(c, (const uint8_t *)s2 + 10, strlen(s2) - 10);
    CHECK(c == 0x414FA339u);
}

static void test_sha256(void)
{
    uint8_t d[32];
    lc_sha256((const uint8_t *)"", 0, d);
    CHECK(hex_eq(d, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    lc_sha256((const uint8_t *)"abc", 3, d);
    CHECK(hex_eq(d, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    const char *m448 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    lc_sha256((const uint8_t *)m448, strlen(m448), d);
    CHECK(hex_eq(d, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    const char *m896 = "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmn"
                       "hijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu";
    lc_sha256((const uint8_t *)m896, strlen(m896), d);
    CHECK(hex_eq(d, "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1"));

    /* One million 'a', fed in odd-sized chunks. */
    uint8_t *mil = xmalloc(1000000);
    memset(mil, 'a', 1000000);
    lc_sha256_ctx ctx;
    lc_sha256_init(&ctx);
    size_t done = 0;
    while (done < 1000000) {
        size_t step = 1 + rnd_below(1000);
        if (step > 1000000 - done) step = 1000000 - done;
        lc_sha256_update(&ctx, mil + done, step);
        done += step;
    }
    lc_sha256_final(&ctx, d);
    CHECK(hex_eq(d, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
    free(mil);

    /* Chunked == one shot on random data, all lengths around block edges. */
    uint8_t data[300], d1[32], d2[32];
    for (size_t i = 0; i < sizeof data; i++) data[i] = (uint8_t)rnd64();
    for (size_t len = 0; len <= sizeof data; len++) {
        lc_sha256(data, len, d1);
        lc_sha256_init(&ctx);
        size_t p = 0;
        while (p < len) {
            size_t step = 1 + rnd_below(70);
            if (step > len - p) step = len - p;
            lc_sha256_update(&ctx, data + p, step);
            p += step;
        }
        lc_sha256_final(&ctx, d2);
        CHECK(memcmp(d1, d2, 32) == 0);
    }
}

/* ------------------------------------------------------------------------ */
/* 1) lc_check_file                                                          */
/* ------------------------------------------------------------------------ */

static void test_valid_files(void)
{
    static const uint32_t counts[] = { 1, 2, 3, 7, 20, 64, 255, 256 };
    for (size_t r = 0; r < 40; r++) {
        uint32_t n = counts[r % (sizeof counts / sizeof counts[0])];
        gen_file g;
        uint16_t ver = (uint16_t)rnd64();
        uint8_t lang = (uint8_t)rnd64();
        gen_make(&g, n, n > 50 ? 8 : 64, 5000, lang, ver);
        lc_file_info info;
        CHECK_ERR(lc_check_file(g.buf, g.size, &info), LC_OK);
        CHECK_ERR(lc_check_file(g.buf, g.size, NULL), LC_OK);
        CHECK(ref_valid(g.buf, g.size));
        CHECK(info.lang == lang);
        CHECK(info.version == ver);
        CHECK(info.toc_count == n);
        CHECK(info.image_size == g.size - 16);
        CHECK(info.data_base == g.toc_end);
        CHECK(info.block_count == (info.image_size + 4095u) / 4096u);
        for (uint32_t k = 0; k < n; k++) {
            const lc_toc_entry *e = &info.entries[g.ent[k].slot];
            CHECK(e->id == g.ent[k].id);
            CHECK(e->off + g.toc_end == g.ent[k].start);
            CHECK(e->size == g.ent[k].size);
        }
        gen_free(&g);
    }
    CHECK_ERR(lc_check_file(NULL, 100, NULL), LC_ERR_NULL_ARG);
}

/* Every single-byte change must be refused. lc_check_file alone cannot see
 * changes to the language/version bytes (file 0x00..0x02, not covered by any
 * CRC); those are caught by the allow list and by the original comparison. */
static void test_single_byte_mutations(void)
{
    long rejected_check = 0, header_only = 0, total = 0;
    for (int fileno = 0; fileno < 3; fileno++) {
        gen_file g;
        gen_make(&g, 5 + (uint32_t)fileno * 6, 40, 300, (uint8_t)(1 + fileno), 0x0102);
        lc_allow_entry allow = { { 0 }, "synthetic" };
        lc_sha256(g.buf, g.size, allow.sha256);
        uint8_t *m = dup_bytes(g.buf, g.size);
        int iters = fileno == 0 ? 4000 : 1500;
        for (int it = 0; it < iters; it++) {
            size_t pos;
            if (it < 64)
                pos = (size_t)it % 16u;               /* every header byte */
            else if (it < 128)
                pos = 16u + 0xFF0u + (size_t)(it - 64); /* around block 0 CRC */
            else
                pos = rnd_below((uint32_t)g.size);
            uint8_t x = (uint8_t)(1u + rnd_below(255));
            m[pos] ^= x;
            total++;
            lc_err e = lc_check_file(m, g.size, NULL);
            if (e != LC_OK) {
                rejected_check++;
            } else {
                CHECK(pos <= 2);    /* only lang/version can slip past */
                header_only++;
            }
            CHECK(lc_allowlist_find(&allow, 1, m, g.size) == -1);
            CHECK(lc_check_against_original(g.buf, g.size, m, g.size, NULL) != LC_OK);
            m[pos] ^= x;
        }
        CHECK(memcmp(m, g.buf, g.size) == 0);
        CHECK(lc_allowlist_find(&allow, 1, m, g.size) == 0);
        free(m);
        gen_free(&g);
    }
    printf("  single-byte mutations: %ld total, %ld refused by lc_check_file, "
           "%ld (lang/version bytes) refused by allow list + original check\n",
           total, rejected_check, header_only);
}

/* Truncated inputs. Each is copied into an exact-size heap block so that any
 * read past the end trips AddressSanitizer. */
static void test_truncation(void)
{
    gen_file g;
    gen_make(&g, 6, 32, 200, 3, 7);
    /* (a) plain truncation: header size no longer matches */
    for (size_t len = 0; len < g.size; len++) {
        uint8_t *t = dup_bytes(g.buf, len);
        CHECK(lc_check_file(t, len, NULL) != LC_OK);
        free(t);
    }
    /* (b) truncation with header size and CRCs fixed, so parsing goes deep */
    long valid = 0, refused = 0;
    for (size_t len = 16; len <= g.size; len++) {
        size_t img = len - 16;
        if (!(img + 8 >= 0x5000 && img <= (size_t)g.toc_end + 64) &&
            (len % 13 != 0) && len + 8 < g.size)
            continue;
        uint8_t *t = dup_bytes(g.buf, len);
        if (img >= 0x5004)       /* t_fix_crcs needs the CRC slots in range */
            t_fix_file(t, len);
        lc_err e = lc_check_file(t, len, NULL);
        int expect_ok = img >= 0x5004 && img >= g.max_end;
        CHECK((e == LC_OK) == expect_ok);
        CHECK((e == LC_OK) == ref_valid(t, len));
        if (e == LC_OK) valid++; else refused++;
        free(t);
    }
    printf("  truncation: %zu plain cuts refused; fixed-up cuts: %ld refused, %ld valid (cut only the tail)\n",
           g.size, refused, valid);
    gen_free(&g);
}

typedef void (*tamper_fn)(gen_file *g, uint8_t *img);

static uint8_t *toc_entry(uint8_t *img, uint32_t slot)
{
    return img + 0x5004 + 24u * slot;
}

/* Find an entry index (generator order) matching a predicate. */
static int find_ent(const gen_file *g, int want_pic, int want_nonzero, int skip)
{
    for (uint32_t k = 0; k < g->n; k++) {
        if (want_pic >= 0 && g->ent[k].pic != want_pic) continue;
        if (want_nonzero && g->ent[k].size == 0) continue;
        if (skip-- > 0) continue;
        return (int)k;
    }
    return -1;
}

/* Make a fresh valid file with enough entries of each kind. */
static void gen_rich(gen_file *g)
{
    for (;;) {
        gen_make(g, 12, 24, 100, 1, 1);
        if (find_ent(g, 1, 1, 1) >= 0 && find_ent(g, 0, 1, 1) >= 0)
            return;
        gen_free(g);
    }
}

static void expect_tamper(const char *what, lc_err want, void (*fn)(gen_file *, uint8_t *))
{
    gen_file g;
    gen_rich(&g);
    uint8_t *img = g.buf + 16;
    fn(&g, img);
    t_fix_file(g.buf, g.size);   /* recompute CRCs: only the structure is wrong */
    lc_err e = lc_check_file(g.buf, g.size, NULL);
    if (e != want)
        fprintf(stderr, "  tamper '%s': got %s want %s\n", what, lc_err_name(e), lc_err_name(want));
    CHECK_ERR(e, want);
    CHECK(!ref_valid(g.buf, g.size));
    gen_free(&g);
}

static void tm_count0(gen_file *g, uint8_t *img) { (void)g; wr_le32(img + 0x5000, 0); }
static void tm_count257(gen_file *g, uint8_t *img) { (void)g; wr_le32(img + 0x5000, 257); }
static void tm_countmax(gen_file *g, uint8_t *img) { (void)g; wr_le32(img + 0x5000, 0xFFFFFFFFu); }
static void tm_off_max(gen_file *g, uint8_t *img)
{
    wr_le32(toc_entry(img, g->ent[find_ent(g, -1, 1, 0)].slot) + 4, 0xFFFFFFFFu);
}
static void tm_size_max(gen_file *g, uint8_t *img)
{
    wr_le32(toc_entry(img, g->ent[find_ent(g, 0, 1, 0)].slot) + 8, 0xFFFFFFFFu);
}
static void tm_wrap32(gen_file *g, uint8_t *img)
{
    /* off + size wraps to a small number in 32-bit arithmetic */
    uint8_t *p = toc_entry(img, g->ent[find_ent(g, 0, 1, 0)].slot);
    wr_le32(p + 4, 0xFFFFFFF0u);
    wr_le32(p + 8, 0x20u);
}
static void tm_past_end(gen_file *g, uint8_t *img)
{
    /* last byte one past the image end */
    int k = find_ent(g, 0, 1, 0);
    uint8_t *p = toc_entry(img, g->ent[k].slot);
    uint32_t img_size = (uint32_t)g->size - 16u;
    wr_le32(p + 4, img_size - g->toc_end - g->ent[k].size + 1u);
}
static void tm_overlap(gen_file *g, uint8_t *img)
{
    int a = find_ent(g, 0, 1, 0), b = find_ent(g, 0, 1, 1);
    wr_le32(toc_entry(img, g->ent[b].slot) + 4, g->ent[a].start - g->toc_end);
}
static void tm_overlap_pic(gen_file *g, uint8_t *img)
{
    /* picture shifted by one byte into its neighbour (or tail) */
    int a = find_ent(g, 1, 1, 0), b = find_ent(g, 1, 1, 1);
    wr_le32(toc_entry(img, g->ent[b].slot) + 4, g->ent[a].start - g->toc_end + 1u);
    (void)b;
}
static void tm_dup_id(gen_file *g, uint8_t *img)
{
    int a = find_ent(g, 1, 1, 0), b = find_ent(g, 1, 1, 1);
    wr_le32(toc_entry(img, g->ent[b].slot), g->ent[a].id);
}
static void tm_depth(gen_file *g, uint8_t *img)
{
    wr_le32(toc_entry(img, g->ent[find_ent(g, 1, 1, 0)].slot) + 12, 7);
}
static void tm_dim_b0(gen_file *g, uint8_t *img)
{
    wr_le32(toc_entry(img, g->ent[find_ent(g, 1, 1, 0)].slot) + 16, 0);
}
static void tm_dim_c1025(gen_file *g, uint8_t *img)
{
    wr_le32(toc_entry(img, g->ent[find_ent(g, 1, 1, 0)].slot) + 20, 1025);
}
static void tm_dim_overflow(gen_file *g, uint8_t *img)
{
    /* b*c = 2^32 wraps to 0 in 32 bits: size 1024 must still be refused */
    uint8_t *p = toc_entry(img, g->ent[find_ent(g, 1, 1, 0)].slot);
    wr_le32(p + 8, 1024);
    wr_le32(p + 16, 0x10000u);
    wr_le32(p + 20, 0x10000u);
}
static void tm_pic_size(gen_file *g, uint8_t *img)
{
    int k = find_ent(g, 1, 1, 0);
    wr_le32(toc_entry(img, g->ent[k].slot) + 8, g->ent[k].size - 1u);
}
static void tm_to_picture(gen_file *g, uint8_t *img)
{
    /* a non-picture entry relabelled as a picture */
    int k = find_ent(g, 0, 1, 0);
    uint8_t *p = toc_entry(img, g->ent[k].slot);
    wr_le32(p, 0x80FFFF00u);
    wr_le32(p + 12, 8);
    wr_le32(p + 16, 1024);
    wr_le32(p + 20, 1024);
}
static void tm_reserved(gen_file *g, uint8_t *img) { (void)img; g->buf[3] = 1; }
static void tm_f04(gen_file *g, uint8_t *img) { (void)img; wr_be32(g->buf + 4, 0x401); }
static void tm_f08(gen_file *g, uint8_t *img) { (void)img; wr_be32(g->buf + 8, 5); }
static void tm_magic(gen_file *g, uint8_t *img) { (void)g; img[3] = 0x02; }

static void test_toc_tamper(void)
{
    expect_tamper("count 0", LC_ERR_TOC_COUNT, tm_count0);
    expect_tamper("count 257", LC_ERR_TOC_COUNT, tm_count257);
    expect_tamper("count max", LC_ERR_TOC_COUNT, tm_countmax);
    expect_tamper("off max", LC_ERR_ENTRY_RANGE, tm_off_max);
    expect_tamper("size max", LC_ERR_ENTRY_RANGE, tm_size_max);
    expect_tamper("off+size wraps", LC_ERR_ENTRY_RANGE, tm_wrap32);
    expect_tamper("one past end", LC_ERR_ENTRY_RANGE, tm_past_end);
    expect_tamper("overlap", LC_ERR_ENTRY_OVERLAP, tm_overlap);
    expect_tamper("dup id", LC_ERR_ENTRY_DUP_ID, tm_dup_id);
    expect_tamper("depth 7", LC_ERR_PICTURE_DEPTH, tm_depth);
    expect_tamper("b = 0", LC_ERR_PICTURE_DIM, tm_dim_b0);
    expect_tamper("c = 1025", LC_ERR_PICTURE_DIM, tm_dim_c1025);
    expect_tamper("b*c wraps", LC_ERR_PICTURE_DIM, tm_dim_overflow);
    expect_tamper("picture size", LC_ERR_PICTURE_SIZE, tm_pic_size);
    expect_tamper("relabel as picture", LC_ERR_PICTURE_SIZE, tm_to_picture);
    expect_tamper("header reserved", LC_ERR_HEADER_RESERVED, tm_reserved);
    expect_tamper("header 0x04", LC_ERR_HEADER_FIELD_04, tm_f04);
    expect_tamper("header 0x08", LC_ERR_HEADER_FIELD_08, tm_f08);
    expect_tamper("image magic", LC_ERR_IMAGE_MAGIC, tm_magic);

    /* Picture moved one byte forward: overlaps the next entry or leaves the
     * image; either way it must be refused. */
    {
        gen_file g;
        gen_rich(&g);
        tm_overlap_pic(&g, g.buf + 16);
        t_fix_file(g.buf, g.size);
        CHECK(lc_check_file(g.buf, g.size, NULL) != LC_OK);
        gen_free(&g);
    }

    /* Header size field off by one (no CRC can help). */
    {
        gen_file g;
        gen_rich(&g);
        wr_be32(g.buf + 12, (uint32_t)g.size - 15u);
        CHECK_ERR(lc_check_file(g.buf, g.size, NULL), LC_ERR_HEADER_IMAGE_SIZE);
        gen_free(&g);
    }

    /* Image just too small for the TOC count. */
    {
        size_t size = 16 + 0x5003;
        uint8_t *f = calloc(size, 1);
        wr_be32(f + 4, 0x400); wr_be32(f + 8, 4); wr_be32(f + 12, 0x5003);
        wr_be32(f + 16, 0x101);
        CHECK_ERR(lc_check_file(f, size, NULL), LC_ERR_IMAGE_TOO_SMALL);
        free(f);
    }

    /* Block count limit: 2053 blocks accepted, 2054 refused. */
    for (uint32_t nb = 2053; nb <= 2054; nb++) {
        size_t img = (size_t)nb * 4096u - 100u;
        size_t size = 16 + img;
        uint8_t *f = calloc(size, 1);
        wr_be32(f + 4, 0x400); wr_be32(f + 8, 4);
        uint8_t *im = f + 16;
        wr_be32(im, 0x101);
        wr_le32(im + 0x5000, 1);
        uint8_t *p = im + 0x5004;
        wr_le32(p, 0x80000001u); wr_le32(p + 4, 0); wr_le32(p + 8, 1024 + 4);
        wr_le32(p + 12, 8); wr_le32(p + 16, 2); wr_le32(p + 20, 2);
        t_fix_file(f, size);
        CHECK_ERR(lc_check_file(f, size, NULL), nb == 2053 ? LC_OK : LC_ERR_TOO_MANY_BLOCKS);
        free(f);
    }

    /* Random TOC fuzz with CRCs recomputed: compare with the reference. */
    long agree = 0, okc = 0;
    gen_file g;
    gen_make(&g, 10, 20, 50, 2, 2);
    uint8_t *m = xmalloc(g.size);
    for (int it = 0; it < 3000; it++) {
        memcpy(m, g.buf, g.size);
        int changes = 1 + (int)rnd_below(6);
        uint32_t toc_len = 4u + 24u * 10u;
        for (int c = 0; c < changes; c++) {
            uint32_t at = 16u + 0x5000u + rnd_below(toc_len);
            switch (rnd_below(4)) {
            case 0: m[at] = (uint8_t)rnd64(); break;
            case 1: m[at] ^= (uint8_t)(1u << rnd_below(8)); break;
            case 2: m[at] = 0xFF; break;
            default: m[at] = 0x00; break;
            }
        }
        t_fix_file(m, g.size);
        lc_err e = lc_check_file(m, g.size, NULL);
        int r = ref_valid(m, g.size);
        CHECK((e == LC_OK) == r);
        if ((e == LC_OK) == r) agree++;
        if (e == LC_OK) okc++;
    }
    free(m);
    gen_free(&g);
    printf("  TOC fuzz (CRC recomputed): 3000 cases, %ld agree with reference, %ld still valid\n",
           agree, okc);
}

/* ------------------------------------------------------------------------ */
/* 2) lc_check_against_original                                              */
/* ------------------------------------------------------------------------ */

static void edit_pixels(const gen_file *g, uint8_t *f, int k)
{
    const gen_ent *e = &g->ent[k];
    uint32_t px = e->start + 1024u + rnd_below(e->b * e->c);
    f[16 + px] ^= (uint8_t)(1u + rnd_below(255));
}

static void test_against_original(void)
{
    gen_file g;
    gen_rich(&g);
    uint8_t *m = xmalloc(g.size);
    lc_diff d;

    memcpy(m, g.buf, g.size);
    CHECK_ERR(lc_check_against_original(g.buf, g.size, m, g.size, &d), LC_OK);
    CHECK(d.changed_count == 0);

    /* two pictures changed: OK, ids reported in TOC order */
    int a = find_ent(&g, 1, 1, 0), b = find_ent(&g, 1, 1, 1);
    edit_pixels(&g, m, a);
    edit_pixels(&g, m, b);
    t_fix_file(m, g.size);
    CHECK(lc_check_file(m, g.size, NULL) == LC_OK);
    CHECK_ERR(lc_check_against_original(g.buf, g.size, m, g.size, &d), LC_OK);
    CHECK(d.changed_count == 2);
    {
        int first = g.ent[a].slot < g.ent[b].slot ? a : b;
        int second = first == a ? b : a;
        CHECK(d.changed_ids[0] == g.ent[first].id);
        CHECK(d.changed_ids[1] == g.ent[second].id);
    }
    /* without recomputing CRCs the new file is invalid */
    memcpy(m, g.buf, g.size);
    edit_pixels(&g, m, a);
    CHECK_ERR(lc_check_against_original(g.buf, g.size, m, g.size, &d), LC_ERR_NEW_INVALID);
    CHECK(d.file_err == LC_ERR_CRC_BLOCK || d.file_err == LC_ERR_CRC_BLOCK0);
    CHECK_ERR(lc_check_against_original(m, g.size, g.buf, g.size, &d), LC_ERR_ORIGINAL_INVALID);

    /* palette */
    memcpy(m, g.buf, g.size);
    m[16 + g.ent[a].start + rnd_below(1024)] ^= 0x10;
    t_fix_file(m, g.size);
    CHECK_ERR(lc_check_against_original(g.buf, g.size, m, g.size, &d), LC_ERR_DIFF_PALETTE);
    CHECK(d.bad_entry_id == g.ent[a].id);
    CHECK_ERR(lc_check_against_original_ex(g.buf, g.size, m, g.size, 0u, &d), LC_ERR_DIFF_PALETTE);
    /* allowed with LC_CMP_PALETTE: the picture counts as changed, even with the same pixels */
    CHECK_ERR(lc_check_against_original_ex(g.buf, g.size, m, g.size, LC_CMP_PALETTE, &d), LC_OK);
    CHECK(d.changed_count == 1 && d.changed_ids[0] == g.ent[a].id);
    edit_pixels(&g, m, b);
    t_fix_file(m, g.size);
    CHECK_ERR(lc_check_against_original_ex(g.buf, g.size, m, g.size, LC_CMP_PALETTE, &d), LC_OK);
    CHECK(d.changed_count == 2);
    CHECK_ERR(lc_check_against_original_ex(g.buf, g.size, g.buf, g.size, LC_CMP_PALETTE, &d), LC_OK);
    CHECK(d.changed_count == 0);

    /* non-picture entry content */
    int np = find_ent(&g, 0, 1, 0);
    memcpy(m, g.buf, g.size);
    m[16 + g.ent[np].start + rnd_below(g.ent[np].size)] ^= 0x01;
    t_fix_file(m, g.size);
    CHECK_ERR(lc_check_against_original(g.buf, g.size, m, g.size, &d), LC_ERR_DIFF_ENTRY);
    CHECK(d.bad_entry_id == g.ent[np].id);
    CHECK_ERR(lc_check_against_original_ex(g.buf, g.size, m, g.size, LC_CMP_PALETTE, &d), LC_ERR_DIFF_ENTRY);

    /* bytes outside any entry: block 0 body, CRC table area past the last
     * slot, gap before the first entry, tail */
    {
        uint32_t nb = (uint32_t)((g.size - 16 + 4095) / 4096);
        uint32_t spots[4];
        int ns = 0;
        spots[ns++] = 0x100;
        spots[ns++] = 0x1000u + 4u * (nb - 5u) + 2u;
        /* last byte of the image if it is tail, else the TOC end if it is a gap */
        if (g.max_end < g.size - 16) spots[ns++] = (uint32_t)g.size - 17u;
        uint32_t lowest = UINT32_MAX;
        for (uint32_t k = 0; k < g.n; k++)
            if (g.ent[k].size && g.ent[k].start < lowest) lowest = g.ent[k].start;
        if (lowest > g.toc_end) spots[ns++] = g.toc_end;
        for (int s = 0; s < ns; s++) {
            memcpy(m, g.buf, g.size);
            m[16 + spots[s]] ^= 0x80;
            t_fix_file(m, g.size);
            CHECK_ERR(lc_check_against_original(g.buf, g.size, m, g.size, &d), LC_ERR_DIFF_OUTSIDE); CHECK_ERR(lc_check_against_original_ex(g.buf, g.size, m, g.size, LC_CMP_PALETTE, &d), LC_ERR_DIFF_OUTSIDE);
            CHECK(d.first_bad_offset == spots[s]);
        }
        /* gaps between entries, every gap byte */
        for (uint32_t k = 0; k < g.n; k++) {
            uint32_t end = g.ent[k].start + g.ent[k].size;
            int occupied = 0;
            for (uint32_t j = 0; j < g.n; j++)
                if (g.ent[j].size && end >= g.ent[j].start && end < g.ent[j].start + g.ent[j].size)
                    occupied = 1;
            if (occupied || end >= g.size - 16) continue;
            memcpy(m, g.buf, g.size);
            m[16 + end] ^= 0x22;
            t_fix_file(m, g.size);
            CHECK_ERR(lc_check_against_original(g.buf, g.size, m, g.size, &d), LC_ERR_DIFF_OUTSIDE); CHECK_ERR(lc_check_against_original_ex(g.buf, g.size, m, g.size, LC_CMP_PALETTE, &d), LC_ERR_DIFF_OUTSIDE);
        }
    }

    /* header (language byte) and size */
    memcpy(m, g.buf, g.size);
    m[0] ^= 1;
    CHECK_ERR(lc_check_against_original(g.buf, g.size, m, g.size, &d), LC_ERR_DIFF_HEADER); CHECK_ERR(lc_check_against_original_ex(g.buf, g.size, m, g.size, LC_CMP_PALETTE, &d), LC_ERR_DIFF_HEADER);
    {
        uint8_t *big = xmalloc(g.size + 1);
        memcpy(big, g.buf, g.size);
        big[g.size] = 0;
        t_fix_file(big, g.size + 1);
        CHECK(lc_check_file(big, g.size + 1, NULL) == LC_OK);
        CHECK_ERR(lc_check_against_original(g.buf, g.size, big, g.size + 1, &d), LC_ERR_DIFF_SIZE);
        free(big);
    }

    /* TOC: swap two TOC rows. Both files stay valid; the TOC differs. */
    memcpy(m, g.buf, g.size);
    {
        uint8_t tmp[24];
        uint8_t *r0 = m + 16 + 0x5004, *r1 = r0 + 24;
        memcpy(tmp, r0, 24); memcpy(r0, r1, 24); memcpy(r1, tmp, 24);
        t_fix_file(m, g.size);
        CHECK(lc_check_file(m, g.size, NULL) == LC_OK);
        CHECK_ERR(lc_check_against_original(g.buf, g.size, m, g.size, &d), LC_ERR_DIFF_TOC); CHECK_ERR(lc_check_against_original_ex(g.buf, g.size, m, g.size, LC_CMP_PALETTE, &d), LC_ERR_DIFF_TOC);
    }

    /* random pixel edits: always accepted, exact id list */
    for (int it = 0; it < 400; it++) {
        memcpy(m, g.buf, g.size);
        uint8_t touched[LC_TOC_MAX_ENTRIES] = { 0 };
        int edits = 1 + (int)rnd_below(5);
        for (int e = 0; e < edits; e++) {
            int k = find_ent(&g, 1, 1, (int)rnd_below(3));
            if (k < 0) k = a;
            edit_pixels(&g, m, k);
            touched[k] = 1;
        }
        t_fix_file(m, g.size);
        CHECK_ERR(lc_check_against_original(g.buf, g.size, m, g.size, &d), LC_OK);
        uint32_t want = 0;
        for (uint32_t k = 0; k < g.n; k++)
            if (touched[k]) want++;
        CHECK(d.changed_count == want);
        for (uint32_t i = 0; i < d.changed_count; i++) {
            int found = 0;
            for (uint32_t k = 0; k < g.n; k++)
                if (touched[k] && g.ent[k].id == d.changed_ids[i]) found = 1;
            CHECK(found);
        }
    }
    CHECK_ERR(lc_check_against_original(NULL, 0, g.buf, g.size, NULL), LC_ERR_NULL_ARG);
    free(m);
    gen_free(&g);
}

/* ------------------------------------------------------------------------ */
/* 3) Allow list                                                             */
/* ------------------------------------------------------------------------ */

static void test_allowlist(void)
{
    gen_file g1, g2;
    gen_make(&g1, 3, 16, 10, 1, 1);
    gen_make(&g2, 3, 16, 10, 1, 1);
    lc_allow_entry list[3];
    memset(list, 0, sizeof list);
    list[0].name = "other";
    memset(list[0].sha256, 0xAB, 32);
    lc_sha256(g2.buf, g2.size, list[1].sha256);
    list[1].name = NULL;
    lc_sha256(g1.buf, g1.size, list[2].sha256);
    list[2].name = "g1";
    CHECK(lc_allowlist_find(list, 3, g1.buf, g1.size) == 2);
    CHECK(lc_allowlist_find(list, 3, g2.buf, g2.size) == 1);
    CHECK(lc_allowlist_find(list, 1, g1.buf, g1.size) == -1);
    CHECK(lc_allowlist_find(list, 0, g1.buf, g1.size) == -1);
    CHECK(lc_allowlist_find(NULL, 3, g1.buf, g1.size) == -1);
    CHECK(lc_allowlist_find(list, 3, g1.buf, g1.size - 1) == -1);
    gen_free(&g1);
    gen_free(&g2);
}

/* ------------------------------------------------------------------------ */
/* 4) lc_run with a fake pad and fault injection                             */
/* ------------------------------------------------------------------------ */

enum {
    OP_READ, OP_LOAD, OP_SET_UPDATE, OP_SET_NORMAL, OP_BEGIN, OP_POLL,
    OP_ACTIVATE, OP_ABORT, OP_NOW, OP_SLEEP, OP__COUNT
};
static const char *const op_names[OP__COUNT] = {
    "read_pad", "load_staged", "set_pad_state(UPDATE)", "set_pad_state(NORMAL)",
    "begin_update", "poll_update", "activate", "abort_update", "now_ms", "sleep_ms"
};

typedef struct fault {
    int fail_nth[OP__COUNT];   /* the Nth call (1-based) fails; 0 = never */
    int fail_from[OP__COUNT];  /* every call from the Nth on fails; 0 = never */
    int polls_to_done;         /* poll returns DONE from this call on; 0 = never */
    int poll_fail_at;          /* poll returns FAILED on this call */
    int poll_disc_at;          /* poll returns DISCONNECTED on this call */
    int poll_weird_at;         /* poll returns an out-of-range status */
    int battery_drop_at_read;  /* battery becomes 2 on this read */
    int charger_drop_at_read;
    int lang_change_at_read;
    int bank_change_at_read;
    int version_change_at_read;
    int staged_flip_at_load;   /* load returns a copy with one byte flipped */
    int staged_mutate_after_load; /* backing store changes after the load */
    int lie_size;              /* load reports cap + 1 bytes */
    int clock_jump_at_now;     /* now_ms jumps forward on this call */
    int clock_back_at_now;     /* now_ms jumps backwards on this call */
    int clock_frozen;          /* now_ms never advances, sleep does nothing */
} fault;

typedef struct ev {
    int op;
    int32_t rc;
    lc_poll_status poll;
    lc_pad_state st;
    int data_ok;
} ev;

#define MAX_EV 2048

typedef struct fake {
    fault f;
    lc_pad_state st;
    uint8_t *store;            /* staged file as stored on "disk" */
    size_t store_size;
    const uint8_t *good;       /* the verified good file */
    size_t good_size;
    int calls[OP__COUNT];
    ev ev[MAX_EV];
    int nev;
    int overflow;
    int bad_mode;
    uint64_t t;
} fake;

static int should_fail(fake *k, int op)
{
    int n = k->calls[op];
    return (k->f.fail_nth[op] && n == k->f.fail_nth[op]) ||
           (k->f.fail_from[op] && n >= k->f.fail_from[op]);
}

static ev *push(fake *k, int op)
{
    if (k->nev >= MAX_EV) {
        k->overflow = 1;
        return NULL;
    }
    ev *e = &k->ev[k->nev++];
    memset(e, 0, sizeof *e);
    e->op = op;
    return e;
}

static int32_t f_read(void *ctx, lc_pad_state *out)
{
    fake *k = ctx;
    int n = ++k->calls[OP_READ];
    if (n == k->f.battery_drop_at_read) k->st.battery = 2;
    if (n == k->f.charger_drop_at_read) k->st.charger = false;
    if (n == k->f.lang_change_at_read) k->st.lang ^= 1;
    if (n == k->f.bank_change_at_read) k->st.bank ^= 1;
    if (n == k->f.version_change_at_read) k->st.version ^= 1;
    ev *e = push(k, OP_READ);
    int32_t rc = should_fail(k, OP_READ) ? -101 : 0;
    if (rc == 0) *out = k->st;
    if (e) { e->rc = rc; e->st = k->st; }
    return rc;
}

static int32_t f_load(void *ctx, uint8_t *buf, size_t cap, size_t *out_size)
{
    fake *k = ctx;
    int n = ++k->calls[OP_LOAD];
    ev *e = push(k, OP_LOAD);
    int32_t rc = 0;
    if (should_fail(k, OP_LOAD)) {
        rc = -102;
    } else if (k->f.lie_size) {
        *out_size = cap + 1;
    } else if (k->store_size > cap) {
        rc = -103;
    } else {
        memcpy(buf, k->store, k->store_size);
        *out_size = k->store_size;
        if (n == k->f.staged_flip_at_load)
            buf[k->store_size / 2] ^= 0x40;
        if (k->f.staged_mutate_after_load)
            k->store[k->store_size / 3] ^= 0x01;
    }
    if (e) e->rc = rc;
    return rc;
}

static int32_t f_set(void *ctx, lc_pad_mode mode)
{
    fake *k = ctx;
    int op = mode == LC_PAD_UPDATE ? OP_SET_UPDATE : OP_SET_NORMAL;
    if (mode != LC_PAD_UPDATE && mode != LC_PAD_NORMAL) k->bad_mode = 1;
    k->calls[op]++;
    ev *e = push(k, op);
    int32_t rc = should_fail(k, op) ? -104 : 0;
    if (e) e->rc = rc;
    return rc;
}

static int32_t f_begin(void *ctx, const uint8_t *data, size_t size)
{
    fake *k = ctx;
    k->calls[OP_BEGIN]++;
    ev *e = push(k, OP_BEGIN);
    int32_t rc = should_fail(k, OP_BEGIN) ? -105 : 0;
    if (e) {
        e->rc = rc;
        e->data_ok = data != NULL && size == k->good_size &&
                     memcmp(data, k->good, size) == 0;
    }
    return rc;
}

static lc_poll_status f_poll(void *ctx, int32_t *code)
{
    fake *k = ctx;
    int n = ++k->calls[OP_POLL];
    if (!k->f.clock_frozen) k->t += 1;
    lc_poll_status st = LC_POLL_BUSY;
    *code = 0;
    if (should_fail(k, OP_POLL) || n == k->f.poll_fail_at) {
        st = LC_POLL_FAILED;
        *code = -106;
    } else if (n == k->f.poll_disc_at) {
        st = LC_POLL_DISCONNECTED;
        *code = -109;
    } else if (n == k->f.poll_weird_at) {
        st = (lc_poll_status)77;
    } else if (k->f.polls_to_done && n >= k->f.polls_to_done) {
        st = LC_POLL_DONE;
    }
    ev *e = push(k, OP_POLL);
    if (e) { e->poll = st; e->rc = *code; }
    return st;
}

static int32_t f_activate(void *ctx)
{
    fake *k = ctx;
    k->calls[OP_ACTIVATE]++;
    ev *e = push(k, OP_ACTIVATE);
    int32_t rc = should_fail(k, OP_ACTIVATE) ? -107 : 0;
    if (rc == 0) k->st.bank ^= 0x10;     /* the pad switches banks */
    if (e) e->rc = rc;
    return rc;
}

static int32_t f_abort(void *ctx)
{
    fake *k = ctx;
    k->calls[OP_ABORT]++;
    ev *e = push(k, OP_ABORT);
    int32_t rc = should_fail(k, OP_ABORT) ? -108 : 0;
    if (e) e->rc = rc;
    return rc;
}

static uint64_t f_now(void *ctx)
{
    fake *k = ctx;
    int n = ++k->calls[OP_NOW];
    if (n == k->f.clock_jump_at_now) k->t += 10000000u;
    if (n == k->f.clock_back_at_now) k->t -= 5000u;   /* wraps if needed */
    return k->t;
}

static void f_sleep(void *ctx, uint32_t ms)
{
    fake *k = ctx;
    k->calls[OP_SLEEP]++;
    if (!k->f.clock_frozen) k->t += ms;
}

static void f_log(void *ctx, const char *msg)
{
    (void)ctx;
    (void)msg;
}

/* Shared fixture */
static gen_file g_fx;              /* the good staged file */
static uint8_t *g_bad_crc;         /* same file with a broken CRC */
static lc_allow_entry g_allow[3];
static uint8_t *g_buf;
static size_t g_buf_cap;

static void fixture_init(void)
{
    gen_make(&g_fx, 4, 12, 40, 5, 0x0203);
    g_bad_crc = dup_bytes(g_fx.buf, g_fx.size);
    g_bad_crc[16 + 0x2000] ^= 0x01;   /* block 2 content: CRC mismatch */
    memset(g_allow, 0, sizeof g_allow);
    memset(g_allow[0].sha256, 0x5A, 32);
    g_allow[0].name = "unrelated";
    lc_sha256(g_fx.buf, g_fx.size, g_allow[1].sha256);
    g_allow[1].name = "good";
    lc_sha256(g_bad_crc, g_fx.size, g_allow[2].sha256);
    g_allow[2].name = "listed-but-broken";
    g_buf_cap = g_fx.size + 64;
    g_buf = xmalloc(g_buf_cap);
}

static void fixture_free(void)
{
    free(g_buf);
    free(g_bad_crc);
    gen_free(&g_fx);
}

static lc_request base_req(void)
{
    lc_request r;
    memset(&r, 0, sizeof r);
    r.allow = g_allow;
    r.allow_count = 3;
    r.buf = g_buf;
    r.buf_cap = g_buf_cap;
    r.file_version = 0x0203;
    r.confirmed = true;
    r.dry_run = false;
    r.transfer_timeout_ms = 2000;
    r.poll_interval_ms = 10;
    r.restore_timeout_ms = 300;
    return r;
}

static void fake_init(fake *k, const fault *f, const uint8_t *staged, size_t staged_size)
{
    memset(k, 0, sizeof *k);
    if (f) k->f = *f;
    k->st.lang = 5;
    k->st.version = 0x0203;
    k->st.bank = 1;
    k->st.battery = 5;
    k->st.charger = true;
    k->store = dup_bytes(staged, staged_size);
    k->store_size = staged_size;
    k->good = g_fx.buf;
    k->good_size = g_fx.size;
    k->t = 1000;
}

static lc_ops fake_ops(fake *k)
{
    lc_ops o;
    o.ctx = k;
    o.read_pad = f_read;
    o.load_staged = f_load;
    o.set_pad_state = f_set;
    o.begin_update = f_begin;
    o.poll_update = f_poll;
    o.activate = f_activate;
    o.abort_update = f_abort;
    o.now_ms = f_now;
    o.sleep_ms = f_sleep;
    o.log = f_log;
    return o;
}

/*
 * The invariant checker. Looks only at the recorded call sequence and the
 * report; counts violations. `verbose` prints them.
 */
static int check_invariants(const fake *k, const lc_request *req, const lc_report *rep,
                            lc_outcome ret, int verbose, const char *label)
{
    int v = 0;
#define VIOL(msg)                                                            \
    do {                                                                     \
        v++;                                                                 \
        if (verbose) fprintf(stderr, "    [%s] violation: %s\n", label, msg); \
    } while (0)

    if (k->overflow) VIOL("event log overflow (runaway loop)");
    if (k->bad_mode) VIOL("set_pad_state with an unknown mode");
    if (ret != rep->outcome) VIOL("return value != report outcome");

    int n_act = 0, n_begin = 0, n_abort = 0, n_setu = 0;
    int read_seen = 0, have_start = 0, update_ok = 0, begin_ok = 0;
    int done_seen = 0, recheck_ok = 0, aborted = 0, activated = 0;
    int32_t act_rc = 0;
    int last_setu = -1, last_setn = -1, last_setn_ok = 0, setn_ok_after_u = 0;
    int read_after_act_ok = 0;
    lc_pad_state start;
    memset(&start, 0, sizeof start);

    for (int i = 0; i < k->nev; i++) {
        const ev *e = &k->ev[i];
        switch (e->op) {
        case OP_READ:
            if (!read_seen) {
                read_seen = 1;
                if (e->rc == 0) { start = e->st; have_start = 1; }
            } else if (activated) {
                read_after_act_ok = e->rc == 0;
            } else if (done_seen) {
                recheck_ok = e->rc == 0 && have_start && e->st.lang == start.lang &&
                             e->st.bank == start.bank;
            }
            break;
        case OP_SET_UPDATE:
            n_setu++;
            last_setu = i;
            setn_ok_after_u = 0;
            update_ok = e->rc == 0;
            if (activated) VIOL("set_pad_state(UPDATE) after activate");
            break;
        case OP_SET_NORMAL:
            if (last_setu < 0) VIOL("set_pad_state(NORMAL) without UPDATE first");
            if (setn_ok_after_u) VIOL("set_pad_state(NORMAL) again after it succeeded");
            last_setn = i;
            last_setn_ok = e->rc == 0;
            if (e->rc == 0) setn_ok_after_u = 1;
            break;
        case OP_BEGIN:
            n_begin++;
            if (!update_ok) VIOL("begin_update without successful UPDATE state");
            if (!e->data_ok) VIOL("begin_update with bytes other than the verified file");
            if (!have_start) {
                VIOL("begin_update without a successful first read");
            } else {
                if (start.battery < 4 || start.battery > 6) VIOL("begin_update with low battery");
                if (!start.charger) VIOL("begin_update without charger");
                if (start.version != req->file_version) VIOL("begin_update with version mismatch");
            }
            if (!req->confirmed) VIOL("begin_update without confirmation");
            if (req->dry_run) VIOL("begin_update in dry run");
            if (activated) VIOL("begin_update after activate");
            begin_ok = e->rc == 0;
            break;
        case OP_POLL:
            if (!begin_ok) VIOL("poll without a started transfer");
            if (activated) VIOL("poll after activate");
            if (aborted) VIOL("poll after abort");
            done_seen = e->poll == LC_POLL_DONE;
            break;
        case OP_ACTIVATE:
            n_act++;
            if (!begin_ok) VIOL("activate without a started transfer");
            if (!done_seen) VIOL("activate without confirmed transfer completion");
            if (!recheck_ok) VIOL("activate without a matching re-read just before");
            if (aborted) VIOL("activate after abort");
            if (req->dry_run) VIOL("activate in dry run");
            activated = 1;
            act_rc = e->rc;
            break;
        case OP_ABORT:
            n_abort++;
            if (n_begin == 0) VIOL("abort without begin");
            if (activated) VIOL("abort after activate");
            aborted = 1;
            break;
        default:
            break;
        }
    }

    if (n_act > 1) VIOL("activate called more than once");
    if (n_begin > 1) VIOL("begin_update called more than once (retry)");
    if (n_abort > 1) VIOL("abort called more than once");
    if (n_begin == 1 && n_act == 0 && n_abort != 1) VIOL("transfer started, not activated, but not aborted");
    if (n_setu > 0) {
        if (last_setn < last_setu) VIOL("UPDATE state never followed by NORMAL");
        if (last_setn_ok != (int)rep->restored_normal) VIOL("restored_normal does not match the calls");
    } else if (k->calls[OP_SET_NORMAL] != 0) {
        VIOL("NORMAL without UPDATE");
    }
    if (rep->restore_attempts != (uint32_t)k->calls[OP_SET_NORMAL]) VIOL("restore_attempts mismatch");
    if (rep->activate_called != (n_act == 1)) VIOL("activate_called mismatch");
    if (rep->begin_called != (n_begin == 1)) VIOL("begin_called mismatch");
    if (rep->abort_called != (n_abort == 1)) VIOL("abort_called mismatch");
    if (rep->entered_update != (n_setu == 1)) VIOL("entered_update mismatch");

    if (n_act) {
        if (rep->outcome != LC_OUT_SUCCESS && rep->outcome != LC_OUT_UNKNOWN)
            VIOL("activate called but outcome is neither SUCCESS nor UNKNOWN");
        if (act_rc != 0 && rep->outcome != LC_OUT_UNKNOWN)
            VIOL("activate failed but outcome is not UNKNOWN");
    } else if (rep->outcome == LC_OUT_SUCCESS || rep->outcome == LC_OUT_UNKNOWN) {
        VIOL("SUCCESS/UNKNOWN without activate");
    }
    if (rep->outcome == LC_OUT_SUCCESS && (act_rc != 0 || !read_after_act_ok || !rep->have_after))
        VIOL("SUCCESS without a successful activate and read-back");
    if ((rep->outcome == LC_OUT_NOT_STARTED || rep->outcome == LC_OUT_DRY_RUN_OK) &&
        (n_setu || n_begin))
        VIOL("NOT_STARTED/DRY_RUN but the pad was touched");
    if (rep->outcome == LC_OUT_ABORTED && n_setu != 1) VIOL("ABORTED without touching the pad");
    if (req->dry_run && (n_setu || n_begin || n_act || n_abort))
        VIOL("dry run touched the pad");

    const char *m = rep->message_ko;
    if (m == NULL || m[0] == '\0' || strchr(m, '\n') != NULL) {
        VIOL("message missing or not one line");
    } else {
        if ((rep->outcome == LC_OUT_NOT_STARTED || rep->outcome == LC_OUT_ABORTED) &&
            strstr(m, "쓰기 전 화면 그대로") == NULL)
            VIOL("not-activated message does not say the pad is unchanged");
        if (rep->outcome == LC_OUT_UNKNOWN && strstr(m, "알 수 없") == NULL)
            VIOL("unknown message does not say unknown");
        if (rep->outcome == LC_OUT_SUCCESS && strstr(m, "적용했") == NULL)
            VIOL("success message does not say applied");
        if (rep->outcome == LC_OUT_DRY_RUN_OK && strstr(m, "아무것도 쓰지") == NULL)
            VIOL("dry-run message does not say nothing was written");
    }

    /* Loops are bounded. */
    uint64_t pcap = (uint64_t)req->transfer_timeout_ms / req->poll_interval_ms * 4u + 8u;
    uint64_t rcap = (uint64_t)req->restore_timeout_ms / req->poll_interval_ms * 4u + 8u;
    if ((uint64_t)k->calls[OP_POLL] > pcap) VIOL("too many polls");
    if ((uint64_t)k->calls[OP_SET_NORMAL] > rcap) VIOL("too many restore attempts");
#undef VIOL
    return v;
}

typedef lc_outcome (*run_fn)(const lc_ops *, const lc_request *, lc_report *);

typedef struct run_result {
    lc_report rep;
    lc_outcome ret;
    int violations;
    int calls[OP__COUNT];
} run_result;

static run_result run_case(run_fn fn, const fault *f, const lc_request *req,
                           const uint8_t *staged, size_t staged_size,
                           int verbose, const char *label)
{
    static fake k;   /* large; keep it off the stack */
    run_result r;
    memset(&r, 0, sizeof r);
    fake_init(&k, f, staged, staged_size);
    lc_ops o = fake_ops(&k);
    r.ret = fn(&o, req, &r.rep);
    r.violations = check_invariants(&k, req, &r.rep, r.ret, verbose, label);
    memcpy(r.calls, k.calls, sizeof r.calls);
    free(k.store);
    return r;
}

/* ---- deliberately wrong sequencers, to prove the checker catches them ---- */

enum {
    MUT_NONE = 0,
    MUT_ACTIVATE_ON_TIMEOUT = 1,    /* activates after the poll loop whatever happened */
    MUT_NO_RECHECK = 2,             /* skips the re-read right before activate */
    MUT_NO_RESTORE_ON_BEGIN_FAIL = 4,
    MUT_RETRY_BEGIN = 8,            /* tries begin_update a second time */
    MUT_ACTIVATE_BEFORE_POLL = 16   /* activates right after begin_update */
};

static int g_mut;

static const char *mut_message(lc_outcome o)
{
    switch (o) {
    case LC_OUT_DRY_RUN_OK: return "점검만 했습니다. 패드에는 아무것도 쓰지 않았습니다.";
    case LC_OUT_SUCCESS: return "새 언어 그림을 적용했습니다.";
    case LC_OUT_UNKNOWN: return "결과를 알 수 없습니다.";
    default: return "패드는 쓰기 전 화면 그대로입니다.";
    }
}

/* A second, independent implementation of the sequence. With g_mut == 0 it
 * must pass the checker everywhere; each MUT_ flag injects one ordering bug. */
static lc_outcome mutant_run(const lc_ops *o, const lc_request *q, lc_report *rep)
{
    memset(rep, 0, sizeof *rep);
    rep->outcome = LC_OUT_NOT_STARTED;
    rep->allow_index = -1;
    size_t sz = 0;
    int transfer_ok = 0;
    if (o->read_pad(o->ctx, &rep->before) != 0) goto out;
    rep->have_before = true;
    if (rep->before.battery > 6 || rep->before.version != q->file_version ||
        rep->before.battery < 4 || !rep->before.charger || !q->confirmed)
        goto out;
    if (o->load_staged(o->ctx, q->buf, q->buf_cap, &sz) != 0 || sz == 0 || sz > q->buf_cap)
        goto out;
    if (lc_allowlist_find(q->allow, q->allow_count, q->buf, sz) < 0) goto out;
    if (lc_check_file(q->buf, sz, NULL) != LC_OK) goto out;
    if ((uint16_t)((q->buf[1] << 8) | q->buf[2]) != q->file_version) goto out;
    if (q->dry_run) { rep->outcome = LC_OUT_DRY_RUN_OK; goto out; }

    rep->outcome = LC_OUT_ABORTED;
    rep->entered_update = true;
    if (o->set_pad_state(o->ctx, LC_PAD_UPDATE) != 0) goto restore;
    rep->begin_called = true;
    if (o->begin_update(o->ctx, q->buf, sz) != 0) {
        if (g_mut & MUT_RETRY_BEGIN) {
            if (o->begin_update(o->ctx, q->buf, sz) != 0) {
                rep->abort_called = true; o->abort_update(o->ctx); goto restore;
            }
        } else {
            rep->abort_called = true;
            o->abort_update(o->ctx);
            if (g_mut & MUT_NO_RESTORE_ON_BEGIN_FAIL) goto out;
            goto restore;
        }
    }
    if (g_mut & MUT_ACTIVATE_BEFORE_POLL) {
        rep->activate_called = true;
        rep->outcome = o->activate(o->ctx) == 0 ? LC_OUT_SUCCESS : LC_OUT_UNKNOWN;
        if (o->read_pad(o->ctx, &rep->after) == 0) rep->have_after = true;
        else rep->outcome = LC_OUT_UNKNOWN;
        goto restore;
    }
    {
        uint64_t t0 = o->now_ms(o->ctx);
        uint64_t cap = (uint64_t)q->transfer_timeout_ms / q->poll_interval_ms * 4u + 8u;
        for (uint64_t i = 0;; i++) {
            int32_t c;
            lc_poll_status st = o->poll_update(o->ctx, &c);
            if (st == LC_POLL_DONE) { transfer_ok = 1; break; }
            if (st != LC_POLL_BUSY) break;
            if (o->now_ms(o->ctx) - t0 >= q->transfer_timeout_ms || i + 1 >= cap) break;
            o->sleep_ms(o->ctx, q->poll_interval_ms);
        }
    }
    if (!transfer_ok && !(g_mut & MUT_ACTIVATE_ON_TIMEOUT)) {
        rep->abort_called = true; o->abort_update(o->ctx); goto restore;
    }
    if (!(g_mut & MUT_NO_RECHECK)) {
        lc_pad_state now;
        if (o->read_pad(o->ctx, &now) != 0 || now.lang != rep->before.lang ||
            now.bank != rep->before.bank) {
            rep->abort_called = true; o->abort_update(o->ctx); goto restore;
        }
    }
    rep->activate_called = true;
    rep->outcome = LC_OUT_UNKNOWN;
    {
        int32_t rc = o->activate(o->ctx);
        int rd = o->read_pad(o->ctx, &rep->after) == 0;
        rep->have_after = rd;
        if (rc == 0 && rd) rep->outcome = LC_OUT_SUCCESS;
    }
restore:
    {
        uint64_t t0 = o->now_ms(o->ctx);
        uint64_t cap = (uint64_t)q->restore_timeout_ms / q->poll_interval_ms * 4u + 8u;
        for (uint64_t i = 0;; i++) {
            rep->restore_attempts++;
            if (o->set_pad_state(o->ctx, LC_PAD_NORMAL) == 0) { rep->restored_normal = true; break; }
            if (o->now_ms(o->ctx) - t0 >= q->restore_timeout_ms || i + 1 >= cap) break;
            o->sleep_ms(o->ctx, q->poll_interval_ms);
        }
    }
out:
    rep->message_ko = mut_message(rep->outcome);
    return rep->outcome;
}

/* ---- the scenario matrix ---- */

typedef struct matrix_stats {
    long runs;
    long violations;
    long outcome[5];
} matrix_stats;

static void tally(matrix_stats *s, const run_result *r)
{
    s->runs++;
    s->violations += r->violations;
    if ((unsigned)r->ret < 5) s->outcome[r->ret]++;
}

/* Runs every scenario with `fn`; returns the total violation count. */
static matrix_stats run_matrix(run_fn fn, int verbose)
{
    matrix_stats s;
    memset(&s, 0, sizeof s);
    char label[160];
    static const int fail_ops[] = {
        OP_READ, OP_LOAD, OP_SET_UPDATE, OP_SET_NORMAL, OP_BEGIN, OP_POLL, OP_ACTIVATE, OP_ABORT
    };
    /* base scenarios */
    fault bases[6];
    memset(bases, 0, sizeof bases);
    bases[0].polls_to_done = 5;                          /* nominal */
    bases[1].polls_to_done = 5; bases[1].poll_fail_at = 3;   /* transfer fails */
    bases[2].polls_to_done = 0;                          /* never completes: timeout */
    bases[3].polls_to_done = 5; bases[3].poll_disc_at = 2;   /* disconnect */
    bases[4].polls_to_done = 1;                          /* done at once */
    bases[5].polls_to_done = 5; bases[5].poll_weird_at = 2;  /* unknown status */
    for (int b = 0; b < 6; b++) {
        for (int dry = 0; dry <= 1; dry++) {
            lc_request req = base_req();
            req.dry_run = dry != 0;
            snprintf(label, sizeof label, "base%d%s", b, dry ? " dry" : "");
            run_result r = run_case(fn, &bases[b], &req, g_fx.buf, g_fx.size, verbose, label);
            tally(&s, &r);
            for (size_t oi = 0; oi < sizeof fail_ops / sizeof fail_ops[0]; oi++) {
                int op = fail_ops[oi];
                for (int n = 1; n <= 8; n++) {
                    for (int persistent = 0; persistent <= 1; persistent++) {
                        fault f = bases[b];
                        if (persistent) f.fail_from[op] = n; else f.fail_nth[op] = n;
                        snprintf(label, sizeof label, "base%d%s %s call %d %s", b,
                                 dry ? " dry" : "", op_names[op], n,
                                 persistent ? "onwards fails" : "fails");
                        run_result rr = run_case(fn, &f, &req, g_fx.buf, g_fx.size, verbose, label);
                        tally(&s, &rr);
                    }
                }
            }
        }
    }
    lc_request req = base_req();
    /* pad state changes on each read */
    for (int n = 1; n <= 4; n++) {
        fault f;
        memset(&f, 0, sizeof f);
        f.polls_to_done = 4;
        int *fields[5];
        fault tmp = f;
        (void)tmp;
        for (int w = 0; w < 5; w++) {
            fault g = f;
            fields[0] = &g.battery_drop_at_read;
            fields[1] = &g.charger_drop_at_read;
            fields[2] = &g.lang_change_at_read;
            fields[3] = &g.bank_change_at_read;
            fields[4] = &g.version_change_at_read;
            *fields[w] = n;
            snprintf(label, sizeof label, "state change %d at read %d", w, n);
            run_result r = run_case(fn, &g, &req, g_fx.buf, g_fx.size, verbose, label);
            tally(&s, &r);
        }
    }
    /* clocks */
    for (int n = 1; n <= 12; n++) {
        fault f;
        memset(&f, 0, sizeof f);
        f.polls_to_done = 6;
        f.clock_jump_at_now = n;
        snprintf(label, sizeof label, "clock jump at now %d", n);
        run_result r = run_case(fn, &f, &req, g_fx.buf, g_fx.size, verbose, label);
        tally(&s, &r);
        f.clock_jump_at_now = 0;
        f.clock_back_at_now = n;
        snprintf(label, sizeof label, "clock back at now %d", n);
        r = run_case(fn, &f, &req, g_fx.buf, g_fx.size, verbose, label);
        tally(&s, &r);
    }
    {
        fault f;
        memset(&f, 0, sizeof f);
        f.clock_frozen = 1;                         /* never done, clock stuck */
        run_result r = run_case(fn, &f, &req, g_fx.buf, g_fx.size, verbose, "frozen clock");
        tally(&s, &r);
        f.fail_from[OP_SET_NORMAL] = 1;             /* and restore always fails */
        r = run_case(fn, &f, &req, g_fx.buf, g_fx.size, verbose, "frozen clock, restore fails");
        tally(&s, &r);
    }
    /* staged file problems */
    {
        fault f;
        memset(&f, 0, sizeof f);
        f.polls_to_done = 3;
        f.staged_flip_at_load = 1;
        run_result r = run_case(fn, &f, &req, g_fx.buf, g_fx.size, verbose, "staged flipped");
        tally(&s, &r);
        memset(&f, 0, sizeof f);
        f.polls_to_done = 3;
        f.staged_mutate_after_load = 1;
        r = run_case(fn, &f, &req, g_fx.buf, g_fx.size, verbose, "staged changed after load");
        tally(&s, &r);
        memset(&f, 0, sizeof f);
        f.polls_to_done = 3;
        f.lie_size = 1;
        r = run_case(fn, &f, &req, g_fx.buf, g_fx.size, verbose, "load lies about size");
        tally(&s, &r);
        memset(&f, 0, sizeof f);
        f.polls_to_done = 3;
        r = run_case(fn, &f, &req, g_bad_crc, g_fx.size, verbose, "listed but broken file");
        tally(&s, &r);
        gen_file other;
        gen_make(&other, 4, 12, 40, 5, 0x0203);
        r = run_case(fn, &f, &req, other.buf, other.size, verbose, "valid but not listed");
        tally(&s, &r);
        gen_free(&other);
        lc_request small = req;
        small.buf_cap = g_fx.size - 1;
        r = run_case(fn, &f, &small, g_fx.buf, g_fx.size, verbose, "buffer too small");
        tally(&s, &r);
        lc_request unconfirmed = req;
        unconfirmed.confirmed = false;
        r = run_case(fn, &f, &unconfirmed, g_fx.buf, g_fx.size, verbose, "not confirmed");
        tally(&s, &r);
    }
    /* random combinations */
    for (int it = 0; it < 1500; it++) {
        fault f;
        memset(&f, 0, sizeof f);
        f.polls_to_done = (int)rnd_below(8);
        int faults = 1 + (int)rnd_below(3);
        for (int j = 0; j < faults; j++) {
            switch (rnd_below(10)) {
            case 0: f.fail_nth[fail_ops[rnd_below(8)]] = 1 + (int)rnd_below(6); break;
            case 1: f.fail_from[fail_ops[rnd_below(8)]] = 1 + (int)rnd_below(6); break;
            case 2: f.poll_fail_at = 1 + (int)rnd_below(8); break;
            case 3: f.poll_disc_at = 1 + (int)rnd_below(8); break;
            case 4: f.lang_change_at_read = 1 + (int)rnd_below(3); break;
            case 5: f.bank_change_at_read = 1 + (int)rnd_below(3); break;
            case 6: f.battery_drop_at_read = 1 + (int)rnd_below(3); break;
            case 7: f.clock_jump_at_now = 1 + (int)rnd_below(10); break;
            case 8: f.staged_flip_at_load = 1; break;
            default: f.clock_back_at_now = 1 + (int)rnd_below(10); break;
            }
        }
        lc_request rq = base_req();
        rq.dry_run = rnd_below(10) == 0;
        snprintf(label, sizeof label, "random %d", it);
        run_result r = run_case(fn, &f, &rq, g_fx.buf, g_fx.size, verbose, label);
        tally(&s, &r);
    }
    return s;
}

static void expect_run(const char *label, const fault *f, lc_request req,
                       const uint8_t *staged, size_t staged_size,
                       lc_outcome want, lc_reason want_reason, lc_stage want_stage)
{
    run_result r = run_case(lc_run, f, &req, staged, staged_size, 1, label);
    CHECK(r.violations == 0);
    if (r.ret != want || r.rep.reason != want_reason || r.rep.stage != want_stage)
        fprintf(stderr, "  %s: got %s/%s/%s want %s/%s/%s\n", label,
                lc_outcome_name(r.ret), lc_reason_name(r.rep.reason), lc_stage_name(r.rep.stage),
                lc_outcome_name(want), lc_reason_name(want_reason), lc_stage_name(want_stage));
    CHECK(r.ret == want);
    CHECK(r.rep.reason == want_reason);
    CHECK(r.rep.stage == want_stage);
}

static void test_run_expectations(void)
{
    fault f;
    lc_request req;

    memset(&f, 0, sizeof f);
    f.polls_to_done = 5;
    req = base_req();
    {
        run_result r = run_case(lc_run, &f, &req, g_fx.buf, g_fx.size, 1, "nominal");
        CHECK(r.ret == LC_OUT_SUCCESS);
        CHECK(r.rep.activate_called && r.rep.transfer_confirmed && r.rep.restored_normal);
        CHECK(r.rep.allow_index == 1);
        CHECK(r.rep.have_before && r.rep.have_after);
        CHECK(r.rep.after.bank == (r.rep.before.bank ^ 0x10u));
        CHECK(r.calls[OP_ACTIVATE] == 1 && r.calls[OP_BEGIN] == 1 && r.calls[OP_ABORT] == 0);
        CHECK(strcmp(r.rep.message_ko, "새 언어 그림을 적용했습니다.") == 0);
    }
    expect_run("nominal", &f, req, g_fx.buf, g_fx.size, LC_OUT_SUCCESS, LC_R_NONE, LC_STAGE_DONE);

    req.dry_run = true;
    expect_run("dry run", &f, req, g_fx.buf, g_fx.size, LC_OUT_DRY_RUN_OK, LC_R_NONE, LC_STAGE_VERIFY_STAGED);
    req = base_req();

    fault g = f;
    g.fail_nth[OP_READ] = 1;
    expect_run("first read fails", &g, req, g_fx.buf, g_fx.size, LC_OUT_NOT_STARTED, LC_R_READ_FAILED, LC_STAGE_READ_STATE);
    g = f; g.fail_nth[OP_READ] = 2;
    expect_run("recheck read fails", &g, req, g_fx.buf, g_fx.size, LC_OUT_ABORTED, LC_R_RECHECK_READ_FAILED, LC_STAGE_RECHECK);
    g = f; g.fail_nth[OP_READ] = 3;
    expect_run("final read fails", &g, req, g_fx.buf, g_fx.size, LC_OUT_UNKNOWN, LC_R_FINAL_READ_FAILED, LC_STAGE_FINAL_READ);
    g = f; g.battery_drop_at_read = 1;
    expect_run("battery low", &g, req, g_fx.buf, g_fx.size, LC_OUT_NOT_STARTED, LC_R_BATTERY_LOW, LC_STAGE_PRECHECK);
    g = f; g.charger_drop_at_read = 1;
    expect_run("no charger", &g, req, g_fx.buf, g_fx.size, LC_OUT_NOT_STARTED, LC_R_NO_CHARGER, LC_STAGE_PRECHECK);
    g = f; g.version_change_at_read = 1;
    expect_run("version mismatch", &g, req, g_fx.buf, g_fx.size, LC_OUT_NOT_STARTED, LC_R_VERSION_MISMATCH, LC_STAGE_PRECHECK);
    g = f; g.lang_change_at_read = 2;
    expect_run("language changed", &g, req, g_fx.buf, g_fx.size, LC_OUT_ABORTED, LC_R_STATE_CHANGED, LC_STAGE_RECHECK);
    g = f; g.bank_change_at_read = 2;
    expect_run("bank changed", &g, req, g_fx.buf, g_fx.size, LC_OUT_ABORTED, LC_R_STATE_CHANGED, LC_STAGE_RECHECK);
    g = f; g.fail_nth[OP_LOAD] = 1;
    expect_run("load fails", &g, req, g_fx.buf, g_fx.size, LC_OUT_NOT_STARTED, LC_R_LOAD_FAILED, LC_STAGE_VERIFY_STAGED);
    g = f; g.lie_size = 1;
    expect_run("load lies", &g, req, g_fx.buf, g_fx.size, LC_OUT_NOT_STARTED, LC_R_LOAD_BAD_SIZE, LC_STAGE_VERIFY_STAGED);
    g = f; g.staged_flip_at_load = 1;
    expect_run("staged changed", &g, req, g_fx.buf, g_fx.size, LC_OUT_NOT_STARTED, LC_R_NOT_ALLOWED, LC_STAGE_VERIFY_STAGED);
    expect_run("listed but broken", &f, req, g_bad_crc, g_fx.size, LC_OUT_NOT_STARTED, LC_R_FILE_INVALID, LC_STAGE_VERIFY_STAGED);
    g = f; g.fail_nth[OP_SET_UPDATE] = 1;
    expect_run("enter update fails", &g, req, g_fx.buf, g_fx.size, LC_OUT_ABORTED, LC_R_ENTER_FAILED, LC_STAGE_ENTER_UPDATE);
    g = f; g.fail_nth[OP_BEGIN] = 1;
    expect_run("begin fails", &g, req, g_fx.buf, g_fx.size, LC_OUT_ABORTED, LC_R_BEGIN_FAILED, LC_STAGE_BEGIN);
    g = f; g.poll_fail_at = 2;
    expect_run("transfer fails", &g, req, g_fx.buf, g_fx.size, LC_OUT_ABORTED, LC_R_TRANSFER_FAILED, LC_STAGE_TRANSFER);
    g = f; g.poll_disc_at = 3;
    expect_run("disconnect", &g, req, g_fx.buf, g_fx.size, LC_OUT_ABORTED, LC_R_DISCONNECTED, LC_STAGE_TRANSFER);
    g = f; g.polls_to_done = 0;
    expect_run("timeout", &g, req, g_fx.buf, g_fx.size, LC_OUT_ABORTED, LC_R_TIMEOUT, LC_STAGE_TRANSFER);
    g = f; g.fail_nth[OP_ACTIVATE] = 1;
    expect_run("activate fails", &g, req, g_fx.buf, g_fx.size, LC_OUT_UNKNOWN, LC_R_ACTIVATE_FAILED, LC_STAGE_ACTIVATE);

    {
        req.confirmed = false;
        expect_run("unconfirmed", &f, req, g_fx.buf, g_fx.size, LC_OUT_NOT_STARTED, LC_R_NOT_CONFIRMED, LC_STAGE_PRECHECK);
        req = base_req();
        req.file_version = 0x0204;   /* pad and request agree, file differs */
        fault h = f;
        (void)h;
        run_result r;
        static fake k;
        fake_init(&k, &f, g_fx.buf, g_fx.size);
        k.st.version = 0x0204;
        lc_ops o = fake_ops(&k);
        r.ret = lc_run(&o, &req, &r.rep);
        CHECK(check_invariants(&k, &req, &r.rep, r.ret, 1, "file version") == 0);
        CHECK(r.ret == LC_OUT_NOT_STARTED && r.rep.reason == LC_R_FILE_VERSION_MISMATCH);
        free(k.store);
        req = base_req();
    }

    /* Restore keeps trying until it works, within its time limit. */
    g = f; g.fail_nth[OP_SET_NORMAL] = 1;
    {
        fault h = g;
        h.fail_from[OP_SET_NORMAL] = 0;
        run_result r = run_case(lc_run, &h, &req, g_fx.buf, g_fx.size, 1, "restore 2nd try");
        CHECK(r.violations == 0 && r.ret == LC_OUT_SUCCESS && r.rep.restored_normal);
        CHECK(r.rep.restore_attempts == 2);
    }
    g = f; g.polls_to_done = 0; g.fail_from[OP_SET_NORMAL] = 1;
    {
        run_result r = run_case(lc_run, &g, &req, g_fx.buf, g_fx.size, 1, "restore never works");
        CHECK(r.violations == 0 && r.ret == LC_OUT_ABORTED && !r.rep.restored_normal);
        CHECK(r.rep.restore_attempts >= 2);
        CHECK(strstr(r.rep.message_ko, "되돌리지 못했") != NULL);
    }

    /* Bad arguments. */
    {
        lc_report rep;
        CHECK(lc_run(NULL, &req, &rep) == LC_OUT_NOT_STARTED && rep.reason == LC_R_BAD_ARGS);
        CHECK(rep.message_ko != NULL);
        CHECK(lc_run(NULL, NULL, NULL) == LC_OUT_NOT_STARTED);
        static fake k;
        fake_init(&k, &f, g_fx.buf, g_fx.size);
        lc_ops o = fake_ops(&k);
        o.activate = NULL;
        CHECK(lc_run(&o, &req, &rep) == LC_OUT_NOT_STARTED && rep.reason == LC_R_BAD_ARGS);
        CHECK(k.nev == 0);
        o = fake_ops(&k);
        lc_request bad = req;
        bad.poll_interval_ms = 0;
        CHECK(lc_run(&o, &bad, &rep) == LC_OUT_NOT_STARTED && rep.reason == LC_R_BAD_ARGS);
        CHECK(k.nev == 0);
        free(k.store);
    }
}

static void test_run_matrix_and_mutants(void)
{
    matrix_stats s = run_matrix(lc_run, 1);
    CHECK(s.violations == 0);
    CHECK(s.outcome[LC_OUT_SUCCESS] > 0 && s.outcome[LC_OUT_ABORTED] > 0 &&
          s.outcome[LC_OUT_UNKNOWN] > 0 && s.outcome[LC_OUT_NOT_STARTED] > 0 &&
          s.outcome[LC_OUT_DRY_RUN_OK] > 0);
    printf("  lc_run fault matrix: %ld runs, %ld violations "
           "(not started %ld, dry run %ld, aborted %ld, success %ld, unknown %ld)\n",
           s.runs, s.violations, s.outcome[0], s.outcome[1], s.outcome[2], s.outcome[3], s.outcome[4]);

    /* The reference re-implementation passes too ... */
    g_mut = MUT_NONE;
    matrix_stats m0 = run_matrix(mutant_run, 0);
    CHECK(m0.violations == 0);
    printf("  reference sequencer: %ld runs, %ld violations\n", m0.runs, m0.violations);

    /* ... and every injected ordering bug is caught. */
    static const struct { int flag; const char *name; } muts[] = {
        { MUT_ACTIVATE_ON_TIMEOUT, "activate even when the transfer did not finish" },
        { MUT_NO_RECHECK, "no re-read right before activate" },
        { MUT_NO_RESTORE_ON_BEGIN_FAIL, "no NORMAL state after begin_update failed" },
        { MUT_RETRY_BEGIN, "retry begin_update after failure" },
        { MUT_ACTIVATE_BEFORE_POLL, "activate before waiting for the transfer" },
    };
    for (size_t i = 0; i < sizeof muts / sizeof muts[0]; i++) {
        g_mut = muts[i].flag;
        matrix_stats m = run_matrix(mutant_run, 0);
        CHECK(m.violations > 0);
        printf("  wrong-order variant '%s': caught, %ld violations\n", muts[i].name, m.violations);
    }
    g_mut = MUT_NONE;
}

/* ------------------------------------------------------------------------ */

int main(void)
{
    printf("langcore tests\n");
    test_crc32();
    test_sha256();
    test_valid_files();
    test_single_byte_mutations();
    test_truncation();
    test_toc_tamper();
    test_against_original();
    test_allowlist();
    fixture_init();
    test_run_expectations();
    test_run_matrix_and_mutants();
    fixture_free();
    printf("%ld checks, %ld failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
