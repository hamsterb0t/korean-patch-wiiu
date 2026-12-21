/* Host unit tests for the kopatch engine. Synthetic data only (no console files, no keys).
 * Usage: test_engine [path-to-kopatch-cli]   (the CLI smoke test runs only when given) */
#define _POSIX_C_SOURCE 200809L
#include <stdarg.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "kopatch.h"
#include "../src/kp_internal.h"

static int g_pass, g_fail;

#define CHECK(c) check_((c) ? 1 : 0, #c, __FILE__, __LINE__)
#define CHECK_EQ(a, b) check_eq_((long long)(a), (long long)(b), #a, #b, __FILE__, __LINE__)

static void check_(int ok, const char *what, const char *file, int line)
{
    if (ok) g_pass++;
    else { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", file, line, what); }
}

static void check_eq_(long long a, long long b, const char *ea, const char *eb, const char *file, int line)
{
    if (a == b) g_pass++;
    else { g_fail++; fprintf(stderr, "FAIL %s:%d: %s == %s (%lld vs %lld)\n", file, line, ea, eb, a, b); }
}


/* ---------------------------------------------------------------- rename/remove interposition
 * The test binary defines rename() and remove(); the engine (static library) calls these. They
 * (1) refuse to rename onto an existing path, like some console devoptabs, and count attempts,
 * (2) can be told to fail the n-th call from now, to walk the error paths. */
static int g_ren_calls, g_ren_fail_from = -1, g_ren_fail_n, g_ren_onto_existing;
static int g_rm_calls, g_rm_fail_from = -1, g_rm_fail_n;

static void fail_renames(int from, int n) { g_ren_calls = 0; g_ren_fail_from = from; g_ren_fail_n = n; }
static void fail_removes(int from, int n) { g_rm_calls = 0; g_rm_fail_from = from; g_rm_fail_n = n; }

/* ---------------------------------------------------------------- systematic fault injection
 * Every filesystem step the engine takes (fopen, fwrite, fflush, fclose, mkdir, rename, remove) is
 * counted while armed. The step with number g_inj_at either fails (INJ_FAIL: error return; a failing
 * fwrite writes half first, like a full disk) or stops the process right there (INJ_CRASH: _exit,
 * stdio buffers are lost; an fwrite writes and flushes half first). fopen/fwrite/fflush/fclose/mkdir
 * reach these through the linker's --wrap (see Makefile), rename/remove through the definitions below. */
enum { INJ_OFF = 0, INJ_FAIL = 1, INJ_CRASH = 2 };
static int g_inj_mode, g_inj_at, g_inj_steps;
static char g_inj_what[96];
#define INJ_CRASH_EXIT 77

static int inj_hit(const char *what, const char *path)
{
    if (g_inj_mode == INJ_OFF) return 0;
    if (++g_inj_steps != g_inj_at) return 0;
    snprintf(g_inj_what, sizeof g_inj_what, "%s %s", what, path ? strrchr(path, '/') ? strrchr(path, '/') + 1 : path : "");
    if (g_inj_mode == INJ_CRASH) {
        if (strcmp(what, "fwrite") != 0) _exit(INJ_CRASH_EXIT);
    }
    return 1;
}

FILE *__real_fopen(const char *path, const char *mode);
size_t __real_fwrite(const void *p, size_t sz, size_t n, FILE *f);
int __real_fflush(FILE *f);
int __real_fclose(FILE *f);
int __real_mkdir(const char *path, mode_t mode);

FILE *__wrap_fopen(const char *path, const char *mode)
{
    if (inj_hit("fopen", path)) { errno = EIO; return NULL; }
    return __real_fopen(path, mode);
}
size_t __wrap_fwrite(const void *p, size_t sz, size_t n, FILE *f)
{
    if (inj_hit("fwrite", NULL)) {
        size_t half = n / 2;
        if (half) __real_fwrite(p, sz, half, f);
        if (g_inj_mode == INJ_CRASH) { __real_fflush(f); _exit(INJ_CRASH_EXIT); }
        errno = ENOSPC;
        return half;
    }
    return __real_fwrite(p, sz, n, f);
}
int __wrap_fflush(FILE *f)
{
    if (f && inj_hit("fflush", NULL)) { errno = EIO; return EOF; }
    return __real_fflush(f);
}
int __wrap_fclose(FILE *f)
{
    if (inj_hit("fclose", NULL)) { __real_fclose(f); errno = EIO; return EOF; }
    return __real_fclose(f);
}
int __wrap_mkdir(const char *path, mode_t mode)
{
    if (inj_hit("mkdir", path)) { errno = EIO; return -1; }
    return __real_mkdir(path, mode);
}

int rename(const char *from, const char *to)
{
    struct stat st;
    int k;
    if (inj_hit("rename", from)) { errno = EIO; return -1; }
    k = ++g_ren_calls;
    if (stat(to, &st) == 0) { g_ren_onto_existing++; errno = EEXIST; return -1; }
    if (g_ren_fail_from > 0 && k >= g_ren_fail_from && k < g_ren_fail_from + g_ren_fail_n) { errno = EIO; return -1; }
    return renameat(AT_FDCWD, from, AT_FDCWD, to);
}

int remove(const char *path)
{
    int k;
    if (inj_hit("remove", path)) { errno = EIO; return -1; }
    k = ++g_rm_calls;
    if (g_rm_fail_from > 0 && k >= g_rm_fail_from && k < g_rm_fail_from + g_rm_fail_n) { errno = EIO; return -1; }
    return unlink(path);
}

/* ---------------------------------------------------------------- small helpers */

static uint32_t g_rng = 0x12345678u;
static uint32_t rnd(void)
{
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5;
    return g_rng;
}

static void fill_random(uint8_t *p, size_t n) { size_t i; for (i = 0; i < n; i++) p[i] = (uint8_t)rnd(); }

/* compressible text-like data (what message archives look like) */
static void fill_texty(uint8_t *p, size_t n)
{
    static const char *const words[] = { "Message", "Setting", "System", "Wii U", "GamePad", "\0\0\0", "OK",
                                         "\x01\x02\x03\x04", "Internet", "Data Management", "  ", "Region" };
    size_t i = 0;
    while (i < n) {
        const char *w = words[rnd() % 12];
        size_t l = strlen(w) ? strlen(w) : 3, k;
        for (k = 0; k < l && i < n; k++) p[i++] = (uint8_t)w[k];
        if (i < n && rnd() % 4 == 0) p[i++] = (uint8_t)rnd();
    }
}

static int hex_eq(const uint8_t d[20], const char *hex)
{
    char h[41];
    kp_sha1_hex(d, h);
    return strcmp(h, hex) == 0;
}

static void bset(kp_buf *b, const void *data, size_t n)
{
    kp_buf_init(b);
    if (kp_buf_append(b, data, n) != KP_OK) abort();
}

/* ---------------------------------------------------------------- sha1 */

static void test_sha1(void)
{
    uint8_t d[20];
    char *a;
    kp_sha1_ctx c;
    size_t i;
    static const char *const msg448 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    static const char *const msg896 = "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu";

    kp_sha1("", 0, d);
    CHECK(hex_eq(d, "da39a3ee5e6b4b0d3255bfef95601890afd80709"));
    kp_sha1("abc", 3, d);
    CHECK(hex_eq(d, "a9993e364706816aba3e25717850c26c9cd0d89d"));
    kp_sha1(msg448, strlen(msg448), d);
    CHECK(hex_eq(d, "84983e441c3bd26ebaae4aa1f95129e5e54670f1"));
    kp_sha1(msg896, strlen(msg896), d);
    CHECK(hex_eq(d, "a49b2446a02c645bf419f995b67091253a04a259"));

    a = (char *)malloc(1000000);
    memset(a, 'a', 1000000);
    kp_sha1(a, 1000000, d);
    CHECK(hex_eq(d, "34aa973cd4c4daa4f61eeb2bdbad27316534016f"));
    /* same through odd-sized updates */
    kp_sha1_init(&c);
    for (i = 0; i < 1000000;) {
        size_t step = 1 + (i * 7919u) % 131;
        if (step > 1000000 - i) step = 1000000 - i;
        kp_sha1_update(&c, a + i, step);
        i += step;
    }
    kp_sha1_final(&c, d);
    CHECK(hex_eq(d, "34aa973cd4c4daa4f61eeb2bdbad27316534016f"));
    free(a);

    /* padding boundaries: 55, 56, 63, 64, 65 bytes — one-shot equals byte-by-byte */
    for (i = 54; i <= 66; i++) {
        uint8_t buf[80], d2[20];
        size_t k;
        memset(buf, (int)i, sizeof buf);
        kp_sha1(buf, i, d);
        kp_sha1_init(&c);
        for (k = 0; k < i; k++) kp_sha1_update(&c, buf + k, 1);
        kp_sha1_final(&c, d2);
        CHECK(memcmp(d, d2, 20) == 0);
    }
    /* hex parsing */
    {
        uint8_t h[20];
        CHECK(kp_hex_digest("A9993E364706816ABA3E25717850C26C9CD0D89D", h) == 0);
        kp_sha1("abc", 3, d);
        CHECK(memcmp(h, d, 20) == 0);
        CHECK(kp_hex_digest("a9993e364706816aba3e25717850c26c9cd0d89", h) != 0);   /* 39 */
        CHECK(kp_hex_digest("a9993e364706816aba3e25717850c26c9cd0d89d0", h) != 0); /* 41 */
        CHECK(kp_hex_digest("g9993e364706816aba3e25717850c26c9cd0d89d", h) != 0);
    }
}

/* ---------------------------------------------------------------- yaz0 */

static int yaz0_roundtrip(const uint8_t *data, size_t n, uint32_t align, size_t *csize)
{
    kp_buf c, d;
    int ok;
    if (kp_yaz0_compress(data, n, align, &c) != KP_OK) return 0;
    ok = c.size >= 16 && !memcmp(c.data, "Yaz0", 4) && kp_rd32be(c.data + 4) == (uint32_t)n &&
         kp_rd32be(c.data + 8) == align && kp_rd32be(c.data + 12) == 0 && c.size <= 16 + n + n / 8 + 2;
    if (csize) *csize = c.size;
    if (ok && kp_yaz0_decompress(c.data, c.size, &d) == KP_OK) {
        ok = d.size == n && (n == 0 || !memcmp(d.data, data, n));
        kp_buf_free(&d);
    } else ok = 0;
    kp_buf_free(&c);
    return ok;
}

static void test_yaz0(void)
{
    size_t sizes[] = { 0, 1, 2, 3, 7, 8, 9, 15, 16, 17, 100, 4095, 4096, 4097, 70000 };
    size_t i, cs;
    uint8_t *buf = (uint8_t *)malloc(300000);
    kp_buf out;

    for (i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        fill_random(buf, sizes[i]);
        CHECK(yaz0_roundtrip(buf, sizes[i], 0, NULL));
        memset(buf, 'z', sizes[i]);
        CHECK(yaz0_roundtrip(buf, sizes[i], 0x80, NULL));
        fill_texty(buf, sizes[i]);
        CHECK(yaz0_roundtrip(buf, sizes[i], 0x2000, NULL));
    }
    /* all-same compresses to ~ 3 bytes per 0x111 */
    memset(buf, 0, 300000);
    CHECK(yaz0_roundtrip(buf, 300000, 0, &cs));
    CHECK(cs < 300000 / 80);
    /* repeating patterns, including periods around the length/encoding boundaries */
    {
        size_t periods[] = { 1, 2, 3, 4, 17, 18, 19, 0x110, 0x111, 0x112, 1000 };
        size_t k, j;
        for (k = 0; k < sizeof periods / sizeof periods[0]; k++) {
            uint8_t pat[1000];
            fill_random(pat, periods[k]);
            for (j = 0; j < 50000; j++) buf[j] = pat[j % periods[k]];
            CHECK(yaz0_roundtrip(buf, 50000, 0, &cs));
            CHECK(cs < 50000 / 10);
        }
    }
    /* exact encodings: literal + one match of length 17 (2-byte form), 18 and 0x111 (3-byte form) */
    memset(buf, 'q', 0x200);
    CHECK(yaz0_roundtrip(buf, 18, 0, &cs));     CHECK_EQ(cs, 16 + 1 + 1 + 2);
    CHECK(yaz0_roundtrip(buf, 19, 0, &cs));     CHECK_EQ(cs, 16 + 1 + 1 + 3);
    CHECK(yaz0_roundtrip(buf, 0x112, 0, &cs));  CHECK_EQ(cs, 16 + 1 + 1 + 3);
    CHECK(yaz0_roundtrip(buf, 0x113, 0, &cs));  CHECK_EQ(cs, 16 + 1 + 1 + 3 + 1); /* + 1 literal */
    CHECK(yaz0_roundtrip(buf, 0x114, 0, &cs));  CHECK_EQ(cs, 16 + 1 + 1 + 3 + 1 + 1); /* + 1 literal */
    CHECK(yaz0_roundtrip(buf, 0x115, 0, &cs));  CHECK_EQ(cs, 16 + 1 + 1 + 3 + 2); /* + match of 3 */
    /* window edge: a random block repeated at distance exactly 0x1000 is found, 0x1001 is not */
    fill_random(buf, 0x1000);
    memcpy(buf + 0x1000, buf, 0x1000);
    CHECK(yaz0_roundtrip(buf, 0x2000, 0, &cs));
    CHECK(cs < 0x1000 + 0x1000 / 8 + 16 + 64);
    fill_random(buf, 0x1001);
    memcpy(buf + 0x1001, buf, 0x1001);
    CHECK(yaz0_roundtrip(buf, 0x2002, 0, &cs));
    CHECK(cs > 0x2002);
    /* long random-ish file with local repeats near the window edge */
    for (i = 0; i < 200000; i++) buf[i] = (i >= 0x0FFF && rnd() % 3) ? buf[i - 0x0FFF + (rnd() % 2)] : (uint8_t)rnd();
    CHECK(yaz0_roundtrip(buf, 200000, 0, NULL));

    /* hand-built streams */
    {
        static const uint8_t s1[] = { 'Y', 'a', 'z', '0', 0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0, 0,
                                      0xE0, 'a', 'b', 'c', 0x70, 0x02 };
        static const uint8_t s2[] = { 'Y', 'a', 'z', '0', 0, 0, 0, 0x21, 0, 0, 0, 0, 0, 0, 0, 0,
                                      0x80, 'x', 0x00, 0x00, 0x0E, 0xAA, 0xBB }; /* + 2 padding bytes */
        uint8_t t[0x21];
        CHECK(kp_yaz0_decompress(s1, sizeof s1, &out) == KP_OK);
        CHECK(out.size == 12 && !memcmp(out.data, "abcabcabcabc", 12));
        kp_buf_free(&out);
        CHECK(kp_yaz0_decompress(s2, sizeof s2, &out) == KP_OK);
        memset(t, 'x', sizeof t);
        CHECK(out.size == 0x21 && !memcmp(out.data, t, 0x21));
        kp_buf_free(&out);
    }
    /* malformed */
    {
        uint8_t s[32] = { 'Y', 'a', 'z', '0', 0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0, 0, 0xE0, 'a', 'b', 'c', 0x70, 0x02 };
        CHECK(kp_yaz0_decompress(s, 15, &out) == KP_E_FORMAT);           /* short header */
        CHECK(out.data == NULL && out.size == 0);
        s[0] = 'y';
        CHECK(kp_yaz0_decompress(s, 22, &out) == KP_E_FORMAT);           /* magic */
        s[0] = 'Y';
        CHECK(kp_yaz0_decompress(s, 21, &out) == KP_E_FORMAT);           /* truncated 2-byte ref */
        CHECK(kp_yaz0_decompress(s, 19, &out) == KP_E_FORMAT);           /* truncated literals */
        CHECK(kp_yaz0_decompress(s, 16, &out) == KP_E_FORMAT);           /* no flag byte */
        s[7] = 13;                                                       /* one byte more than the stream gives */
        CHECK(kp_yaz0_decompress(s, 22, &out) == KP_E_FORMAT);
        s[7] = 12; s[21] = 0x03;                                         /* distance 4 > 3 bytes written */
        CHECK(kp_yaz0_decompress(s, 22, &out) == KP_E_FORMAT);
        s[21] = 0x02; s[16] = 0x00;                                      /* first item a back-reference */
        CHECK(kp_yaz0_decompress(s, 22, &out) == KP_E_FORMAT);
        s[16] = 0xE0; s[20] = 0x00;                                      /* 3-byte form missing its 3rd byte */
        CHECK(kp_yaz0_decompress(s, 22, &out) == KP_E_FORMAT);
        s[20] = 0x70; s[4] = 0x20;                                       /* size 512 MiB + 12 */
        CHECK(kp_yaz0_decompress(s, 22, &out) == KP_E_RANGE);
        s[4] = 0; s[7] = 10;                                             /* match runs past the size: clipped */
        CHECK(kp_yaz0_decompress(s, 22, &out) == KP_OK);
        CHECK(out.size == 10 && !memcmp(out.data, "abcabcabca", 10));
        kp_buf_free(&out);
        s[7] = 0;                                                        /* empty file */
        CHECK(kp_yaz0_decompress(s, 16, &out) == KP_OK && out.size == 0);
        kp_buf_free(&out);
    }
    free(buf);
}

/* ---------------------------------------------------------------- zlib / bfttf */

static void test_wraps(void)
{
    uint8_t *buf = (uint8_t *)malloc(200000), *bad;
    kp_buf w, u;
    int level, ws;
    size_t n;
    uint32_t magic;

    fill_texty(buf, 200000);
    for (ws = 0; ws < 2; ws++) {
        for (level = 0; level <= 9; level++) {
            CHECK(kp_zlib_wrap(buf, 200000, ws, level, &w) == KP_OK);
            CHECK(kp_zlib_unwrap(w.data, w.size, ws, &u) == KP_OK);
            CHECK(u.size == 200000 && !memcmp(u.data, buf, 200000));
            kp_buf_free(&u);
            kp_buf_free(&w);
        }
        CHECK(kp_zlib_wrap(buf, 0, ws, 6, &w) == KP_OK);  /* empty */
        CHECK(kp_zlib_unwrap(w.data, w.size, ws, &u) == KP_OK && u.size == 0);
        kp_buf_free(&u);
        kp_buf_free(&w);
        CHECK(kp_zlib_wrap(buf, 10, ws, 10, &w) == KP_E_ARG);
        CHECK(kp_zlib_wrap(buf, 10, ws, -1, &w) == KP_E_ARG);

        /* trailing garbage, truncation, corruption */
        CHECK(kp_zlib_wrap(buf, 5000, ws, 9, &w) == KP_OK);
        bad = (uint8_t *)malloc(w.size + 1);
        memcpy(bad, w.data, w.size);
        bad[w.size] = 0;
        CHECK(kp_zlib_unwrap(bad, w.size + 1, ws, &u) == KP_E_FORMAT);
        CHECK(u.data == NULL);
        CHECK(kp_zlib_unwrap(bad, w.size - 1, ws, &u) == KP_E_FORMAT);
        CHECK(kp_zlib_unwrap(bad, w.size / 2, ws, &u) == KP_E_FORMAT);
        bad[ws ? 4 : 0] ^= 0xFF;                                    /* zlib header */
        CHECK(kp_zlib_unwrap(bad, w.size, ws, &u) == KP_E_FORMAT);
        bad[ws ? 4 : 0] ^= 0xFF;
        bad[w.size - 1] ^= 0x01;                                    /* adler32 */
        CHECK(kp_zlib_unwrap(bad, w.size, ws, &u) == KP_E_FORMAT);
        bad[w.size - 1] ^= 0x01;
        if (ws) {
            kp_wr32be(bad, 5001);                                   /* declared size too big */
            CHECK(kp_zlib_unwrap(bad, w.size, 1, &u) == KP_E_FORMAT);
            kp_wr32be(bad, 4999);                                   /* too small */
            CHECK(kp_zlib_unwrap(bad, w.size, 1, &u) == KP_E_FORMAT);
            kp_wr32be(bad, 0);
            CHECK(kp_zlib_unwrap(bad, w.size, 1, &u) == KP_E_FORMAT);
            kp_wr32be(bad, 0x7FFFFFFFu);
            CHECK(kp_zlib_unwrap(bad, w.size, 1, &u) == KP_E_RANGE);
            kp_wr32be(bad, 5000);
            CHECK(kp_zlib_unwrap(bad, w.size, 1, &u) == KP_OK && u.size == 5000);
            kp_buf_free(&u);
            CHECK(kp_zlib_unwrap(bad, 3, 1, &u) == KP_E_FORMAT);
        }
        free(bad);
        kp_buf_free(&w);
    }
    CHECK(kp_zlib_unwrap((const uint8_t *)"not zlib at all", 15, 0, &u) == KP_E_FORMAT);

    /* bfttf: exact bytes for a small example (tail of 1 byte uses the key's first byte) */
    {
        static const uint8_t expect[] = { 0x0B, 0xA5, 0xA8, 0x9D, 0x11, 0x22, 0x33, 0x41,
                                          'A' ^ 0x11, 'B' ^ 0x22, 'C' ^ 0x33, 'D' ^ 0x44, 'E' ^ 0x11 };
        CHECK(kp_bfttf_encrypt((const uint8_t *)"ABCDE", 5, 0x11223344u, 0x1A879BD9u, &w) == KP_OK);
        CHECK(w.size == sizeof expect && !memcmp(w.data, expect, sizeof expect));
        CHECK(kp_bfttf_decrypt(w.data, w.size, 0x11223344u, &magic, &u) == KP_OK);
        CHECK(magic == 0x1A879BD9u && u.size == 5 && !memcmp(u.data, "ABCDE", 5));
        kp_buf_free(&u);
        CHECK(kp_bfttf_decrypt(w.data, w.size, 0x11223345u, &magic, &u) == KP_E_FORMAT); /* wrong key */
        CHECK(kp_bfttf_decrypt(w.data, w.size - 1, 0x11223344u, &magic, &u) == KP_E_FORMAT);
        CHECK(kp_bfttf_decrypt(w.data, 7, 0x11223344u, &magic, &u) == KP_E_FORMAT);
        kp_buf_free(&w);
    }
    for (n = 0; n < 12; n++) {
        fill_random(buf, n);
        CHECK(kp_bfttf_encrypt(buf, n, 0xDEADBEEFu, 0x12345678u, &w) == KP_OK && w.size == n + 8);
        CHECK(kp_bfttf_decrypt(w.data, w.size, 0xDEADBEEFu, &magic, &u) == KP_OK);
        CHECK(magic == 0x12345678u && u.size == n && (n == 0 || !memcmp(u.data, buf, n)));
        kp_buf_free(&u);
        kp_buf_free(&w);
    }
    free(buf);
}

/* ---------------------------------------------------------------- diff writer (test side only) */

typedef struct {
    kp_buf ops;     /* encoded operations */
    kp_buf result;  /* what applying them produces */
    const uint8_t *const *src;
    const size_t *src_len;
} dgen;

static void put_varint(kp_buf *b, uint32_t v)
{
    do {
        uint8_t byte = (uint8_t)(v & 0x7F);
        v >>= 7;
        if (v) byte |= 0x80;
        kp_buf_append_byte(b, byte);
    } while (v);
}

static void dg_init(dgen *g, const uint8_t *const *src, const size_t *src_len)
{
    kp_buf_init(&g->ops); kp_buf_init(&g->result);
    g->src = src; g->src_len = src_len;
}

static void dg_copy(dgen *g, uint32_t s, uint32_t off, uint32_t len)
{
    kp_buf_append_byte(&g->ops, 1);
    put_varint(&g->ops, s); put_varint(&g->ops, off); put_varint(&g->ops, len);
    kp_buf_append(&g->result, g->src[s] + off, len);
}

static void dg_add(dgen *g, const void *p, uint32_t len)
{
    kp_buf_append_byte(&g->ops, 2);
    put_varint(&g->ops, len);
    kp_buf_append(&g->ops, p, len);
    kp_buf_append(&g->result, p, len);
}

static void dg_fill(dgen *g, uint32_t len, uint8_t v)
{
    uint32_t i;
    kp_buf_append_byte(&g->ops, 3);
    put_varint(&g->ops, len);
    kp_buf_append_byte(&g->ops, v);
    for (i = 0; i < len; i++) kp_buf_append_byte(&g->result, v);
}

/* assemble "KDF1" + header + ops + END + sha1 into *diff; frees ops */
static void dg_finish(dgen *g, uint32_t nsrc, kp_buf *diff)
{
    uint8_t d[20];
    kp_buf_init(diff);
    kp_buf_append(diff, "KDF1", 4);
    put_varint(diff, (uint32_t)g->result.size);
    put_varint(diff, nsrc);
    kp_buf_append(diff, g->ops.data, g->ops.size);
    kp_buf_append_byte(diff, 0);
    kp_sha1(g->result.data, g->result.size, d);
    kp_buf_append(diff, d, 20);
    kp_buf_free(&g->ops);
}

/* raw diff from header fields and op bytes, with a correct or given sha1 */
static void raw_diff(kp_buf *diff, uint32_t target, uint32_t nsrc, const uint8_t *ops, size_t opn, const uint8_t *sha)
{
    kp_buf_init(diff);
    kp_buf_append(diff, "KDF1", 4);
    put_varint(diff, target);
    put_varint(diff, nsrc);
    kp_buf_append(diff, ops, opn);
    if (sha) kp_buf_append(diff, sha, 20);
}

static int apply_rc(const kp_buf *diff, const uint8_t *const *src, const size_t *len, size_t n)
{
    kp_buf out;
    int rc = kp_diff_apply(diff->data, diff->size, src, len, n, &out);
    if (rc != KP_OK && (out.data || out.size)) rc = 999; /* partial output must never escape */
    kp_buf_free(&out);
    return rc;
}

static void test_diff(void)
{
    uint8_t s0[3000], s1[500];
    const uint8_t *src[2] = { s0, s1 };
    size_t len[2] = { sizeof s0, sizeof s1 };
    dgen g;
    kp_buf diff, out;
    uint8_t sha[20];

    fill_random(s0, sizeof s0);
    fill_random(s1, sizeof s1);
    /* happy path: every op, both sources */
    dg_init(&g, src, len);
    dg_copy(&g, 0, 0, 100);
    dg_add(&g, "hello", 5);
    dg_copy(&g, 1, 499, 1);
    dg_fill(&g, 1000, 0xAB);
    dg_copy(&g, 0, 2900, 100);
    dg_copy(&g, 0, 0, 3000);
    dg_finish(&g, 2, &diff);
    CHECK(kp_diff_apply(diff.data, diff.size, src, len, 2, &out) == KP_OK);
    CHECK(out.size == g.result.size && !memcmp(out.data, g.result.data, out.size));
    kp_buf_free(&out);
    CHECK(apply_rc(&diff, src, len, 1) == KP_E_FORMAT);       /* fewer sources than declared */
    CHECK(apply_rc(&diff, src, len, 3) != KP_OK);             /* more than declared */
    diff.data[diff.size - 1] ^= 1;                             /* wrong sha1 */
    CHECK(apply_rc(&diff, src, len, 2) == KP_E_HASH);
    diff.data[diff.size - 1] ^= 1;
    kp_buf_append_byte(&diff, 0);                              /* trailing byte */
    CHECK(apply_rc(&diff, src, len, 2) == KP_E_FORMAT);
    diff.size -= 2;                                            /* sha1 cut short */
    CHECK(apply_rc(&diff, src, len, 2) == KP_E_FORMAT);
    diff.size -= 19;                                           /* no sha1 at all */
    CHECK(apply_rc(&diff, src, len, 2) == KP_E_FORMAT);
    diff.data[0] = 'k';
    CHECK(apply_rc(&diff, src, len, 2) == KP_E_FORMAT);
    kp_buf_free(&diff);
    kp_buf_free(&g.result);

    /* empty result */
    dg_init(&g, src, len);
    dg_finish(&g, 1, &diff);
    CHECK(kp_diff_apply(diff.data, diff.size, src, len, 1, &out) == KP_OK && out.size == 0);
    kp_buf_free(&out);
    kp_buf_free(&diff);
    kp_buf_free(&g.result);

    /* malformed ops, each built by hand */
    kp_sha1("", 0, sha);
    {
        struct { uint32_t target, nsrc; uint8_t ops[16]; size_t n; int want; int nosha; } cases[] = {
            { 0, 0, { 0 }, 1, KP_E_FORMAT, 0 },                         /* source_count 0 */
            { 1, 1, { 1, 1, 0, 1, 0 }, 5, KP_E_FORMAT, 0 },             /* COPY src 1 >= 1 */
            { 1, 1, { 1, 0, 0, 0, 0 }, 5, KP_E_FORMAT, 0 },             /* COPY length 0 */
            { 2, 1, { 1, 0, 0xB7, 0x17, 2, 0 }, 6, KP_E_RANGE, 0 },     /* COPY offset 2999 + 2 > 3000 */
            { 1, 1, { 1, 0, 0xB8, 0x17, 1, 0 }, 6, KP_E_RANGE, 0 },     /* COPY offset 3000 */
            { 2, 1, { 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 2, 0 }, 9, KP_E_RANGE, 0 }, /* offset 0xFFFFFFFF: no wrap */
            { 1, 1, { 1, 0, 0, 2, 0 }, 5, KP_E_RANGE, 0 },              /* COPY past target */
            { 1, 1, { 2, 0, 0 }, 3, KP_E_FORMAT, 0 },                   /* ADD length 0 */
            { 4, 1, { 2, 4, 'a', 'b' }, 4, KP_E_FORMAT, 0 },            /* ADD past end of diff */
            { 1, 1, { 2, 2, 'a', 'b', 0 }, 5, KP_E_RANGE, 0 },          /* ADD past target */
            { 1, 1, { 3, 0, 7, 0 }, 4, KP_E_FORMAT, 0 },                /* FILL length 0 */
            { 1, 1, { 3, 1 }, 2, KP_E_FORMAT, 0 },                      /* FILL without value */
            { 1, 1, { 3, 2, 7, 0 }, 4, KP_E_RANGE, 0 },                 /* FILL past target */
            { 2, 1, { 3, 1, 7, 0 }, 4, KP_E_RANGE, 0 },                 /* short at END */
            { 1, 1, { 9, 0 }, 2, KP_E_FORMAT, 0 },                      /* unknown op */
            { 1, 1, { 3, 0x81 }, 2, KP_E_FORMAT, 1 },                /* varint cut at the end of the file */
            { 1, 1, { 3, 0x81, 0x80, 0x80, 0x80, 0x80, 0 }, 7, KP_E_FORMAT, 0 }, /* 6-byte varint */
            { 1, 1, { 3, 0x81, 0x80, 0x80, 0x80, 0x10, 7, 0 }, 8, KP_E_FORMAT, 0 }, /* > 0xFFFFFFFF */
            { 1, 1, { 3, 0x81, 0x80, 0x80, 0x80, 0x00, 7, 0 }, 8, KP_OK, 0 }, /* long but valid encoding of 1 */
            { 1, 1, { 3, 1, 7 }, 3, KP_E_FORMAT, 0 },                   /* no END */
        };
        size_t i;
        for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
            uint8_t want_sha[20];
            uint8_t one = 7;
            if (cases[i].target == 1) kp_sha1(&one, 1, want_sha); else memcpy(want_sha, sha, 20);
            raw_diff(&diff, cases[i].target, cases[i].nsrc, cases[i].ops, cases[i].n,
                     cases[i].nosha ? NULL : cases[i].want == KP_OK || cases[i].want == KP_E_RANGE ? want_sha : sha);
            {
                int rc = apply_rc(&diff, src, len, cases[i].nsrc ? cases[i].nsrc : 1);
                if (rc != cases[i].want) fprintf(stderr, "  diff case %u: got %d want %d\n", (unsigned)i, rc, cases[i].want);
                CHECK(rc == cases[i].want);
            }
            kp_buf_free(&diff);
        }
    }
    /* header problems */
    raw_diff(&diff, 0x20000001u, 1, (const uint8_t *)"\0", 1, sha);  /* target > 512 MiB */
    CHECK(apply_rc(&diff, src, len, 1) == KP_E_RANGE);
    kp_buf_free(&diff);
    CHECK(kp_diff_apply((const uint8_t *)"KDF", 3, src, len, 1, &out) == KP_E_FORMAT);
    CHECK(kp_diff_apply((const uint8_t *)"KDF1\x80", 5, src, len, 1, &out) == KP_E_FORMAT);
    CHECK(kp_diff_apply((const uint8_t *)"KDF1\x00", 5, src, len, 1, &out) == KP_E_FORMAT);
    /* overlapping-free big FILL and a source given as NULL with length 0 */
    {
        const uint8_t *nsrc[1] = { NULL };
        size_t nlen[1] = { 0 };
        dg_init(&g, nsrc, nlen);
        dg_fill(&g, 100000, 0x5A);
        dg_finish(&g, 1, &diff);
        CHECK(kp_diff_apply(diff.data, diff.size, nsrc, nlen, 1, &out) == KP_OK && out.size == 100000);
        kp_buf_free(&out);
        kp_buf_free(&diff);
        kp_buf_free(&g.result);
    }
}

