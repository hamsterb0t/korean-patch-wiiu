/* KDF2 (nested compressed parts) and the encoders the package builder must match byte for byte.
 * No fork, no --wrap: builds and runs with MinGW gcc on Windows too (make test-nested).
 *   - golden sha1 of kp_yaz0_compress / kp_lh_compress / zlib deflate on generated inputs; the same values
 *     come from tools/kpkg_wrap.yaz0_compress_kp, tools/lh.py compress and Python's zlib.compress
 *     (tests/test_kpkg_nest.py checks the Python side against the same constants)
 *   - LH: decode(encode(x)) == x, including the comb-tree fallback
 *   - KDF2: derived sources and groups (zlib, Yaz0, LH, nested), and every structural error */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "kopatch.h"

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #c); } } while (0)

static uint32_t lcg_x;
static uint32_t lcg(void) { lcg_x = (lcg_x * 1103515245u + 12345u) & 0x7FFFFFFFu; return lcg_x; }

/* same as the Python generator in tests/test_kpkg_nest.py */
static uint8_t *gen(size_t n, uint32_t seed, int kind)
{
    uint8_t *o = (uint8_t *)malloc(n ? n : 1);
    size_t i;
    lcg_x = seed;
    for (i = 0; i < n; i++) {
        uint32_t x = lcg();
        if (kind == 0) o[i] = (uint8_t)"abcdefgh \n"[(x >> 16) % 10];
        else o[i] = (i % 64 < 8 || i < 48) ? (uint8_t)((x >> 16) & 0xFF) : o[i - 48];
    }
    return o;
}

/* input on which tools/lh.py falls back to the comb tree (tree A does not fit the table layout) */
static uint8_t *gen_fallback(size_t *n_out)
{
    size_t cap = 3000 + 3 * 256 * (1 + 258), n = 0;
    uint8_t *o = (uint8_t *)malloc(cap);
    int r, j;
    lcg_x = 1;
    for (n = 0; n < 3000; n++) o[n] = (uint8_t)((lcg() >> 8) & 0xFF);
    for (r = 0; r < 3; r++)
        for (j = 0; j < 256; j++) {
            size_t L = 3 + (size_t)((j * 97 + r * 31) % 256), s;
            o[n++] = (uint8_t)((lcg() >> 8) & 0xFF);
            s = (size_t)((lcg() >> 8) % (uint32_t)(n - 300));
            memmove(o + n, o + s, L);   /* source ends before n: s + L <= n - 300 + 258 < n */
            n += L;
        }
    *n_out = n;
    return o;
}

static void hex_of(const uint8_t *d, size_t n, char out[41])
{
    uint8_t h[20];
    kp_sha1(d, n, h);
    kp_sha1_hex(h, out);
}

static int zlib_level(const uint8_t *in, size_t n, int level, kp_buf *out)
{
    return kp_zlib_wrap(in, n, 0, level, out);
}