/* ---------------------------------------------------------------- manifest */

#define H40A "0123456789abcdef0123456789abcdef01234567"
#define H40B "89abcdef0123456789abcdef0123456789abcdef"
#define H40C "fedcba9876543210fedcba9876543210fedcba98"

static const char *GOOD_VARIANT =
    "variant\n"
    "orig-sha1 " H40A "\n"
    "orig-size 123456\n"
    "wrap yaz0 128\n"
    "unpacked-orig-sha1 " H40B "\n"
    "result-sha1 " H40C "\n"
    "result-size 234567\n"
    "diff diffs/0001.kdf\n"
    "diff-sha1 " H40A "\n"
    "end\n";

static int parse_str(const char *text, kp_manifest **m, char *err, size_t errlen)
{
    return kp_manifest_parse(text, strlen(text), m, err, errlen);
}

/* replace the first occurrence of `from` in GOOD manifest and expect an error mentioning `needle` */
static void expect_bad(const char *text, const char *needle, int line)
{
    kp_manifest *m = (kp_manifest *)1;
    char err[256];
    int rc = parse_str(text, &m, err, sizeof err);
    if (rc == KP_OK || m != NULL || !strstr(err, needle)) {
        fprintf(stderr, "  manifest case at test line %d: rc=%d err='%s' (want '%s')\n", line, rc, err, needle);
        CHECK(0);
    } else {
        CHECK(1);
    }
    if (rc == KP_OK) kp_manifest_free(m);
}

static char *subst(const char *text, const char *from, const char *to)
{
    const char *p = strstr(text, from);
    char *r;
    size_t a, lf = strlen(from), lt = strlen(to);
    if (!p) { fprintf(stderr, "subst: '%s' not found\n", from); abort(); }
    a = (size_t)(p - text);
    r = (char *)malloc(strlen(text) - lf + lt + 1);
    memcpy(r, text, a);
    memcpy(r + a, to, lt);
    strcpy(r + a + lt, p + lf);
    return r;
}

static void test_manifest(void)
{
    char good[4096], err[256];
    kp_manifest *m = NULL;
    char *t;

    snprintf(good, sizeof good,
             "\xEF\xBB\xBF# comment line\r\n"
             "\r\n"
             "KOPATCH 1\r\n"
             "package korean-patch-wiiu\n"
             "version 2.4.0\n"
             "prev-version 2.3.0     # inline comment\n"
             "prev-version 2.2.0\n"
             "created 2026-01-01\n"
             "future-key whatever with many values a b c d e f g h i j\n"
             "\n"
             "file sys/title/00050010/10047000/content/Common/Message/AllMessage.szs\n"
             "file-level-unknown x\n"
             "%s"
             "variant\n"
             "\torig-sha1\t" H40B "\n"
             "orig-size 5\n"
             "wrap bfttf 1A879bd9\n"
             "unpacked-orig-sha1 " H40B "\n"
             "result-sha1 " H40C "\n"
             "result-size 4294967295\n"
             "packed-sha1 " H40A "\n"
             "diff diffs/0002.kdf\n"
             "diff-sha1 " H40A "\n"
             "ref sys/title/0005001b/10042400/content/CafeKr.ttf " H40C "\n"
             "ref sys/title/0005001b/10042400/content/CafeCn.ttf " H40B "\n"
             "prev-result-sha1 " H40A "\n"
             "prev-result-sha1 " H40B "\n"
             "variant-unknown 1 2 3\n"
             "end\n"
             "file sys/title/0005001b/10042400/content/CafeStd.ttf\n"
             "variant\n"
             "orig-sha1 " H40A "\n"
             "orig-size 0\n"
             "wrap szlib 9\n"
             "unpacked-orig-sha1 " H40B "\n"
             "result-sha1 " H40C "\n"
             "result-size 0\n"
             "diff diffs/0003.kdf\n"
             "diff-sha1 " H40A "\n"
             "end",                                  /* no final newline */
             GOOD_VARIANT);
    CHECK(parse_str(good, &m, err, sizeof err) == KP_OK);
    if (!m) { fprintf(stderr, "  %s\n", err); return; }
    CHECK(!strcmp(m->package, "korean-patch-wiiu") && !strcmp(m->version, "2.4.0") && !strcmp(m->created, "2026-01-01"));
    CHECK(m->prev_version_count == 2 && !strcmp(m->prev_versions[0], "2.3.0") && !strcmp(m->prev_versions[1], "2.2.0"));
    CHECK(m->file_count == 2);
    CHECK(m->files[0].variant_count == 2 && m->files[1].variant_count == 1);
    {
        kp_variant *a = &m->files[0].variants[0], *b = &m->files[0].variants[1], *c = &m->files[1].variants[0];
        CHECK(a->wrap == KP_WRAP_YAZ0 && a->wrap_arg == 128 && a->orig_size == 123456 && a->result_size == 234567);
        CHECK(hex_eq(a->orig_sha1, H40A) && hex_eq(a->unpacked_orig_sha1, H40B) && hex_eq(a->result_sha1, H40C));
        CHECK(!a->has_packed_sha1 && a->ref_count == 0 && a->prev_count == 0 && !strcmp(a->diff, "diffs/0001.kdf"));
        CHECK(b->wrap == KP_WRAP_BFTTF && b->wrap_arg == 0x1A879BD9u && b->result_size == 4294967295ull);
        CHECK(b->has_packed_sha1 && hex_eq(b->packed_sha1, H40A));
        CHECK(b->ref_count == 2 && !strcmp(b->refs[1].path, "sys/title/0005001b/10042400/content/CafeCn.ttf"));
        CHECK(hex_eq(b->refs[0].sha1, H40C) && b->prev_count == 2 && hex_eq(b->prev_result_sha1[1], H40B));
        CHECK(c->wrap == KP_WRAP_SZLIB && c->wrap_arg == 9 && c->orig_size == 0);
    }
    kp_manifest_free(m);

    /* minimal manifest: informational strings default to "" */
    t = (char *)malloc(1024);
    snprintf(t, 1024, "KOPATCH 1\nfile sys/title/00050010/10047000/content/a\n%s", GOOD_VARIANT);
    CHECK(parse_str(t, &m, err, sizeof err) == KP_OK);
    if (m) { CHECK(!strcmp(m->package, "") && !strcmp(m->version, "") && m->prev_version_count == 0); kp_manifest_free(m); }

    /* error cases (each derived from the minimal manifest) */
#define BAD_SUB(from, to, needle) do { char *x_ = subst(t, from, to); expect_bad(x_, needle, __LINE__); free(x_); } while (0)
    expect_bad("", "KOPATCH", __LINE__);
    expect_bad("# only comments\n\n", "KOPATCH", __LINE__);
    BAD_SUB("KOPATCH 1", "KOPATCH 3", "line 1:");
    BAD_SUB("KOPATCH 1", "KOPATCH 1 extra", "unsupported");
    BAD_SUB("KOPATCH 1\n", "package x\nKOPATCH 1\n", "line 1: first line");
    BAD_SUB("file sys/title/00050010/10047000/content/a\n", "", "before any 'file'");
    BAD_SUB("file sys/title/00050010/10047000/content/a\n", "file sys/title/00050010/10047000/content/a\nend\n", "line 3: 'end' without");
    BAD_SUB("end\n", "", "missing 'end'");
    BAD_SUB("end\n", "variant\n", "inside a variant");
    BAD_SUB("end\n", "file sys/title/00050010/10047000/content/c\n", "inside a variant");
    BAD_SUB("variant\n", "variant x\n", "takes no value");
    BAD_SUB("end\n", "end x\n", "takes no value");
    BAD_SUB("orig-sha1 " H40A "\n", "", "no 'orig-sha1'");
    BAD_SUB("orig-size 123456\n", "", "no 'orig-size'");
    BAD_SUB("wrap yaz0 128\n", "", "no 'wrap'");
    BAD_SUB("unpacked-orig-sha1 " H40B "\n", "", "no 'unpacked-orig-sha1'");
    BAD_SUB("result-sha1 " H40C "\n", "", "no 'result-sha1'");
    BAD_SUB("result-size 234567\n", "", "no 'result-size'");
    BAD_SUB("diff diffs/0001.kdf\n", "", "no 'diff'");
    BAD_SUB("diff-sha1 " H40A "\n", "", "no 'diff-sha1'");
    BAD_SUB("orig-size 123456\n", "orig-size 1\norig-size 2\n", "duplicate 'orig-size'");
    BAD_SUB("wrap yaz0 128\n", "wrap none\nwrap none\n", "duplicate 'wrap'");
    BAD_SUB("result-sha1 " H40C "\n", "result-sha1 " H40C "\nresult-sha1 " H40C "\n", "duplicate 'result-sha1'");
    BAD_SUB("diff diffs/0001.kdf\n", "diff a\ndiff b\n", "duplicate 'diff'");
    BAD_SUB("orig-sha1 " H40A, "orig-sha1 0123", "40 hex");
    BAD_SUB("orig-sha1 " H40A, "orig-sha1 x123456789abcdef0123456789abcdef01234567", "40 hex");
    BAD_SUB("orig-sha1 " H40A, "orig-sha1 " H40A " " H40A, "takes 1 value");
    BAD_SUB("orig-size 123456", "orig-size -1", "bad number");
    BAD_SUB("orig-size 123456", "orig-size 12a", "bad number");
    BAD_SUB("orig-size 123456", "orig-size 18446744073709551616", "bad number");
    BAD_SUB("result-size 234567", "result-size 4294967296", "bad number");
    BAD_SUB("wrap yaz0 128", "wrap", "needs a kind");
    BAD_SUB("wrap yaz0 128", "wrap lz77", "unknown wrap");
    BAD_SUB("wrap yaz0 128", "wrap yaz0", "decimal align");
    BAD_SUB("wrap yaz0 128", "wrap yaz0 0x80", "decimal align");
    BAD_SUB("wrap yaz0 128", "wrap yaz0 4294967296", "decimal align");
    BAD_SUB("wrap yaz0 128", "wrap none 1", "no argument");
    BAD_SUB("wrap yaz0 128", "wrap zlib 10", "level 0-9");
    BAD_SUB("wrap yaz0 128", "wrap szlib", "level 0-9");
    BAD_SUB("wrap yaz0 128", "wrap bfttf 1234567", "8-digit hex");
    BAD_SUB("wrap yaz0 128", "wrap bfttf 123456789", "8-digit hex");
    BAD_SUB("diff diffs/0001.kdf", "diff ../x.kdf", "unsafe diff path");
    BAD_SUB("diff diffs/0001.kdf", "diff /x.kdf", "unsafe diff path");
    BAD_SUB("diff-sha1 " H40A "\n", "diff-sha1 " H40A "\nref a/../b " H40A "\n", "unsafe ref path");
    BAD_SUB("diff-sha1 " H40A "\n", "diff-sha1 " H40A "\nref sys/title/00050010/10047000/content/a\n", "takes 2 values");
    BAD_SUB("diff-sha1 " H40A "\n", "diff-sha1 " H40A "\nref sys/title/00050010/10047000/content/a c\n", "40 hex");
    BAD_SUB("diff-sha1 " H40A "\n", "diff-sha1 " H40A "\nprev-result-sha1 zz\n", "40 hex");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file ../b", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file /a/b", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file a\\b", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file a//b", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file a/b/", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file ./a/b", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file a/./b", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file c:/b", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file a/..", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file", "takes one path");
    BAD_SUB("file sys/title/00050010/10047000/content/a\n", "file sys/title/00050010/10047000/content/a\nfile sys/title/00050010/10047000/content/c\n", "sys/title/00050010/10047000/content/a has no variant");
    BAD_SUB("end\n", "end\nfile sys/title/00050010/10047000/content/c\n", "sys/title/00050010/10047000/content/c has no variant");
    BAD_SUB("end\n", "end\nfile sys/title/00050010/10047000/content/a\n", "listed twice");
    BAD_SUB("end\n", "end\nvariant\norig-sha1 " H40A "\norig-size 1\nwrap none\nunpacked-orig-sha1 " H40A
                     "\nresult-sha1 " H40A "\nresult-size 1\ndiff d\ndiff-sha1 " H40A "\nend\n", "share orig-sha1");
    BAD_SUB("end\n", "end\norig-sha1 " H40A "\n", "outside a variant");
    BAD_SUB("file sys/title/00050010/10047000/content/a\n", "orig-size 1\nfile sys/title/00050010/10047000/content/a\n", "outside a variant");
    /* file/ref paths must be sys|usr/title/<8 lowercase hex>/<8 lowercase hex>/<rest> (as in kpkg_manifest.py) */
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file a/b", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file sys/title/0005001B/10047000/content/a", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file sys/title/00050010/10047000", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file sys/title/00050010/1004700/content/a", "unsafe file path");
    BAD_SUB("file sys/title/00050010/10047000/content/a", "file sys/import/00050010/10047000/content/a", "unsafe file path");
    BAD_SUB("diff-sha1 " H40A "\n", "diff-sha1 " H40A "\nref sys/x " H40A "\n", "unsafe ref path");
    BAD_SUB("file sys/title/00050010/10047000/content/a\n", "file sys/title/00050010/10047000/content/a.kpold\n", "unsafe file path");
    BAD_SUB("diff-sha1 " H40A "\n", "diff-sha1 " H40A "\nref sys/title/00050010/10047000/content/b.kptmp " H40A "\n", "unsafe ref path");
    BAD_SUB("KOPATCH 1\n", "KOPATCH 1\npackage a\npackage b\n", "duplicate 'package'");
    BAD_SUB("KOPATCH 1\n", "KOPATCH 1\nversion\n", "takes one value");
    BAD_SUB("KOPATCH 1\n", "KOPATCH 1\nprev-version\n", "takes one value");
    {
        char nul[64] = "KOPATCH 1\npack\0age x\n";
        kp_manifest *mm = NULL;
        CHECK(kp_manifest_parse(nul, 22, &mm, err, sizeof err) == KP_E_FORMAT && mm == NULL && strstr(err, "line 2"));
    }
    expect_bad("KOPATCH 1\npackage x\n", "no 'file'", __LINE__);
    /* error buffer too small is fine; NULL error buffer is fine */
    {
        char tiny[4];
        CHECK(parse_str("KOPATCH 9\n", &m, tiny, sizeof tiny) == KP_E_FORMAT && strlen(tiny) == 3);
        CHECK(parse_str("KOPATCH 9\n", &m, NULL, 0) == KP_E_FORMAT);
    }
    free(t);