static void test_golden(void)
{
    static const struct { size_t n; uint32_t seed; int kind; const char *yaz0, *lh, *z6, *z9; } V[] = {
        {1, 1, 0, "1bfab2fa8d2a0163eba9f3541590ee2a3854b417", "2bf507c97643244b8fb02ad9c99a03e80b0eee82",
         "489a3f999e57c084d8650d68a26690fcd4bb0477", "2b4ae236b4083a608752fc4a3a106c61e0019ee5"},
        {100, 2, 0, "d2af20d628fcd347a6dda23b14f9d4bb229f2e47", "aaec644f8fcf32fece505c72cb6fc5f3c2895721",
         "3a8a5b9abaa7a3da207afb506be75ed83332ab59", "724b6f5a2b18828c299716234afa722ab190eac5"},
        {5000, 3, 0, "b98c6307702a933579d427e651e2c77f48d49285", "656f0cb1ce2c846516fbbd8d345ea83adb096212",
         "6fa596eaafba01a7105270916f4cc72375b9d4c9", "9c4af2690c0ce3bfc9520f70bfd14c26c1020d31"},
        {70000, 4, 1, "f676c63ca2e04dfa4b55c8b5663b1101eb6c998e", "7adb57c7fcb1fee8856e8a4593b928f829cd225e",
         "d2db9a3d906f22f58b564cd12be350f9d90f801a", "627bdff611c62c00954d288d54d538d43767e17e"},
        {200000, 5, 0, "d7cf375cbd04a2759929c3a8fe288bb076e823b3", "651d51e1394839ecdc0594b729ee42eaf64aa537",
         "52be4e4272e7a1ce0c1c1bb1b0ca54179c3aa3a6", "cc97fb7505c675530740485ec414310e80a641de"},
    };
    size_t i;
    char hx[41];
    printf("zlib %s\n", zlibVersion());
    for (i = 0; i < sizeof V / sizeof V[0]; i++) {
        uint8_t *g = gen(V[i].n, V[i].seed, V[i].kind);
        kp_buf b, d;
        CHECK(kp_yaz0_compress(g, V[i].n, 0x80, &b) == KP_OK);
        hex_of(b.data, b.size, hx); CHECK(strcmp(hx, V[i].yaz0) == 0);
        kp_buf_free(&b);
        CHECK(kp_lh_compress(g, V[i].n, &b) == KP_OK);
        hex_of(b.data, b.size, hx); CHECK(strcmp(hx, V[i].lh) == 0);
        CHECK(kp_lh_decompress(b.data, b.size, &d) == KP_OK && d.size == V[i].n && memcmp(d.data, g, d.size) == 0);
        kp_buf_free(&b); kp_buf_free(&d);
        CHECK(zlib_level(g, V[i].n, 6, &b) == KP_OK);
        hex_of(b.data, b.size, hx);
        if (strcmp(hx, V[i].z6) != 0) fprintf(stderr, "zlib level 6 differs from Python's zlib for vector %u\n", (unsigned)i);
        CHECK(strcmp(hx, V[i].z6) == 0);
        kp_buf_free(&b);
        CHECK(zlib_level(g, V[i].n, 9, &b) == KP_OK);
        hex_of(b.data, b.size, hx); CHECK(strcmp(hx, V[i].z9) == 0);
        kp_buf_free(&b);
        free(g);
    }
    {
        size_t n;
        uint8_t *g = gen_fallback(&n);
        kp_buf b;
        CHECK(n == 103992);
        CHECK(kp_lh_compress(g, n, &b) == KP_OK);
        hex_of(b.data, b.size, hx); CHECK(strcmp(hx, "6e59d9f7f33ab6d46e257827e5d61742b01a2771") == 0);
        kp_buf_free(&b);
        free(g);
    }
}

static void test_lh_errors(void)
{
    kp_buf b, d;
    uint8_t one = 'x', *g = gen(3000, 9, 0);
    CHECK(kp_lh_compress(NULL, 0, &b) == KP_E_ARG);
    CHECK(kp_lh_compress(&one, 1, &b) == KP_OK && kp_lh_decompress(b.data, b.size, &d) == KP_OK && d.size == 1 && d.data[0] == 'x');
    kp_buf_free(&b); kp_buf_free(&d);
    CHECK(kp_lh_compress(g, 3000, &b) == KP_OK);
    {
        size_t cut;
        for (cut = 0; cut < b.size; cut += 37) CHECK(kp_lh_decompress(b.data, cut, &d) != KP_OK || d.size == 3000);
        b.data[0] = 0x41; CHECK(kp_lh_decompress(b.data, b.size, &d) == KP_E_FORMAT); b.data[0] = 0x40;
        b.data[1] = b.data[2] = b.data[3] = 0; CHECK(kp_lh_decompress(b.data, b.size, &d) == KP_E_FORMAT);
    }
    kp_buf_free(&b);
    free(g);
}