#undef BAD_SUB
}

/* ---------------------------------------------------------------- installer test environment */

typedef struct {
    char root[256], mlc[300], pkg[300], bak[300], log[300];
} env;

static void env_init(env *e)
{
    char cmd[1024];
    strcpy(e->root, "/tmp/kptest.XXXXXX");
    if (!mkdtemp(e->root)) { perror("mkdtemp"); exit(2); }
    snprintf(e->mlc, sizeof e->mlc, "%s/mlc01", e->root);
    snprintf(e->pkg, sizeof e->pkg, "%s/pkg", e->root);
    snprintf(e->bak, sizeof e->bak, "%s/backup/", e->root); /* trailing slash on purpose */
    snprintf(e->log, sizeof e->log, "%s/log.txt", e->root);
    snprintf(cmd, sizeof cmd, "mkdir -p '%s' '%s'", e->mlc, e->pkg);
    if (system(cmd) != 0) exit(2);
}

static void env_free(env *e)
{
    char cmd[1024];
    snprintf(cmd, sizeof cmd, "rm -rf '%s'", e->root);
    if (system(cmd) != 0) fprintf(stderr, "cleanup failed: %s\n", e->root);
}

static char *pj(const char *root, const char *rel, const char *suffix)
{
    static char bufs[8][1024];
    static int k;
    char *b = bufs[k++ & 7];
    snprintf(b, 1024, "%s/%s%s", root, rel, suffix ? suffix : "");
    return b;
}

static void put(const char *path, const uint8_t *d, size_t n)
{
    if (kp_mkdirs_for(path) != KP_OK || kp_write_file(path, d, n) != KP_OK) { fprintf(stderr, "put %s\n", path); exit(2); }
}

static int exists(const char *path) { return kp_path_exists(path) != 0; }

static int file_is(const char *path, const kp_buf *want)
{
    kp_buf b;
    int ok;
    if (kp_read_file(path, &b) != KP_OK) return 0;
    ok = b.size == want->size && (b.size == 0 || !memcmp(b.data, want->data, b.size));
    kp_buf_free(&b);
    return ok;
}

/* count regular files below a folder (shell, test only) */
static int count_files(const char *dir)
{
    char cmd[600];
    FILE *p;
    int n = -1;
    snprintf(cmd, sizeof cmd, "find '%s' -type f 2>/dev/null | wc -l", dir);
    p = popen(cmd, "r");
    if (!p) return -1;
    if (fscanf(p, "%d", &n) != 1) n = -1;
    pclose(p);
    return n;
}

static int count_leftovers(const env *e)
{
    char cmd[600];
    FILE *p;
    int n = -1;
    snprintf(cmd, sizeof cmd, "find '%s' -name '*.kptmp' -o -name '*.kpold' | wc -l", e->root);
    p = popen(cmd, "r");
    if (!p) return -1;
    if (fscanf(p, "%d", &n) != 1) n = -1;
    pclose(p);
    return n;
}

/* one test variant: everything needed to write a manifest block and a .kdf */
typedef struct {
    kp_wrap_kind wrap;
    uint32_t arg;
    kp_buf raw;       /* original as stored on the console */
    kp_buf unpacked;  /* original, unpacked */
    kp_buf result;    /* patched, unpacked */
    kp_buf diff;
    const char *ref_path[2]; uint8_t ref_sha[2][20]; int nref;
    uint8_t prev[2][20]; int nprev;
} tvar;

typedef struct {
    const char *path;
    tvar v[2];
    int nv;
} tfile;

static const uint32_t TEST_KEY = 0x5EC0FFEEu, TEST_MAGIC = 0x00010000u;

static void wrap_bytes(kp_wrap_kind w, uint32_t arg, const kp_buf *in, kp_buf *out)
{
    int rc = KP_E_ARG;
    switch (w) {
    case KP_WRAP_NONE: bset(out, in->data, in->size); rc = KP_OK; break;
    case KP_WRAP_YAZ0: rc = kp_yaz0_compress(in->data, in->size, arg, out); break;
    case KP_WRAP_ZLIB: rc = kp_zlib_wrap(in->data, in->size, 0, (int)arg, out); break;
    case KP_WRAP_SZLIB: rc = kp_zlib_wrap(in->data, in->size, 1, (int)arg, out); break;
    case KP_WRAP_BFTTF: rc = kp_bfttf_encrypt(in->data, in->size, TEST_KEY, arg, out); break;
    }
    if (rc != KP_OK) abort();
}

/* make a variant: original = `orig` (unpacked), result = edits of it (+ bytes from refs) */
static void make_variant(tvar *v, kp_wrap_kind w, uint32_t arg, const kp_buf *orig, int salt,
                         const char *ref_path, const kp_buf *ref)
{
    const uint8_t *src[2];
    size_t len[2];
    dgen g;
    uint32_t n = (uint32_t)orig->size, cut = n / 3;
    char note[64];
    memset(v, 0, sizeof *v);
    v->wrap = w; v->arg = arg;
    bset(&v->unpacked, orig->data, orig->size);
    wrap_bytes(w, arg, orig, &v->raw);
    src[0] = orig->data; len[0] = orig->size;
    src[1] = ref ? ref->data : NULL; len[1] = ref ? ref->size : 0;
    dg_init(&g, src, len);
    if (cut) dg_copy(&g, 0, 0, cut);
    snprintf(note, sizeof note, "[translated text #%d]", salt);
    dg_add(&g, note, (uint32_t)strlen(note));
    if (ref) { dg_copy(&g, 1, 0, (uint32_t)(ref->size / 2)); v->ref_path[0] = ref_path; kp_sha1(ref->data, ref->size, v->ref_sha[0]); v->nref = 1; }
    dg_fill(&g, 64, (uint8_t)salt);
    if (n > cut) dg_copy(&g, 0, cut, n - cut);
    dg_finish(&g, ref ? 2 : 1, &v->diff);
    v->result = g.result;
}

static void tvar_free(tvar *v)
{
    kp_buf_free(&v->raw); kp_buf_free(&v->unpacked); kp_buf_free(&v->result); kp_buf_free(&v->diff);
}

static const char *wrap_text(const tvar *v, char *buf, size_t n)
{
    switch (v->wrap) {
    case KP_WRAP_NONE: snprintf(buf, n, "none"); break;
    case KP_WRAP_YAZ0: snprintf(buf, n, "yaz0 %u", (unsigned)v->arg); break;
    case KP_WRAP_ZLIB: snprintf(buf, n, "zlib %u", (unsigned)v->arg); break;
    case KP_WRAP_SZLIB: snprintf(buf, n, "szlib %u", (unsigned)v->arg); break;
    case KP_WRAP_BFTTF: snprintf(buf, n, "bfttf %08x", (unsigned)v->arg); break;
    }
    return buf;
}

static void hexs(const uint8_t d[20], char out[41]) { kp_sha1_hex(d, out); }

/* write manifest.txt and diffs/ for the given files into e->pkg (replacing an older package) */
static void write_pkg(const env *e, const char *version, tfile *files, int nf)
{
    kp_buf man;
    char line[1024], h1[41], h2[41], h3[41], w[64], cmd[1024];
    int i, j, k, dn = 0;
    snprintf(cmd, sizeof cmd, "rm -rf '%s/diffs' '%s/manifest.txt'", e->pkg, e->pkg);
    if (system(cmd) != 0) exit(2);
    kp_buf_init(&man);
    snprintf(line, sizeof line, "KOPATCH 1\npackage test\nversion %s\ncreated 2026-01-01\n\n", version);
    kp_buf_append(&man, line, strlen(line));
    for (i = 0; i < nf; i++) {
        snprintf(line, sizeof line, "file %s\n", files[i].path);
        kp_buf_append(&man, line, strlen(line));
        for (j = 0; j < files[i].nv; j++) {
            tvar *v = &files[i].v[j];
            uint8_t d[20];
            char dpath[64];
            snprintf(dpath, sizeof dpath, "diffs/%04d.kdf", ++dn);
            put(pj(e->pkg, dpath, NULL), v->diff.data, v->diff.size);
            kp_sha1(v->raw.data, v->raw.size, d); hexs(d, h1);
            kp_sha1(v->unpacked.data, v->unpacked.size, d); hexs(d, h2);
            kp_sha1(v->result.data, v->result.size, d); hexs(d, h3);
            snprintf(line, sizeof line,
                     "variant\norig-sha1 %s\norig-size %u\nwrap %s\nunpacked-orig-sha1 %s\nresult-sha1 %s\nresult-size %u\n",
                     h1, (unsigned)v->raw.size, wrap_text(v, w, sizeof w), h2, h3, (unsigned)v->result.size);
            kp_buf_append(&man, line, strlen(line));
            kp_sha1(v->diff.data, v->diff.size, d); hexs(d, h1);
            snprintf(line, sizeof line, "diff %s\ndiff-sha1 %s\n", dpath, h1);
            kp_buf_append(&man, line, strlen(line));
            for (k = 0; k < v->nref; k++) {
                hexs(v->ref_sha[k], h1);
                snprintf(line, sizeof line, "ref %s %s\n", v->ref_path[k], h1);
                kp_buf_append(&man, line, strlen(line));
            }
            for (k = 0; k < v->nprev; k++) {
                hexs(v->prev[k], h1);
                snprintf(line, sizeof line, "prev-result-sha1 %s\n", h1);
                kp_buf_append(&man, line, strlen(line));
            }
            kp_buf_append(&man, "end\n", 4);
        }
    }
    put(pj(e->pkg, "manifest.txt", NULL), man.data, man.size);
    kp_buf_free(&man);
}

/* event recorder */
typedef struct { int n; int kinds[64]; size_t idx[64]; size_t total; char msg[64][200]; } rec;
static void on_ev(void *ctx, const kp_event *ev)
{
    rec *r = (rec *)ctx;
    if (r->n < 64) {
        r->kinds[r->n] = (int)ev->kind;
        r->idx[r->n] = ev->index;
        snprintf(r->msg[r->n], sizeof r->msg[0], "%s: %s", ev->path, ev->message);
    }
    r->total = ev->total;
    r->n++;
}
static int rec_count(const rec *r, kp_event_kind k)
{
    int i, n = 0;
    for (i = 0; i < r->n && i < 64; i++) n += r->kinds[i] == (int)k;
    return n;
}
static void rec_dump(const rec *r)
{
    int i;
    for (i = 0; i < r->n && i < 64; i++) fprintf(stderr, "    ev %d [%d] %s\n", r->kinds[i], (int)r->idx[i], r->msg[i]);
}

typedef enum { OP_STATUS, OP_APPLY, OP_RESTORE, OP_RECOVER } opk;

static int run_op(const env *e, opk op, int dry, const char *keyfile, kp_report *r, rec *ev)
{
    kp_options o;
    kp_manifest *m = NULL;
    char err[256];
    int rc;
    memset(&o, 0, sizeof o);
    memset(ev, 0, sizeof *ev);
    o.mlc_root = e->mlc; o.pkg_dir = e->pkg; o.backup_root = e->bak; o.log_file = e->log;
    o.bfttf_key_file = keyfile; o.dry_run = dry; o.on_event = on_ev; o.ctx = ev;
    o.partial = 1; /* per-file behaviour; the check of the whole package is in test_safety.c */
    if (kp_manifest_load(e->pkg, &m, err, sizeof err) != KP_OK) { fprintf(stderr, "manifest: %s\n", err); exit(2); }
    switch (op) {
    case OP_STATUS: rc = kp_status(&o, m, r); break;
    case OP_APPLY: rc = kp_apply(&o, m, r); break;
    case OP_RESTORE: rc = kp_restore(&o, m, r); break;
    default: rc = kp_recover(&o, m, r); break;
    }
    kp_manifest_free(m);
    return rc;
}

/* does the file at path unpack (with v's wrap) to v's result? */
static int is_patched(const char *path, const tvar *v)
{
    kp_buf b, u;
    int rc, ok = 0;
    uint32_t magic;
    if (kp_read_file(path, &b) != KP_OK) return 0;
    switch (v->wrap) {
    case KP_WRAP_NONE: bset(&u, b.data, b.size); rc = KP_OK; break;
    case KP_WRAP_YAZ0: rc = kp_yaz0_decompress(b.data, b.size, &u); break;
    case KP_WRAP_ZLIB: rc = kp_zlib_unwrap(b.data, b.size, 0, &u); break;
    case KP_WRAP_SZLIB: rc = kp_zlib_unwrap(b.data, b.size, 1, &u); break;
    default: rc = kp_bfttf_decrypt(b.data, b.size, TEST_KEY, &magic, &u); break;
    }
    if (rc == KP_OK) {
        ok = u.size == v->result.size && !memcmp(u.data, v->result.data, u.size);
        if (v->wrap == KP_WRAP_YAZ0) ok = ok && kp_rd32be(b.data + 8) == v->arg;
        kp_buf_free(&u);
    }
    kp_buf_free(&b);
    return ok;
}

/* standard scenario: 5 files
 *   0 AllMessage.szs   yaz0 (align 0x80), two region variants (JPN present, USA variant not on disk)
 *   1 CafeStd.ttf      none, with a ref to CafeKr.ttf (not in the package)
 *   2 data.zlib        zlib 6
 *   3 data.szlib       szlib 9
 *   4 not/on/this/console.bin   (missing)
 */
#define P_MSG "sys/title/00050010/10047000/content/Common/Message/AllMessage.szs"
#define P_STD "sys/title/0005001b/10042400/content/CafeStd.ttf"
#define P_KR  "sys/title/0005001b/10042400/content/CafeKr.ttf"
#define P_ZL  "sys/title/00050010/10040000/content/data.zlib"
#define P_SZ  "sys/title/00050010/10040000/content/data.szlib"
#define P_MISS "sys/title/00050010/1004a100/content/missing.bin"

typedef struct { tfile f[6]; int nf; kp_buf kr; } scen;

static void scen_make(const env *e, scen *s, int salt)
{
    kp_buf o;
    uint8_t *tmp = (uint8_t *)malloc(60000);
    memset(s, 0, sizeof *s);
    g_rng = 0xC0FFEE00u; /* originals are the same for every salt */
    fill_texty(tmp, 60000);
    bset(&s->kr, tmp, 9000);                                 /* CafeKr.ttf (ref) */

    s->f[0].path = P_MSG; s->f[0].nv = 2;
    bset(&o, tmp, 50000);
    make_variant(&s->f[0].v[0], KP_WRAP_YAZ0, 0x80, &o, salt, NULL, NULL);
    o.data[10] ^= 0x55;                                      /* "USA" original differs */
    make_variant(&s->f[0].v[1], KP_WRAP_YAZ0, 0x80, &o, salt + 100, NULL, NULL);
    kp_buf_free(&o);

    s->f[1].path = P_STD; s->f[1].nv = 1;
    bset(&o, tmp + 20000, 12000);
    make_variant(&s->f[1].v[0], KP_WRAP_NONE, 0, &o, salt, P_KR, &s->kr);
    kp_buf_free(&o);

    s->f[2].path = P_ZL; s->f[2].nv = 1;
    bset(&o, tmp + 1000, 7000);
    make_variant(&s->f[2].v[0], KP_WRAP_ZLIB, 6, &o, salt, NULL, NULL);
    kp_buf_free(&o);

    s->f[3].path = P_SZ; s->f[3].nv = 1;
    bset(&o, tmp + 3000, 5000);
    make_variant(&s->f[3].v[0], KP_WRAP_SZLIB, 9, &o, salt, NULL, NULL);
    kp_buf_free(&o);

    s->f[4].path = P_MISS; s->f[4].nv = 1;
    bset(&o, tmp, 100);
    make_variant(&s->f[4].v[0], KP_WRAP_NONE, 0, &o, salt, NULL, NULL);
    kp_buf_free(&o);
    s->nf = 5;
    free(tmp);
    (void)e;
}

static void scen_install_originals(const env *e, const scen *s)
{
    put(pj(e->mlc, P_MSG, NULL), s->f[0].v[0].raw.data, s->f[0].v[0].raw.size);
    put(pj(e->mlc, P_STD, NULL), s->f[1].v[0].raw.data, s->f[1].v[0].raw.size);
    put(pj(e->mlc, P_KR, NULL), s->kr.data, s->kr.size);
    put(pj(e->mlc, P_ZL, NULL), s->f[2].v[0].raw.data, s->f[2].v[0].raw.size);
    put(pj(e->mlc, P_SZ, NULL), s->f[3].v[0].raw.data, s->f[3].v[0].raw.size);
}

static void scen_free(scen *s)
{
    int i, j;
    for (i = 0; i < s->nf; i++) for (j = 0; j < s->f[i].nv; j++) tvar_free(&s->f[i].v[j]);
    kp_buf_free(&s->kr);
}

static int all_patched(const env *e, const scen *s)
{
    return is_patched(pj(e->mlc, P_MSG, NULL), &s->f[0].v[0]) && is_patched(pj(e->mlc, P_STD, NULL), &s->f[1].v[0]) &&
           is_patched(pj(e->mlc, P_ZL, NULL), &s->f[2].v[0]) && is_patched(pj(e->mlc, P_SZ, NULL), &s->f[3].v[0]);
}

static int all_original(const env *e, const scen *s)
{
    return file_is(pj(e->mlc, P_MSG, NULL), &s->f[0].v[0].raw) && file_is(pj(e->mlc, P_STD, NULL), &s->f[1].v[0].raw) &&
           file_is(pj(e->mlc, P_ZL, NULL), &s->f[2].v[0].raw) && file_is(pj(e->mlc, P_SZ, NULL), &s->f[3].v[0].raw) &&
           file_is(pj(e->mlc, P_KR, NULL), &s->kr) && !exists(pj(e->mlc, P_MISS, NULL));
}

static int log_lines(const env *e)
{
    kp_buf b;
    size_t i;
    int n = 0;
    if (kp_read_file(e->log, &b) != KP_OK) return 0;
    for (i = 0; i < b.size; i++) n += b.data[i] == '\n';
    kp_buf_free(&b);
    return n;
}

#define EXPECT_REPORT(r, a, u, al, rs, ao, mi, sk, fa) do { \
    CHECK_EQ((r).applied, a); CHECK_EQ((r).updated, u); CHECK_EQ((r).already, al); CHECK_EQ((r).restored, rs); \
    CHECK_EQ((r).already_original, ao); CHECK_EQ((r).missing, mi); CHECK_EQ((r).skipped, sk); CHECK_EQ((r).failed, fa); } while (0)

static void test_install_basic(void)
{
    env e;
    scen s;
    kp_report r;
    rec ev;
    int lines;

    env_init(&e);
    scen_make(&e, &s, 1);
    scen_install_originals(&e, &s);
    write_pkg(&e, "1.0", s.f, s.nf);

    /* status on a fresh console */
    CHECK(run_op(&e, OP_STATUS, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.total, 5);
    CHECK_EQ(r.state_count[KP_ST_ORIGINAL], 4);
    CHECK_EQ(r.state_count[KP_ST_MISSING], 1);
    CHECK_EQ(rec_count(&ev, KP_EV_STATUS), 5);
    CHECK(ev.total == 5 && ev.idx[0] == 0 && ev.idx[4] == 4);

    /* dry run: reports, writes nothing but the log */
    CHECK(run_op(&e, OP_APPLY, 1, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 4, 0, 0, 0, 0, 1, 0, 0);
    CHECK(all_original(&e, &s));
    CHECK(!exists(e.bak));
    CHECK_EQ(count_leftovers(&e), 0);
    CHECK_EQ(count_files(e.mlc), 5);
    CHECK(log_lines(&e) > 0);

    /* a backup root that is the mlc root (B/P == P) or inside it is refused before anything is touched */
    {
        env e2 = e;
        memcpy(e2.bak, e.mlc, sizeof e2.bak);
        CHECK(run_op(&e2, OP_APPLY, 0, NULL, &r, &ev) == KP_E_ARG);
        CHECK(run_op(&e2, OP_RESTORE, 0, NULL, &r, &ev) == KP_E_ARG);
        CHECK(strlen(e.mlc) + 5 < sizeof e2.bak);
        memcpy(e2.bak + strlen(e.mlc), "/bak", 5);
        CHECK(run_op(&e2, OP_APPLY, 0, NULL, &r, &ev) == KP_E_ARG);
        CHECK(all_original(&e, &s) && !exists(e2.bak));
    }

    /* apply */
    lines = log_lines(&e);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 4, 0, 0, 0, 0, 1, 0, 0);
    if (r.applied != 4) rec_dump(&ev);
    CHECK(all_patched(&e, &s));
    CHECK(file_is(pj(e.mlc, P_KR, NULL), &s.kr));             /* ref untouched */
    CHECK(file_is(pj(e.bak, P_MSG, NULL), &s.f[0].v[0].raw));  /* backups are the originals */
    CHECK(file_is(pj(e.bak, P_STD, NULL), &s.f[1].v[0].raw));
    CHECK(file_is(pj(e.bak, P_ZL, NULL), &s.f[2].v[0].raw));
    CHECK(file_is(pj(e.bak, P_SZ, NULL), &s.f[3].v[0].raw));
    CHECK(!exists(pj(e.bak, P_KR, NULL)) && !exists(pj(e.mlc, P_MISS, NULL)));
    CHECK_EQ(count_leftovers(&e), 0);
    CHECK_EQ(log_lines(&e), lines + 2 + 5);                    /* start + 5 events + done */

    /* again: already */
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 0, 0, 4, 0, 0, 1, 0, 0);
    CHECK(run_op(&e, OP_STATUS, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.state_count[KP_ST_PATCHED], 4);

    /* dry-run restore writes nothing */
    CHECK(run_op(&e, OP_RESTORE, 1, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 0, 0, 0, 4, 0, 1, 0, 0);
    CHECK(all_patched(&e, &s));

    /* restore */
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 0, 0, 0, 4, 0, 1, 0, 0);
    CHECK(all_original(&e, &s));
    CHECK(file_is(pj(e.bak, P_MSG, NULL), &s.f[0].v[0].raw)); /* backups kept */
    CHECK_EQ(count_leftovers(&e), 0);

    /* restore again: already original */
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 0, 0, 0, 0, 4, 1, 0, 0);

    /* apply after restore reuses the existing backups */
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 4, 0, 0, 0, 0, 1, 0, 0);
    CHECK(all_patched(&e, &s));

    /* a file that is neither original nor patched is left alone (apply and restore) */
    {
        static const uint8_t junk[] = "system update put a different file here";
        put(pj(e.mlc, P_ZL, NULL), junk, sizeof junk);
        CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
        EXPECT_REPORT(r, 0, 0, 3, 0, 0, 1, 1, 0);
        CHECK(rec_count(&ev, KP_EV_SKIP_MISMATCH) == 1);
        CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);
        EXPECT_REPORT(r, 0, 0, 0, 3, 0, 1, 1, 0);
        {
            kp_buf j;
            bset(&j, junk, sizeof junk);
            CHECK(file_is(pj(e.mlc, P_ZL, NULL), &j));
            kp_buf_free(&j);
        }
        CHECK(run_op(&e, OP_STATUS, 0, NULL, &r, &ev) == KP_OK);
        CHECK_EQ(r.state_count[KP_ST_UNKNOWN], 1);
        CHECK_EQ(r.state_count[KP_ST_ORIGINAL], 3);
    }
    scen_free(&s);
    env_free(&e);
}