/* ---------------------------------------------------------------- KDF2 */
typedef struct { uint8_t d[1 << 16]; size_t n; } wb;
static void put(wb *w, const void *p, size_t n) { memcpy(w->d + w->n, p, n); w->n += n; }
static void u8(wb *w, unsigned v) { w->d[w->n++] = (uint8_t)v; }
static void vi(wb *w, uint32_t v) { while (v >= 0x80) { u8(w, (v & 0x7F) | 0x80); v >>= 7; } u8(w, v); }
static void fin(wb *w, const uint8_t *target, size_t n) { uint8_t h[20]; u8(w, 0); kp_sha1(target, n, h); put(w, h, 20); }

static int apply1(const wb *w, const uint8_t *src, size_t srclen, kp_buf *out)
{
    const uint8_t *s[1] = {src};
    size_t l[1] = {srclen};
    return kp_diff_apply(w->d, w->n, s, l, 1, out);
}

static void test_kdf2(void)
{
    /* original: "HEAD" + zlib(P) + "MID" + yaz0(Q) + lh(R); result: P, Q, R changed in the middle */
    uint8_t *P = gen(4000, 11, 0), *Q = gen(3000, 12, 1), *R = gen(2500, 13, 0);
    kp_buf zp, yq, lr, t1, t2, t3, out;
    uint8_t orig[20000], target[20000], plainP[5000], plainQ[4000], plainR[3000];
    size_t on = 0, tn = 0, offP, offQ, offR;
    wb w;
    CHECK(zlib_level(P, 4000, 9, &zp) == KP_OK);
    CHECK(kp_yaz0_compress(Q, 3000, 0, &yq) == KP_OK);
    CHECK(kp_lh_compress(R, 2500, &lr) == KP_OK);
    memcpy(orig, "HEAD", 4); on = 4;
    offP = on; memcpy(orig + on, zp.data, zp.size); on += zp.size;
    memcpy(orig + on, "MID", 3); on += 3;
    offQ = on; memcpy(orig + on, yq.data, yq.size); on += yq.size;
    offR = on; memcpy(orig + on, lr.data, lr.size); on += lr.size;
    /* plain parts of the result */
    memcpy(plainP, P, 2000); memcpy(plainP + 2000, "KO", 2); memcpy(plainP + 2002, P + 2000, 2000);
    memcpy(plainQ, Q, 3000); plainQ[1500] ^= 0x55;
    memcpy(plainR, "ko", 2); memcpy(plainR + 2, R, 2500);
    CHECK(zlib_level(plainP, 4002, 6, &t1) == KP_OK);
    CHECK(kp_yaz0_compress(plainQ, 3000, 0x80, &t2) == KP_OK);
    CHECK(kp_lh_compress(plainR, 2502, &t3) == KP_OK);
    memcpy(target, "HEAD", 4); tn = 4;
    memcpy(target + tn, t1.data, t1.size); tn += t1.size;
    memcpy(target + tn, "MID", 3); tn += 3;
    memcpy(target + tn, t2.data, t2.size); tn += t2.size;
    memcpy(target + tn, t3.data, t3.size); tn += t3.size;

#define HEADER(nder) do { w.n = 0; put(&w, "KDF2", 4); vi(&w, (uint32_t)tn); vi(&w, 1); vi(&w, nder); } while (0)
#define DERIVED(kind, par, off, len, ps) do { u8(&w, kind); vi(&w, par); vi(&w, (uint32_t)(off)); vi(&w, (uint32_t)(len)); vi(&w, ps); } while (0)
#define COPY(s, o, l) do { u8(&w, 1); vi(&w, s); vi(&w, (uint32_t)(o)); vi(&w, (uint32_t)(l)); } while (0)
#define ADD(p, l) do { u8(&w, 2); vi(&w, (uint32_t)(l)); put(&w, p, l); } while (0)
#define GROUP(kind, arg, ps) do { u8(&w, 4); u8(&w, kind); vi(&w, arg); vi(&w, ps); } while (0)
#define BODY() do { \
        COPY(0, 0, 4); \
        GROUP(1, 6, 4002); COPY(1, 0, 2000); ADD("KO", 2); COPY(1, 2000, 2000); u8(&w, 0); \
        COPY(0, offP + zp.size, 3); \
        GROUP(2, 0x80, 3000); COPY(2, 0, 1500); ADD(plainQ + 1500, 1); COPY(2, 1501, 1499); u8(&w, 0); \
        GROUP(3, 0, 2502); ADD("ko", 2); COPY(3, 0, 2500); u8(&w, 0); \
    } while (0)

    HEADER(3);
    DERIVED(1, 0, offP, zp.size, 4000);
    DERIVED(2, 0, offQ, yq.size, 3000);
    DERIVED(3, 0, offR, lr.size, 2500);
    BODY();
    fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_OK && out.size == tn && memcmp(out.data, target, tn) == 0);
    kp_buf_free(&out);

    /* errors in the derived list */
    HEADER(3); DERIVED(1, 1, offP, zp.size, 4000); DERIVED(2, 0, offQ, yq.size, 3000); DERIVED(3, 0, offR, lr.size, 2500);
    BODY(); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* parent is not earlier */
    HEADER(3); DERIVED(1, 0, offP, zp.size, 4001); DERIVED(2, 0, offQ, yq.size, 3000); DERIVED(3, 0, offR, lr.size, 2500);
    BODY(); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* plain_size differs */
    HEADER(3); DERIVED(1, 0, offP, zp.size + 1, 4000); DERIVED(2, 0, offQ, yq.size, 3000); DERIVED(3, 0, offR, lr.size, 2500);
    BODY(); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* bytes after the zlib stream */
    HEADER(3); DERIVED(1, 0, offP, 0, 4000); DERIVED(2, 0, offQ, yq.size, 3000); DERIVED(3, 0, offR, lr.size, 2500);
    BODY(); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* length 0 */
    HEADER(3); DERIVED(4, 0, offP, zp.size, 4000); DERIVED(2, 0, offQ, yq.size, 3000); DERIVED(3, 0, offR, lr.size, 2500);
    BODY(); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* unknown kind */
    HEADER(3); DERIVED(1, 0, on, 1, 4000); DERIVED(2, 0, offQ, yq.size, 3000); DERIVED(3, 0, offR, lr.size, 2500);
    BODY(); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_RANGE);                      /* outside the parent */
    HEADER(2); DERIVED(1, 0, offP, zp.size, 4000); DERIVED(2, 0, offQ, yq.size, 3000);
    BODY(); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* COPY from a source that is not there */
    w.n = 0; put(&w, "KDF2", 4); vi(&w, (uint32_t)tn); vi(&w, 1); vi(&w, 4097);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* too many derived */

    /* errors in groups */
    HEADER(3); DERIVED(1, 0, offP, zp.size, 4000); DERIVED(2, 0, offQ, yq.size, 3000); DERIVED(3, 0, offR, lr.size, 2500);
    COPY(0, 0, 4); GROUP(1, 6, 4003); COPY(1, 0, 2000); ADD("KO", 2); COPY(1, 2000, 2000); u8(&w, 0);
    fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_RANGE);                      /* group not filled */
    HEADER(0); GROUP(1, 10, 3); ADD("abc", 3); u8(&w, 0); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* zlib level 10 */
    HEADER(0); GROUP(3, 1, 3); ADD("abc", 3); u8(&w, 0); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* LH arg must be 0 */
    HEADER(0); GROUP(5, 0, 3); ADD("abc", 3); u8(&w, 0); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* unknown group kind */
    HEADER(0); GROUP(1, 6, 0); u8(&w, 0); fin(&w, target, tn);
    CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);                     /* plain_size 0 */
    {
        uint8_t small[4] = {'A', 'B', 'C', 'D'};
        int d;
        tn = 4;                                                            /* group output larger than the target */
        HEADER(0); GROUP(1, 0, 100); u8(&w, 3); vi(&w, 100); u8(&w, 'x'); u8(&w, 0); fin(&w, small, 4);
        CHECK(apply1(&w, orig, on, &out) == KP_E_RANGE);
        /* 9 nested groups: refused (8 allowed) */
        HEADER(0);
        for (d = 0; d < 9; d++) GROUP(1, 0, 1000);
        u8(&w, 2); vi(&w, 1); u8(&w, 'x');
        fin(&w, small, 4);
        CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);
        /* GROUP in a KDF1 diff */
        w.n = 0; put(&w, "KDF1", 4); vi(&w, 4); vi(&w, 1); GROUP(1, 0, 4); ADD("ABCD", 4); u8(&w, 0); fin(&w, small, 4);
        CHECK(apply1(&w, orig, on, &out) == KP_E_FORMAT);
    }
    /* nested groups: zlib inside Yaz0 inside the target, built from a derived source of a derived source */
    {
        kp_buf inner, outer, src_inner, src_outer;
        uint8_t o2[30000], plain_outer[20000], t[30000];
        size_t o2n, pon, tn2, innerpos;
        CHECK(zlib_level(P, 4000, 9, &src_inner) == KP_OK);            /* original: yaz0( "AB" + zlib(P) + "CD" ) */
        memcpy(plain_outer, "AB", 2); memcpy(plain_outer + 2, src_inner.data, src_inner.size);
        memcpy(plain_outer + 2 + src_inner.size, "CD", 2);
        pon = 4 + src_inner.size;
        CHECK(kp_yaz0_compress(plain_outer, pon, 0, &src_outer) == KP_OK);
        memcpy(o2, src_outer.data, src_outer.size); o2n = src_outer.size;
        CHECK(zlib_level(plainP, 4002, 1, &inner) == KP_OK);            /* result: yaz0( "AB" + zlib(P') + "CD" ) */
        memcpy(plain_outer + 2, inner.data, inner.size); memcpy(plain_outer + 2 + inner.size, "CD", 2);
        innerpos = 2;
        CHECK(kp_yaz0_compress(plain_outer, 4 + inner.size, 0x2000, &outer) == KP_OK);
        memcpy(t, outer.data, outer.size); tn2 = outer.size;
        w.n = 0; put(&w, "KDF2", 4); vi(&w, (uint32_t)tn2); vi(&w, 1); vi(&w, 2);
        DERIVED(2, 0, 0, o2n, (uint32_t)pon);
        DERIVED(1, 1, 2, src_inner.size, 4000);
        GROUP(2, 0x2000, (uint32_t)(4 + inner.size));
        COPY(1, 0, innerpos);
        GROUP(1, 1, 4002); COPY(2, 0, 2000); ADD("KO", 2); COPY(2, 2000, 2000); u8(&w, 0);
        COPY(1, 2 + src_inner.size, 2);
        u8(&w, 0);
        fin(&w, t, tn2);
        CHECK(apply1(&w, o2, o2n, &out) == KP_OK && out.size == tn2 && memcmp(out.data, t, tn2) == 0);
        kp_buf_free(&out);
        w.d[w.n - 1] ^= 1;                                                 /* sha1 */
        CHECK(apply1(&w, o2, o2n, &out) == KP_E_HASH);
        kp_buf_free(&inner); kp_buf_free(&outer); kp_buf_free(&src_inner); kp_buf_free(&src_outer);
    }
    kp_buf_free(&zp); kp_buf_free(&yq); kp_buf_free(&lr); kp_buf_free(&t1); kp_buf_free(&t2); kp_buf_free(&t3);
    free(P); free(Q); free(R);
}

int main(void)
{
    test_golden();
    test_lh_errors();
    test_kdf2();
    printf("test_nested: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