static void test_install_edge(void)
{
    env e;
    scen s;
    kp_report r;
    rec ev;

    /* backup exists with another hash -> skip, nothing written */
    env_init(&e);
    scen_make(&e, &s, 2);
    scen_install_originals(&e, &s);
    write_pkg(&e, "1.0", s.f, s.nf);
    put(pj(e.bak, P_MSG, NULL), (const uint8_t *)"someone else's backup", 21);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 3, 0, 0, 0, 0, 1, 1, 0);
    CHECK(rec_count(&ev, KP_EV_SKIP_BACKUP) == 1);
    CHECK(file_is(pj(e.mlc, P_MSG, NULL), &s.f[0].v[0].raw));
    CHECK_EQ(count_leftovers(&e), 0);
    /* restore with that foreign backup: skipped, other files restored */
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.restored, 3);
    CHECK_EQ(r.skipped, 1);
    CHECK(all_original(&e, &s));
    scen_free(&s);
    env_free(&e);

    /* the other region's variant is picked when that original is present */
    env_init(&e);
    scen_make(&e, &s, 3);
    scen_install_originals(&e, &s);
    put(pj(e.mlc, P_MSG, NULL), s.f[0].v[1].raw.data, s.f[0].v[1].raw.size);
    write_pkg(&e, "1.0", s.f, s.nf);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 4, 0, 0, 0, 0, 1, 0, 0);
    CHECK(is_patched(pj(e.mlc, P_MSG, NULL), &s.f[0].v[1]));
    CHECK(file_is(pj(e.bak, P_MSG, NULL), &s.f[0].v[1].raw));
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);
    CHECK(file_is(pj(e.mlc, P_MSG, NULL), &s.f[0].v[1].raw));
    scen_free(&s);
    env_free(&e);

    /* damaged diff, missing diff, missing ref -> failed, file untouched, no backup written */
    env_init(&e);
    scen_make(&e, &s, 4);
    scen_install_originals(&e, &s);
    write_pkg(&e, "1.0", s.f, s.nf);
    {
        kp_buf d;
        CHECK(kp_read_file(pj(e.pkg, "diffs/0001.kdf", NULL), &d) == KP_OK);
        d.data[d.size / 2] ^= 1;
        put(pj(e.pkg, "diffs/0001.kdf", NULL), d.data, d.size);
        kp_buf_free(&d);
    }
    remove(pj(e.pkg, "diffs/0004.kdf", NULL));              /* zlib file's diff (0001-0002 msg, 0003 std) */
    remove(pj(e.mlc, P_KR, NULL));                          /* ref of CafeStd */
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_E_FONT); /* no font: nothing else either */
    EXPECT_REPORT(r, 0, 0, 0, 0, 0, 0, 0, 1);
    CHECK(file_is(pj(e.mlc, P_SZ, NULL), &s.f[3].v[0].raw));
    CHECK(!exists(pj(e.bak, P_MSG, NULL)) && !exists(pj(e.bak, P_STD, NULL)) && !exists(pj(e.bak, P_ZL, NULL)));
    /* the ref is found in the backup folder too */
    put(pj(e.bak, P_KR, NULL), s.kr.data, s.kr.size);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK(is_patched(pj(e.mlc, P_STD, NULL), &s.f[1].v[0]));
    EXPECT_REPORT(r, 2, 0, 0, 0, 0, 1, 0, 2);
    CHECK(file_is(pj(e.mlc, P_MSG, NULL), &s.f[0].v[0].raw));
    CHECK(file_is(pj(e.mlc, P_ZL, NULL), &s.f[2].v[0].raw));
    CHECK(is_patched(pj(e.mlc, P_SZ, NULL), &s.f[3].v[0]));
    /* a ref with the wrong content in both places fails */
    scen_free(&s);
    env_free(&e);

    /* ref that this package patches itself (listed earlier): read from the backup */
    env_init(&e);
    scen_make(&e, &s, 5);
    {
        kp_buf o;
        tfile files[2];
        memset(files, 0, sizeof files);
        files[0].path = P_KR; files[0].nv = 1;
        make_variant(&files[0].v[0], KP_WRAP_NONE, 0, &s.kr, 9, NULL, NULL);
        files[1].path = P_STD; files[1].nv = 1;
        bset(&o, (const uint8_t *)"standard font bytes .................................", 50);
        make_variant(&files[1].v[0], KP_WRAP_NONE, 0, &o, 9, P_KR, &s.kr);
        kp_buf_free(&o);
        put(pj(e.mlc, P_KR, NULL), s.kr.data, s.kr.size);
        put(pj(e.mlc, P_STD, NULL), files[1].v[0].raw.data, files[1].v[0].raw.size);
        write_pkg(&e, "1.0", files, 2);
        CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
        EXPECT_REPORT(r, 2, 0, 0, 0, 0, 0, 0, 0);
        CHECK(is_patched(pj(e.mlc, P_KR, NULL), &files[0].v[0]));
        CHECK(is_patched(pj(e.mlc, P_STD, NULL), &files[1].v[0]));
        /* reapply after restoring only CafeStd: its ref is still the patched CafeKr -> backup used */
        CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);
        CHECK_EQ(r.restored, 2);
        tvar_free(&files[0].v[0]); tvar_free(&files[1].v[0]);
    }
    scen_free(&s);
    env_free(&e);

    /* bfttf: no key -> skip-key; wrong key -> failed; right key -> applied */
    env_init(&e);
    {
        tfile f;
        kp_buf o;
        char keyfile[400], badkey[400];
        uint8_t ttf[3001];
        fill_random(ttf, sizeof ttf);
        memset(&f, 0, sizeof f);
        f.path = "sys/title/0005001b/10042400/content/CafeCn.bfttf"; f.nv = 1;
        bset(&o, ttf, sizeof ttf);
        make_variant(&f.v[0], KP_WRAP_BFTTF, TEST_MAGIC, &o, 7, NULL, NULL);
        kp_buf_free(&o);
        put(pj(e.mlc, f.path, NULL), f.v[0].raw.data, f.v[0].raw.size);
        write_pkg(&e, "1.0", &f, 1);
        snprintf(keyfile, sizeof keyfile, "%s/key.txt", e.root);
        snprintf(badkey, sizeof badkey, "%s/badkey.txt", e.root);
        put(badkey, (const uint8_t *)"5EC0FFEF\n", 9);
        CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);  /* default key path: absent */
        EXPECT_REPORT(r, 0, 0, 0, 0, 0, 0, 1, 0);
        CHECK(rec_count(&ev, KP_EV_SKIP_KEY) == 1);
        CHECK(run_op(&e, OP_APPLY, 0, badkey, &r, &ev) == KP_OK);
        EXPECT_REPORT(r, 0, 0, 0, 0, 0, 0, 0, 1);
        put(keyfile, (const uint8_t *)"garbage", 7);
        CHECK(run_op(&e, OP_APPLY, 0, keyfile, &r, &ev) == KP_OK);
        CHECK(rec_count(&ev, KP_EV_SKIP_KEY) == 1);
        put(pj(e.pkg, "bfttf_key.txt", NULL), (const uint8_t *)"\xEF\xBB\xBF 0x5ec0ffee \r\n", 17);
        CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);   /* default key path, BOM, 0x, CRLF */
        EXPECT_REPORT(r, 1, 0, 0, 0, 0, 0, 0, 0);
        CHECK(is_patched(pj(e.mlc, f.path, NULL), &f.v[0]));
        CHECK(run_op(&e, OP_STATUS, 0, NULL, &r, &ev) == KP_OK);
        CHECK_EQ(r.state_count[KP_ST_PATCHED], 1);
        remove(pj(e.pkg, "bfttf_key.txt", NULL));
        CHECK(run_op(&e, OP_STATUS, 0, NULL, &r, &ev) == KP_OK);   /* patched, but cannot tell without key */
        CHECK_EQ(r.state_count[KP_ST_UNKNOWN], 1);
        CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);
        CHECK(rec_count(&ev, KP_EV_SKIP_KEY) == 1);
        put(keyfile, (const uint8_t *)"5ec0ffee", 8);
        CHECK(run_op(&e, OP_RESTORE, 0, keyfile, &r, &ev) == KP_OK);
        CHECK_EQ(r.restored, 1);
        CHECK(file_is(pj(e.mlc, f.path, NULL), &f.v[0].raw));
        tvar_free(&f.v[0]);
    }
    env_free(&e);

    /* a folder where the file should be, and no backup folder given */
    env_init(&e);
    scen_make(&e, &s, 6);
    scen_install_originals(&e, &s);
    write_pkg(&e, "1.0", s.f, s.nf);
    remove(pj(e.mlc, P_ZL, NULL));
    kp_mkdirs_for(pj(e.mlc, P_ZL, "/x"));
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 3, 0, 0, 0, 0, 1, 0, 1);
    {
        kp_options o;
        kp_manifest *m;
        char err[128];
        memset(&o, 0, sizeof o);
        o.mlc_root = e.mlc; o.pkg_dir = e.pkg; o.backup_root = NULL;
        CHECK(kp_manifest_load(e.pkg, &m, err, sizeof err) == KP_OK);
        remove(pj(e.mlc, P_SZ, NULL));
        put(pj(e.mlc, P_SZ, NULL), s.f[3].v[0].raw.data, s.f[3].v[0].raw.size);
        CHECK(kp_apply(&o, m, &r) == KP_E_NOTREADY);          /* report pointer may also be NULL below */
        CHECK_EQ(r.skipped, 1);                               /* SZ: original but no backup folder */
        CHECK(kp_status(&o, m, NULL) == KP_OK);
        o.mlc_root = "";
        CHECK(kp_status(&o, m, &r) == KP_E_ARG);
        CHECK(kp_status(NULL, m, &r) == KP_E_ARG);
        CHECK(kp_status(&o, NULL, &r) == KP_E_ARG);
        kp_manifest_free(m);
    }
    scen_free(&s);
    env_free(&e);
}

static void test_install_update(void)
{
    env e;
    scen s1, s2;
    kp_report r;
    rec ev;
    int i;

    env_init(&e);
    scen_make(&e, &s1, 10);
    scen_make(&e, &s2, 20);
    scen_install_originals(&e, &s1);
    write_pkg(&e, "1.0", s1.f, s1.nf);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK(all_patched(&e, &s1));

    /* v2 knows v1's results */
    for (i = 0; i < s2.nf; i++) {
        int j;
        for (j = 0; j < s2.f[i].nv; j++) {
            kp_sha1(s1.f[i].v[j].result.data, s1.f[i].v[j].result.size, s2.f[i].v[j].prev[0]);
            s2.f[i].v[j].nprev = 1;
        }
    }
    write_pkg(&e, "2.0", s2.f, s2.nf);
    CHECK(run_op(&e, OP_STATUS, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.state_count[KP_ST_OLD_PATCH], 4);
    CHECK(run_op(&e, OP_APPLY, 1, NULL, &r, &ev) == KP_OK);   /* dry run */
    EXPECT_REPORT(r, 0, 4, 0, 0, 0, 1, 0, 0);
    CHECK(all_patched(&e, &s1));
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 0, 4, 0, 0, 0, 1, 0, 0);
    CHECK(all_patched(&e, &s2));
    CHECK(file_is(pj(e.bak, P_MSG, NULL), &s1.f[0].v[0].raw));
    CHECK_EQ(count_leftovers(&e), 0);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 0, 0, 4, 0, 0, 1, 0, 0);

    /* old patch but no backup / bad backup -> skip-backup, untouched */
    write_pkg(&e, "1.0", s1.f, s1.nf);
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);  /* s1 does not know s2 results */
    CHECK_EQ(r.skipped, 4);
    write_pkg(&e, "2.0", s2.f, s2.nf);
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.restored, 4);
    write_pkg(&e, "1.0", s1.f, s1.nf);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.applied, 4);
    write_pkg(&e, "2.0", s2.f, s2.nf);
    remove(pj(e.bak, P_MSG, NULL));
    put(pj(e.bak, P_ZL, NULL), (const uint8_t *)"x", 1);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 0, 2, 0, 0, 0, 1, 2, 0);
    CHECK(is_patched(pj(e.mlc, P_MSG, NULL), &s1.f[0].v[0]));
    CHECK(is_patched(pj(e.mlc, P_ZL, NULL), &s1.f[2].v[0]));
    scen_free(&s1);
    scen_free(&s2);
    env_free(&e);
}

/* power loss: build every intermediate state of the replace sequence by hand, then recover */
static void test_install_powerloss(void)
{
    env e;
    scen s;
    kp_report r;
    rec ev;
    kp_buf patched;
    char P[1024];

    env_init(&e);
    scen_make(&e, &s, 30);
    scen_install_originals(&e, &s);
    write_pkg(&e, "1.0", s.f, s.nf);
    snprintf(P, sizeof P, "%s", pj(e.mlc, P_MSG, NULL)); /* pj() buffers rotate */
    /* a correctly patched P (as the engine would write it) */
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK(kp_read_file(P, &patched) == KP_OK);
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);
    CHECK(all_original(&e, &s));

    /* S1: P original + partial P.kptmp -> tmp removed; apply then works */
    put(pj(e.mlc, P_MSG, ".kptmp"), patched.data, patched.size / 2);
    CHECK(run_op(&e, OP_RECOVER, 1, NULL, &r, &ev) == KP_OK);  /* dry run: nothing changes */
    CHECK_EQ(r.recovered, 1);
    CHECK(exists(pj(e.mlc, P_MSG, ".kptmp")));
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.recovered, 1);
    CHECK_EQ(r.applied, 4);
    CHECK(all_patched(&e, &s));
    CHECK_EQ(count_leftovers(&e), 0);
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);

    /* S2: P renamed to .kpold, complete .kptmp, no P -> back to the original */
    rename(P, pj(e.mlc, P_MSG, ".kpold"));
    put(pj(e.mlc, P_MSG, ".kptmp"), patched.data, patched.size);
    CHECK(run_op(&e, OP_RECOVER, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.recovered, 2);
    CHECK_EQ(r.failed, 0);
    CHECK(file_is(P, &s.f[0].v[0].raw));
    CHECK_EQ(count_leftovers(&e), 0);

    /* S3: new P in place, .kpold still there -> .kpold removed, file stays patched */
    rename(P, pj(e.mlc, P_MSG, ".kpold"));
    put(P, patched.data, patched.size);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.recovered, 1);
    CHECK_EQ(r.already, 1);
    CHECK_EQ(r.applied, 3);
    CHECK(file_is(P, &patched));
    CHECK_EQ(count_leftovers(&e), 0);
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);

    /* S4a: only a complete patched .kptmp left -> moved into place */
    rename(P, pj(e.mlc, P_MSG, ".gone"));
    put(pj(e.mlc, P_MSG, ".kptmp"), patched.data, patched.size);
    CHECK(run_op(&e, OP_RECOVER, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.recovered, 1);
    CHECK(file_is(P, &patched));
    remove(P);

    /* S4b: only a complete original .kptmp left (interrupted restore) -> moved into place */
    put(pj(e.mlc, P_MSG, ".kptmp"), s.f[0].v[0].raw.data, s.f[0].v[0].raw.size);
    CHECK(run_op(&e, OP_RECOVER, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.recovered, 1);
    CHECK(file_is(P, &s.f[0].v[0].raw));
    remove(P);

    /* S4c: only a damaged .kptmp, backup present -> backup copied to P */
    put(pj(e.mlc, P_MSG, ".kptmp"), patched.data, patched.size - 1);
    CHECK(run_op(&e, OP_RECOVER, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.recovered, 1);
    CHECK_EQ(r.failed, 0);
    CHECK(file_is(P, &s.f[0].v[0].raw));
    CHECK_EQ(count_leftovers(&e), 0);

    /* S4d: damaged .kptmp and no usable backup -> failed, .kptmp kept for manual recovery */
    remove(P);
    rename(pj(e.bak, P_MSG, NULL), pj(e.bak, P_MSG, ".saved"));
    put(pj(e.mlc, P_MSG, ".kptmp"), patched.data, 10);
    CHECK(run_op(&e, OP_RECOVER, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.failed, 1);
    CHECK(exists(pj(e.mlc, P_MSG, ".kptmp")) && !exists(P));
    put(pj(e.bak, P_MSG, NULL), (const uint8_t *)"wrong", 5);   /* a backup with the wrong hash is not used */
    CHECK(run_op(&e, OP_RECOVER, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.failed, 1);
    CHECK(!exists(P));
    remove(pj(e.bak, P_MSG, NULL));
    rename(pj(e.bak, P_MSG, ".saved"), pj(e.bak, P_MSG, NULL));
    CHECK(run_op(&e, OP_RECOVER, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.recovered, 1);
    CHECK(file_is(P, &s.f[0].v[0].raw));

    /* interrupted restore: P gone, .kpold = patched, .kptmp = original -> back to patched, then restore */
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    rename(P, pj(e.mlc, P_MSG, ".kpold"));
    put(pj(e.mlc, P_MSG, ".kptmp"), s.f[0].v[0].raw.data, s.f[0].v[0].raw.size);
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.recovered, 2);
    CHECK_EQ(r.restored, 4);
    CHECK(all_original(&e, &s));
    CHECK_EQ(count_leftovers(&e), 0);

    /* unfinished backup write: B/P missing, B/P.kptmp partial -> removed, backup written properly */
    rename(pj(e.bak, P_MSG, NULL), pj(e.root, "msg.bak", NULL));
    put(pj(e.bak, P_MSG, ".kptmp"), s.f[0].v[0].raw.data, 100);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.recovered, 1);
    CHECK_EQ(r.applied, 4);
    CHECK(file_is(pj(e.bak, P_MSG, NULL), &s.f[0].v[0].raw));
    CHECK_EQ(count_leftovers(&e), 0);

    /* stale .kpold next to a good P while P.kptmp also exists: both removed, P kept */
    put(pj(e.mlc, P_MSG, ".kpold"), (const uint8_t *)"old", 3);
    put(pj(e.mlc, P_MSG, ".kptmp"), (const uint8_t *)"tmp", 3);
    CHECK(run_op(&e, OP_RECOVER, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.recovered, 2);
    CHECK(file_is(P, &patched));
    CHECK_EQ(count_leftovers(&e), 0);

    kp_buf_free(&patched);
    scen_free(&s);
    env_free(&e);
}


/* error paths of the replace sequence, driven by failing rename()/remove() calls */
static void test_install_faults(void)
{
    env e;
    tfile f;
    kp_buf o;
    kp_report r;
    rec ev;
    char P[1024];
    uint8_t data[4000];

    env_init(&e);
    fill_texty(data, sizeof data);
    memset(&f, 0, sizeof f);
    f.path = "sys/title/00050010/10047000/content/one.szs"; f.nv = 1;
    bset(&o, data, sizeof data);
    make_variant(&f.v[0], KP_WRAP_YAZ0, 0, &o, 50, NULL, NULL);
    kp_buf_free(&o);
    snprintf(P, sizeof P, "%s", pj(e.mlc, f.path, NULL));
    put(P, f.v[0].raw.data, f.v[0].raw.size);
    write_pkg(&e, "1.0", &f, 1);

    /* renames on a fresh apply: 1 backup tmp->B, 2 P->P.kpold, 3 P.kptmp->P */
    fail_renames(1, 1);                                     /* backup cannot be renamed */
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 0, 0, 0, 0, 0, 0, 1, 0);
    CHECK(rec_count(&ev, KP_EV_SKIP_BACKUP) == 1);
    CHECK(file_is(P, &f.v[0].raw) && !exists(pj(e.bak, f.path, NULL)));
    CHECK_EQ(count_leftovers(&e), 0);

    fail_renames(2, 1);                                     /* P -> .kpold fails: unchanged */
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 0, 0, 0, 0, 0, 0, 0, 1);
    CHECK(file_is(P, &f.v[0].raw));
    CHECK(file_is(pj(e.bak, f.path, NULL), &f.v[0].raw)); /* backup is in place now */
    CHECK_EQ(count_leftovers(&e), 0);

    fail_renames(2, 1);                                     /* backup exists now: 1 P->.kpold, 2 tmp->P fails, rollback ok */
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.failed, 1);
    CHECK(file_is(P, &f.v[0].raw));
    CHECK_EQ(count_leftovers(&e), 0);

    fail_renames(2, 2);                                     /* tmp->P and the rollback both fail */
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.failed, 1);
    CHECK(strstr(ev.msg[0], ".kpold") != NULL);
    CHECK(!exists(P) && exists(pj(e.mlc, f.path, ".kpold")) && exists(pj(e.mlc, f.path, ".kptmp")));
    fail_renames(-1, 0);
    CHECK(run_op(&e, OP_RECOVER, 0, NULL, &r, &ev) == KP_OK); /* back to the original */
    CHECK_EQ(r.recovered, 2);
    CHECK(file_is(P, &f.v[0].raw));
    CHECK_EQ(count_leftovers(&e), 0);

    fail_removes(1, 1);                                     /* .kpold cannot be removed: applied, note */
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    EXPECT_REPORT(r, 1, 0, 0, 0, 0, 0, 0, 0);
    CHECK(strstr(ev.msg[0], "kpold") != NULL);
    CHECK(is_patched(P, &f.v[0]) && exists(pj(e.mlc, f.path, ".kpold")));
    fail_removes(1, 1);                                     /* and recover cannot remove it either */
    CHECK(run_op(&e, OP_RECOVER, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.failed, 1);
    fail_removes(-1, 0);
    CHECK(run_op(&e, OP_RESTORE, 0, NULL, &r, &ev) == KP_OK); /* recover then restore */
    CHECK_EQ(r.recovered, 1);
    CHECK_EQ(r.restored, 1);
    CHECK(file_is(P, &f.v[0].raw));
    CHECK_EQ(count_leftovers(&e), 0);

    /* a .kpold that cannot be cleared blocks the replace instead of being renamed over */
    put(pj(e.mlc, f.path, ".kpold"), (const uint8_t *)"stale", 5);
    fail_removes(1, 1);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.failed, 2);                                  /* recover's remove + the blocked replace */
    CHECK(file_is(P, &f.v[0].raw));
    fail_removes(-1, 0);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK);
    CHECK_EQ(r.applied, 1);
    CHECK_EQ(count_leftovers(&e), 0);

    tvar_free(&f.v[0]);
    env_free(&e);
}


/* ---------------------------------------------------------------- systematic power-loss / failure walk
 * For each scenario and each mode (fail, crash) the operation is run with the injection at step 1, 2,
 * 3, ... until a run gets through without reaching the injected step. After every injected stop:
 * kp_recover (no injection), then every file must hold exactly one of its allowed contents (never
 * missing, never partial), each backup must be absent or the exact original, no .kptmp/.kpold may be
 * left, and running the operation again must reach the scenario's final state. In crash mode the
 * state left by the crash is also recovered with a crash injected at every step of kp_recover. */

typedef struct {
    const char *name;
    opk op;
    const kp_buf *allowed[4][3];   /* per checked file: allowed contents after recover (NULL-terminated) */
    const kp_buf *final[4];        /* contents after the operation ran to the end */
    int backup_required;           /* backups must exist after recover */
} inj_scen;

static const char *const INJ_FILES[4] = { P_MSG, P_STD, P_ZL, P_SZ };

static void snap(const env *e, const char *suffix, int restore)
{
    char cmd[1024];
    if (restore) snprintf(cmd, sizeof cmd, "rm -rf '%s' && cp -a '%s%s' '%s'", e->root, e->root, suffix, e->root);
    else snprintf(cmd, sizeof cmd, "rm -rf '%s%s' && cp -a '%s' '%s%s'", e->root, suffix, e->root, e->root, suffix);
    if (system(cmd) != 0) { fprintf(stderr, "snapshot failed\n"); exit(2); }
}

static void snap_drop(const env *e, const char *suffix)
{
    char cmd[1024];
    snprintf(cmd, sizeof cmd, "rm -rf '%s%s'", e->root, suffix);
    if (system(cmd) != 0) exit(2);
}

/* run op with the manifest loaded beforehand, so that only the operation's own steps are counted */
static int run_inj(const env *e, opk op, int mode, int at, kp_report *r)
{
    kp_options o;
    kp_manifest *m = NULL;
    char err[256];
    rec ev;
    int rc;
    memset(&o, 0, sizeof o);
    memset(&ev, 0, sizeof ev);
    o.mlc_root = e->mlc; o.pkg_dir = e->pkg; o.backup_root = e->bak; o.log_file = e->log;
    o.on_event = on_ev; o.ctx = &ev;
    if (kp_manifest_load(e->pkg, &m, err, sizeof err) != KP_OK) { fprintf(stderr, "manifest: %s\n", err); exit(2); }
    g_inj_steps = 0; g_inj_at = at; g_inj_what[0] = '\0'; g_inj_mode = mode;
    switch (op) {
    case OP_APPLY: rc = kp_apply(&o, m, r); break;
    case OP_RESTORE: rc = kp_restore(&o, m, r); break;
    default: rc = kp_recover(&o, m, r); break;
    }
    g_inj_mode = INJ_OFF;
    kp_manifest_free(m);
    return rc;
}

/* run in a child that stops at step `at`. Returns 1 if the child stopped there, 0 if it finished. */
static int crash_child(const env *e, opk op, int at)
{
    pid_t pid;
    int st = 0;
    fflush(stdout); fflush(stderr);
    pid = fork();
    if (pid < 0) { perror("fork"); exit(2); }
    if (pid == 0) {
        kp_report r;
        run_inj(e, op, INJ_CRASH, at, &r);
        _exit(0);
    }
    if (waitpid(pid, &st, 0) != pid || !WIFEXITED(st)) { fprintf(stderr, "child died oddly\n"); exit(2); }
    if (WEXITSTATUS(st) == INJ_CRASH_EXIT) return 1;
    if (WEXITSTATUS(st) != 0) { fprintf(stderr, "child exit %d\n", WEXITSTATUS(st)); exit(2); }
    return 0;
}

/* invariants after recover; returns 1 when all hold (reports the first broken one) */
static int inj_check(const env *e, const inj_scen *sc, const scen *s, const char *ctx)
{
    int i, j, ok = 1;
    for (i = 0; i < 4; i++) {
        int match = 0;
        for (j = 0; j < 3 && sc->allowed[i][j]; j++) match |= file_is(pj(e->mlc, INJ_FILES[i], NULL), sc->allowed[i][j]);
        if (!match) { fprintf(stderr, "  [%s] %s: %s is not an allowed content (%s)\n", sc->name, ctx, INJ_FILES[i], exists(pj(e->mlc, INJ_FILES[i], NULL)) ? "wrong bytes" : "missing"); ok = 0; }
        if (exists(pj(e->bak, INJ_FILES[i], NULL)) ? !file_is(pj(e->bak, INJ_FILES[i], NULL), &s->f[i].v[0].raw) : sc->backup_required) {
            fprintf(stderr, "  [%s] %s: backup of %s wrong or missing\n", sc->name, ctx, INJ_FILES[i]); ok = 0;
        }
    }
    if (!file_is(pj(e->mlc, P_KR, NULL), &s->kr) || exists(pj(e->mlc, P_MISS, NULL))) { fprintf(stderr, "  [%s] %s: ref/missing file touched\n", sc->name, ctx); ok = 0; }
    if (count_leftovers(e) != 0) { fprintf(stderr, "  [%s] %s: leftovers after recover\n", sc->name, ctx); ok = 0; }
    return ok;
}

static int inj_final(const env *e, const inj_scen *sc, const char *ctx)
{
    kp_report r;
    int i, ok = 1;
    run_inj(e, sc->op, INJ_OFF, 0, &r);
    if (r.failed || (sc->op != OP_RECOVER && r.skipped)) { fprintf(stderr, "  [%s] %s: rerun failed=%u skipped=%u\n", sc->name, ctx, (unsigned)r.failed, (unsigned)r.skipped); ok = 0; }
    for (i = 0; i < 4; i++)
        if (!file_is(pj(e->mlc, INJ_FILES[i], NULL), sc->final[i])) { fprintf(stderr, "  [%s] %s: %s not in the final state after rerun\n", sc->name, ctx, INJ_FILES[i]); ok = 0; }
    if (count_leftovers(e) != 0) { fprintf(stderr, "  [%s] %s: leftovers after rerun\n", sc->name, ctx); ok = 0; }
    return ok;
}

/* walk every step of sc->op starting from the state saved as ".start"; returns the number of steps */
static int inj_walk(env *e, const inj_scen *sc, const scen *s, int mode)
{
    int k, steps = -1, rk = 0;
    char ctx[200];
    kp_report r;
    for (k = 1; k < 2000; k++) {
        int hit;
        snap(e, ".start", 1);
        if (mode == INJ_CRASH) hit = crash_child(e, sc->op, k);
        else { run_inj(e, sc->op, INJ_FAIL, k, &r); hit = g_inj_steps >= k; }
        if (!hit) { steps = k - 1; break; }
        snprintf(ctx, sizeof ctx, "%s at step %d (%s)", mode == INJ_CRASH ? "crash" : "failure", k,
                 mode == INJ_CRASH ? "in child" : g_inj_what);
        if (mode == INJ_CRASH) {
            /* crash again at every step of the recovery of this state */
            int j;
            snap(e, ".crashed", 0);
            for (j = 1; j < 200; j++) {
                char ctx2[260];
                snap(e, ".crashed", 1);
                if (!crash_child(e, OP_RECOVER, j)) break;
                rk++;
                run_inj(e, OP_RECOVER, INJ_OFF, 0, &r);
                snprintf(ctx2, sizeof ctx2, "%s, then recover crashed at step %d", ctx, j);
                CHECK(inj_check(e, sc, s, ctx2));
            }
            snap(e, ".crashed", 1);
            snap_drop(e, ".crashed");
        }
        run_inj(e, OP_RECOVER, INJ_OFF, 0, &r);
        CHECK(inj_check(e, sc, s, ctx));
        CHECK(inj_final(e, sc, ctx));
    }
    CHECK(steps > 0);
    printf("  injection %-8s %-5s: %d steps walked%s", sc->name, mode == INJ_CRASH ? "crash" : "fail", steps,
           mode == INJ_CRASH ? "" : "\n");
    if (mode == INJ_CRASH) printf(", %d recover crashes\n", rk);
    return steps;
}

static void test_install_injection(void)
{
    env e;
    scen s1, s2;
    kp_buf patched1[4], patched2[4], orig[4];
    inj_scen sc;
    kp_report r;
    rec ev;
    int i, total = 0;

    env_init(&e);
    scen_make(&e, &s1, 60);
    scen_make(&e, &s2, 70);
    for (i = 0; i < s2.nf; i++) { /* v2 knows v1's results */
        int j;
        for (j = 0; j < s2.f[i].nv; j++) {
            kp_sha1(s1.f[i].v[j].result.data, s1.f[i].v[j].result.size, s2.f[i].v[j].prev[0]);
            s2.f[i].v[j].nprev = 1;
        }
    }
    scen_install_originals(&e, &s1);
    for (i = 0; i < 4; i++) orig[i] = s1.f[i].v[0].raw;
    write_pkg(&e, "1.0", s1.f, s1.nf);
    snap(&e, ".orig", 0);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK && r.applied == 4);
    for (i = 0; i < 4; i++) CHECK(kp_read_file(pj(e.mlc, INJ_FILES[i], NULL), &patched1[i]) == KP_OK);
    snap(&e, ".patched1", 0);
    write_pkg(&e, "2.0", s2.f, s2.nf);
    CHECK(run_op(&e, OP_APPLY, 0, NULL, &r, &ev) == KP_OK && r.updated == 4);
    for (i = 0; i < 4; i++) CHECK(kp_read_file(pj(e.mlc, INJ_FILES[i], NULL), &patched2[i]) == KP_OK);

    /* A: apply on originals */
    memset(&sc, 0, sizeof sc);
    sc.name = "apply"; sc.op = OP_APPLY;
    for (i = 0; i < 4; i++) { sc.allowed[i][0] = &orig[i]; sc.allowed[i][1] = &patched1[i]; sc.final[i] = &patched1[i]; }
    snap(&e, ".orig", 1); snap(&e, ".start", 0);
    total += inj_walk(&e, &sc, &s1, INJ_FAIL);
    total += inj_walk(&e, &sc, &s1, INJ_CRASH);

    /* B: restore from the patched state */
    sc.name = "restore"; sc.op = OP_RESTORE; sc.backup_required = 1;
    for (i = 0; i < 4; i++) sc.final[i] = &orig[i];
    snap(&e, ".patched1", 1); snap(&e, ".start", 0);
    total += inj_walk(&e, &sc, &s1, INJ_FAIL);
    total += inj_walk(&e, &sc, &s1, INJ_CRASH);

    /* C: update v1 -> v2 (from the backup) */
    sc.name = "update"; sc.op = OP_APPLY; sc.backup_required = 1;
    for (i = 0; i < 4; i++) { sc.allowed[i][0] = &patched1[i]; sc.allowed[i][1] = &patched2[i]; sc.final[i] = &patched2[i]; }
    snap(&e, ".patched1", 1); write_pkg(&e, "2.0", s2.f, s2.nf); snap(&e, ".start", 0);
    total += inj_walk(&e, &sc, &s1, INJ_FAIL);
    total += inj_walk(&e, &sc, &s1, INJ_CRASH);

    /* D: recover a file that is missing with only a damaged .kptmp left (rewritten from the backup) */
    sc.name = "recover"; sc.op = OP_RECOVER; sc.backup_required = 0;
    for (i = 0; i < 4; i++) { sc.allowed[i][0] = &orig[i]; sc.allowed[i][1] = NULL; sc.final[i] = &orig[i]; }
    snap(&e, ".orig", 1);
    put(pj(e.bak, P_MSG, NULL), orig[0].data, orig[0].size);
    rename(pj(e.mlc, P_MSG, NULL), pj(e.mlc, P_MSG, ".kptmp"));
    put(pj(e.mlc, P_MSG, ".kptmp"), (const uint8_t *)"partial", 7);
    snap(&e, ".start", 0);
    total += inj_walk(&e, &sc, &s1, INJ_FAIL);
    total += inj_walk(&e, &sc, &s1, INJ_CRASH);
    CHECK(total > 100);

    for (i = 0; i < 4; i++) { kp_buf_free(&patched1[i]); kp_buf_free(&patched2[i]); }
    snap_drop(&e, ".orig"); snap_drop(&e, ".patched1"); snap_drop(&e, ".start");
    scen_free(&s1); scen_free(&s2);
    env_free(&e);
}

/* ---------------------------------------------------------------- io / path helpers */

static void test_io(void)
{
    char *p;
    char dir[] = "/tmp/kpio.XXXXXX", path[256];
    kp_buf b;
    uint8_t d[20];
    uint64_t n;

    p = kp_path_join("storage_mlc:", "sys/title/a", NULL);
    CHECK(!strcmp(p, "storage_mlc:/sys/title/a")); free(p);
    p = kp_path_join("fs:/vol/external01/wiiu/kopatch/backup/", "sys/x", ".kptmp");
    CHECK(!strcmp(p, "fs:/vol/external01/wiiu/kopatch/backup/sys/x.kptmp")); free(p);
    p = kp_path_join("/", "a", NULL);
    CHECK(!strcmp(p, "/a")); free(p);
    CHECK(kp_path_is_safe("sys/title/0005001b/10042400/content/CafeStd.ttf"));
    CHECK(kp_path_is_safe("a") && kp_path_is_safe("a.b/.c/..d"));
    CHECK(!kp_path_is_safe("") && !kp_path_is_safe("/a") && !kp_path_is_safe("a/") && !kp_path_is_safe("a//b"));
    CHECK(!kp_path_is_safe("..") && !kp_path_is_safe("a/../b") && !kp_path_is_safe(".") && !kp_path_is_safe("a/./b"));
    CHECK(!kp_path_is_safe("a\\b") && !kp_path_is_safe("C:/x") && !kp_path_is_safe("a/b\tc") && !kp_path_is_safe("a\x7f"));
    CHECK(kp_mlc_path_is_safe("sys/title/0005001b/10042400/content/CafeStd.ttf"));
    CHECK(kp_mlc_path_is_safe("usr/title/00050000/101c9500/content/x"));
    CHECK(!kp_mlc_path_is_safe("sys/title/0005001B/10042400/content/x") && !kp_mlc_path_is_safe("sys/title/0005001b/10042400"));
    CHECK(!kp_mlc_path_is_safe("sys/title/0005001b/10042400/") && !kp_mlc_path_is_safe("sys/title/0005001b/1004240/x"));
    CHECK(!kp_mlc_path_is_safe("sys/title/0005001b/100424000/x") && !kp_mlc_path_is_safe("sys/config/x/y/z"));
    CHECK(!kp_mlc_path_is_safe("sys/title/0005001b/10042400/../x") && !kp_mlc_path_is_safe("a"));
    CHECK(!kp_mlc_path_is_safe("sys/title/0005001b/10042400/content/a.kptmp") && !kp_mlc_path_is_safe("sys/title/0005001b/10042400/content/a.kpold"));
    CHECK(kp_mlc_path_is_safe("sys/title/0005001b/10042400/content/a.kpoldx") && kp_mlc_path_is_safe("sys/title/0005001b/10042400/kptmp"));
    CHECK(kp_roots_overlap("/m/mlc01", "/m/mlc01") && kp_roots_overlap("/m/mlc01/", "/m/mlc01"));
    CHECK(kp_roots_overlap("/m/mlc01", "/m/mlc01//") && kp_roots_overlap("/m/mlc01", "/m/mlc01/bak"));
    CHECK(kp_roots_overlap("storage_mlc:", "storage_mlc:/bak") && kp_roots_overlap("/", "/bak"));
    CHECK(!kp_roots_overlap("/m/mlc01", "/m/mlc01x") && !kp_roots_overlap("/m/mlc01", "/m/bak"));
    CHECK(kp_roots_overlap("C:\\cemu\\mlc01", "C:\\cemu\\mlc01\\bak") && kp_roots_overlap("C:\\cemu\\mlc01\\", "C:\\cemu\\mlc01"));
    CHECK(!kp_roots_overlap("C:\\cemu\\mlc01", "C:\\cemu\\mlc01-bak") && !kp_roots_overlap("C:\\cemu\\mlc01", "C:\\cemu\\bak"));
    CHECK(!kp_roots_overlap("/m/mlc01/sys", "/m/mlc01") && !kp_roots_overlap("storage_mlc:", "fs:/vol/external01/wiiu/kopatch/backup"));

    CHECK(mkdtemp(dir) != NULL);
    snprintf(path, sizeof path, "%s/x/y//z/file.bin", dir);
    CHECK(kp_mkdirs_for(path) == KP_OK);
    CHECK(kp_write_file(path, (const uint8_t *)"abc", 3) == KP_OK);
    CHECK(kp_path_exists(path) == 1 && kp_path_exists(dir) == 2);
    CHECK(kp_sha1_file(path, d, &n) == KP_OK && n == 3 && hex_eq(d, "a9993e364706816aba3e25717850c26c9cd0d89d"));
    CHECK(kp_read_file(path, &b) == KP_OK && b.size == 3);
    kp_buf_free(&b);
    CHECK(kp_read_file(dir, &b) == KP_E_IO && b.data == NULL);           /* a folder is not a file */
    CHECK(kp_sha1_file(dir, d, &n) == KP_E_IO);
    snprintf(path, sizeof path, "%s/missing", dir);
    CHECK(kp_read_file(path, &b) == KP_E_IO && kp_sha1_file(path, d, NULL) == KP_E_IO);
    snprintf(path, sizeof path, "%s/x/y/z/file.bin", dir);
    CHECK(kp_mkdirs_for(pj(path, "q", NULL)) == KP_E_IO);              /* parent is a file */
    snprintf(path, sizeof path, "%s/empty", dir);
    CHECK(kp_write_file(path, NULL, 0) == KP_OK && kp_read_file(path, &b) == KP_OK && b.size == 0);
    kp_buf_free(&b);
    CHECK(kp_sha1_file(path, d, &n) == KP_OK && n == 0 && hex_eq(d, "da39a3ee5e6b4b0d3255bfef95601890afd80709"));
    snprintf(path, sizeof path, "rm -rf '%s'", dir);
    CHECK(system(path) == 0);
    CHECK(strcmp(kp_strerror(KP_E_HASH), "hash mismatch") == 0 && strcmp(kp_strerror(-99), "unknown error") == 0);
}

/* ---------------------------------------------------------------- CLI smoke test */

static int sh(const char *fmt, ...)
{
    char cmd[2048];
    va_list ap;
    int st;
    va_start(ap, fmt);
    vsnprintf(cmd, sizeof cmd, fmt, ap);
    va_end(ap);
    st = system(cmd);
    if (st == -1) return -1;
    return (st >> 8) & 0xFF;
}

static void test_cli(const char *cli)
{
    env e;
    scen s;
    uint8_t buf[5000];
    kp_buf a;
    env_init(&e);
    scen_make(&e, &s, 40);
    scen_install_originals(&e, &s);
    write_pkg(&e, "1.0", s.f, s.nf);

    fill_texty(buf, sizeof buf);
    put(pj(e.root, "plain.bin", NULL), buf, sizeof buf);
    CHECK_EQ(sh("%s yaz0 c %s/plain.bin %s/c.yaz0 128 >/dev/null", cli, e.root, e.root), 0);
    CHECK_EQ(sh("%s yaz0 d %s/c.yaz0 %s/d.bin >/dev/null", cli, e.root, e.root), 0);
    bset(&a, buf, sizeof buf);
    CHECK(file_is(pj(e.root, "d.bin", NULL), &a));
    kp_buf_free(&a);
    CHECK_EQ(sh("%s yaz0 d %s/plain.bin %s/x.bin 2>/dev/null", cli, e.root, e.root), 1);
    CHECK_EQ(sh("%s yaz0 x a b 2>/dev/null", cli), 2);

    put(pj(e.root, "src0", NULL), s.f[1].v[0].unpacked.data, s.f[1].v[0].unpacked.size);
    CHECK_EQ(sh("%s diff-apply %s/pkg/diffs/0003.kdf %s/out %s/src0 %s >/dev/null", cli, e.root, e.root, e.root,
                pj(e.mlc, P_KR, NULL)), 0);
    CHECK(file_is(pj(e.root, "out", NULL), &s.f[1].v[0].result));
    CHECK_EQ(sh("%s diff-apply %s/pkg/diffs/0003.kdf %s/out %s/src0 2>/dev/null", cli, e.root, e.root, e.root), 1);

    CHECK_EQ(sh("%s 2>/dev/null", cli), 2);
    CHECK_EQ(sh("%s apply --mlc %s --pkg %s 2>/dev/null", cli, e.mlc, e.pkg), 2);      /* no --backup */
    CHECK_EQ(sh("%s status --mlc %s --pkg %s/nope 2>/dev/null", cli, e.mlc, e.root), 2);
    CHECK_EQ(sh("%s status --mlc %s --pkg %s >/dev/null", cli, e.mlc, e.pkg), 0);
    /* the backup folder must not be the mlc folder (B/P would be P) or lie inside it, also through a symlink */
    CHECK_EQ(sh("%s apply --mlc %s --pkg %s --backup %s 2>/dev/null", cli, e.mlc, e.pkg, e.mlc), 2);
    CHECK_EQ(sh("%s apply --mlc %s --pkg %s --backup %s/ 2>/dev/null", cli, e.mlc, e.pkg, e.mlc), 2);
    CHECK_EQ(sh("%s apply --mlc %s --pkg %s --backup %s/kpbak 2>/dev/null", cli, e.mlc, e.pkg, e.mlc), 2);
    CHECK_EQ(sh("ln -s %s %s/mlclink && %s apply --mlc %s --pkg %s --backup %s/mlclink 2>/dev/null", e.mlc, e.root, cli,
                e.mlc, e.pkg, e.root), 2);
    CHECK_EQ(sh("%s restore --mlc %s/mlclink --pkg %s --backup %s/x >/dev/null 2>&1", cli, e.root, e.pkg, e.mlc), 2);
    remove(pj(e.root, "mlclink", NULL));
    CHECK(all_original(&e, &s) && !exists(pj(e.mlc, "kpbak", NULL)));
    CHECK_EQ(sh("%s apply --mlc %s --pkg %s --backup %s --dry-run >/dev/null", cli, e.mlc, e.pkg, e.bak), 0);
    CHECK(all_original(&e, &s));
    CHECK_EQ(sh("%s apply --mlc %s --pkg %s --backup %s --log %s >/dev/null", cli, e.mlc, e.pkg, e.bak, e.log), 0);
    CHECK(all_patched(&e, &s));
    put(pj(e.mlc, P_ZL, NULL), (const uint8_t *)"junk", 4);
    CHECK_EQ(sh("%s restore --mlc %s --pkg %s --backup %s >/dev/null", cli, e.mlc, e.pkg, e.bak), 1);
    CHECK_EQ(sh("%s recover --mlc %s --pkg %s --backup %s >/dev/null", cli, e.mlc, e.pkg, e.bak), 0);
    scen_free(&s);
    env_free(&e);
}

int main(int argc, char **argv)
{
    test_sha1();
    test_yaz0();
    test_wraps();
    test_diff();
    test_manifest();
    test_io();
    test_install_basic();
    test_install_edge();
    test_install_update();
    test_install_powerloss();
    test_install_faults();
    test_install_injection();
    if (argc > 1) test_cli(argv[1]);
    CHECK_EQ(g_ren_onto_existing, 0); /* the engine never renames onto an existing path */
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
