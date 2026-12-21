/* PC tests for core/kodiff.c. Every input is made here (random bytes); no Nintendo file is read.
 *   gcc -std=c11 -Wall -Wextra -Werror -I../core test_kodiff.c ../core/kodiff.c ../core/langcore.c   (also with -fsanitize=address,undefined) */
#include "kodiff.h"
#include "langcore.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; if (g_fail < 40) fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint32_t g_seed = 12345;
static uint32_t rnd(void) { g_seed = g_seed * 1103515245u + 12345u; return g_seed >> 8; }
static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

/* like ko_regions.py diff(): pieces of XOR bytes where a and b differ, gaps up to 32 joined */
static size_t make_patch(const uint8_t *a, const uint8_t *b, size_t n, uint8_t *p)
{
    size_t at = KD_HEAD_SIZE, i = 0;
    uint32_t count = 0;
    memcpy(p, "KOGP", 4); p[4] = 1; p[5] = a[0]; p[6] = a[1]; p[7] = a[2]; be32(p + 8, (uint32_t)n);
    lc_sha256(a, n, p + 12); lc_sha256(b, n, p + 44);
    while (i < n) {
        if (a[i] == b[i]) { i++; continue; }
        size_t s = i, last = i;
        while (i < n && i - last <= 32) { if (a[i] != b[i]) last = i; i++; }
        be32(p + at, (uint32_t)s); be32(p + at + 4, (uint32_t)(last + 1 - s)); at += 8;
        for (size_t j = s; j <= last; j++) p[at++] = a[j] ^ b[j];
        i = last + 1; count++;
    }
    be32(p + 76, count);
    return at;
}

static int all_zero(const uint8_t *p, size_t n) { for (size_t i = 0; i < n; i++) if (p[i]) return 0; return 1; }

/* A small valid patch made by hand: orig of n bytes, pieces given as (pos, len) with XOR byte 0x5A. Returns the patch size. */
static size_t hand_patch(const uint8_t *a, size_t n, const uint32_t (*pc)[2], int npc, uint8_t *p, uint8_t *b, uint8_t sa[32], uint8_t sb[32])
{
    size_t at = KD_HEAD_SIZE;
    memcpy(b, a, n);
    memcpy(p, "KOGP", 4); p[4] = 1; p[5] = a[0]; p[6] = a[1]; p[7] = a[2]; be32(p + 8, (uint32_t)n);
    for (int k = 0; k < npc; k++) {
        be32(p + at, pc[k][0]); be32(p + at + 4, pc[k][1]); at += 8;
        for (uint32_t j = 0; j < pc[k][1]; j++) { p[at++] = 0x5A; if (pc[k][0] + j < n) b[pc[k][0] + j] ^= 0x5A; }
    }
    be32(p + 76, (uint32_t)npc);
    lc_sha256(a, n, sa); lc_sha256(b, n, sb);
    memcpy(p + 12, sa, 32); memcpy(p + 44, sb, 32);
    return at;
}

/* Refusals must leave out[0..out_cap) all zero, also the early ones (head checks); overlapping buffers must touch nothing. */
static void test_clear_and_overlap(void)
{
    enum { n = 600, CAP = n + 64 };
    uint8_t a[n], b[n], p[4096], q[4096], sa[32], sb[32], sx[32], out[CAP], keep[4096];
    for (int i = 0; i < n; i++) a[i] = (uint8_t)rnd();
    const uint32_t pc[][2] = {{3, 4}, {100, 20}, {120, 1}, {599, 1}};   /* {100,20} and {120,1} touch: allowed */
    const size_t ps = hand_patch(a, n, pc, 4, p, b, sa, sb);
    memset(out, 0xAA, CAP);
    CHECK(kd_apply(p, ps, a, n, out, CAP, sa, sb) == KD_OK);
    CHECK(!memcmp(out, b, n));
    memset(sx, 0x5A, 32);
#define REFUSE(call, want) do { memset(out, 0xAA, CAP); CHECK((call) == (want)); CHECK(all_zero(out, CAP)); } while (0)
    REFUSE(kd_apply(NULL, ps, a, n, out, CAP, sa, sb), KD_ERR_SHORT);
    REFUSE(kd_apply(p, 79, a, n, out, CAP, sa, sb), KD_ERR_SHORT);
    memcpy(q, p, ps); q[3] = 'Q'; REFUSE(kd_apply(q, ps, a, n, out, CAP, sa, sb), KD_ERR_MAGIC);
    REFUSE(kd_apply(p, ps, NULL, n, out, CAP, sa, sb), KD_ERR_SIZE);
    memset(out, 0xAA, CAP); CHECK(kd_apply(p, ps, a, n, out, n - 1, sa, sb) == KD_ERR_SIZE);
    CHECK(all_zero(out, n - 1)); CHECK(out[n - 1] == 0xAA);   /* cleared up to out_cap, never past it */
    memcpy(q, p, ps); q[7] ^= 1; REFUSE(kd_apply(q, ps, a, n, out, CAP, sa, sb), KD_ERR_LANG);
    REFUSE(kd_apply(p, ps, a, n, out, CAP, sx, sb), KD_ERR_ORIGINAL);
    REFUSE(kd_apply(p, ps, a, n, out, CAP, NULL, sb), KD_ERR_ORIGINAL);
    REFUSE(kd_apply(p, ps, a, n, out, CAP, sa, sx), KD_ERR_RESULT_NAME);
    REFUSE(kd_apply(p, ps, a, n, out, CAP, sa, NULL), KD_ERR_RESULT_NAME);
    memcpy(q, p, ps); be32(q + 76, 0xFFFFFFFFu); REFUSE(kd_apply(q, ps, a, n, out, CAP, sa, sb), KD_ERR_PIECE);  /* huge count ends */
    memcpy(q, p, ps); REFUSE(kd_apply(q, ps + 1, a, n, out, CAP, sa, sb), KD_ERR_TRAILING);
    memcpy(q, p, ps); q[ps - 1] ^= 1; REFUSE(kd_apply(q, ps, a, n, out, CAP, sa, sb), KD_ERR_RESULT);
#undef REFUSE
    /* Pieces with the same XOR result but against the format: must still be refused (the result hash alone would pass them). */
    {
        const uint32_t swapped[][2] = {{100, 20}, {3, 4}};
        uint8_t b2[n];
        size_t qs = hand_patch(a, n, swapped, 2, q, b2, sa, sx);
        CHECK(kd_apply(q, qs, a, n, out, CAP, sa, sx) == KD_ERR_PIECE);
        const uint32_t twice[][2] = {{10, 8}, {12, 2}};       /* overlap */
        qs = hand_patch(a, n, twice, 2, q, b2, sa, sx);
        CHECK(kd_apply(q, qs, a, n, out, CAP, sa, sx) == KD_ERR_PIECE);
        const uint32_t empty[][2] = {{10, 8}, {30, 0}, {40, 1}};
        qs = hand_patch(a, n, empty, 3, q, b2, sa, sx);
        CHECK(kd_apply(q, qs, a, n, out, CAP, sa, sx) == KD_ERR_PIECE);
        const uint32_t past[][2] = {{590, 11}};
        qs = hand_patch(a, n, past, 1, q, b2, sa, sx);
        CHECK(kd_apply(q, qs, a, n, out, CAP, sa, sx) == KD_ERR_PIECE);
        const uint32_t last[][2] = {{590, 10}};               /* up to the last byte exactly: fine */
        qs = hand_patch(a, n, last, 1, q, b2, sa, sx);
        CHECK(kd_apply(q, qs, a, n, out, CAP, sa, sx) == KD_OK);
        CHECK(!memcmp(out, b2, n));
    }
    /* Overlapping buffers: KD_ERR_OVERLAP and not one byte of the inputs changed. */
    {
        uint8_t buf[2 * n + 4096];
        memcpy(buf, a, n);
        memcpy(keep, buf, n);
        CHECK(kd_apply(p, ps, buf, n, buf, n, sa, sb) == KD_ERR_OVERLAP);               /* in place */
        CHECK(!memcmp(buf, keep, n));
        CHECK(kd_apply(p, ps, buf, n, buf + n - 1, n, sa, sb) == KD_ERR_OVERLAP);       /* one shared byte */
        CHECK(!memcmp(buf, keep, n));
        CHECK(kd_apply(p, ps, buf + 1, n - 1, buf, 1, sa, sb) != KD_ERR_OVERLAP);        /* touching, not sharing */
        memcpy(buf, a, n);
        CHECK(kd_apply(p, ps, buf, n, buf + n, n, sa, sb) == KD_OK);                    /* right after: fine */
        CHECK(!memcmp(buf + n, b, n));
        memcpy(buf + n, p, ps);
        memcpy(keep, buf + n, ps);
        CHECK(kd_apply(buf + n, ps, a, n, buf, n + 1, sa, sb) == KD_ERR_OVERLAP);       /* out runs into the patch */
        CHECK(!memcmp(buf + n, keep, ps));
        CHECK(kd_apply(buf + n, ps, a, n, buf + n + ps - 1, n, sa, sb) == KD_ERR_OVERLAP);
        CHECK(!memcmp(buf + n, keep, ps));
    }
    CHECK(kd_apply(p, ps, a, n, NULL, CAP, sa, sb) == KD_ERR_SIZE);                     /* NULL out: no crash */
    CHECK(!strcmp(kd_err_name(KD_ERR_OVERLAP), "KD_ERR_OVERLAP"));
    CHECK(!strcmp(kd_err_name((kd_err)99), "KD_ERR_?"));
}

int main(void)
{
    enum { N = 200000 };
    uint8_t *a = malloc(N), *b = malloc(N), *out = malloc(N + 16), *p = malloc(3 * N), *q = malloc(3 * N), sa[32], sb[32], sx[32];
    for (int round = 0; round < 40; round++) {
        const size_t n = 1000 + rnd() % (N - 1000);
        for (size_t i = 0; i < n; i++) a[i] = (uint8_t)rnd();
        a[0] = (uint8_t)(rnd() % 13); a[1] = 0x17; a[2] = 0x02;
        memcpy(b, a, n);
        for (int k = 0, m = (int)(rnd() % 50); k < m; k++) { size_t at = 3 + rnd() % (n - 3), len = 1 + rnd() % 300; for (size_t j = at; j < at + len && j < n; j++) b[j] = (uint8_t)rnd(); }
        if (round == 0) memcpy(b, a, n);                       /* no piece at all */
        lc_sha256(a, n, sa); lc_sha256(b, n, sb);
        const size_t ps = make_patch(a, b, n, p);
        memset(out, 0xAA, n);
        CHECK(kd_apply(p, ps, a, n, out, n, sa, sb) == KD_OK);
        CHECK(!memcmp(out, b, n));
        /* every refusal */
        CHECK(kd_apply(p, KD_HEAD_SIZE - 1, a, n, out, n, sa, sb) == KD_ERR_SHORT);
        CHECK(kd_apply(p, ps, a, n - 1, out, n, sa, sb) == KD_ERR_SIZE);
        CHECK(kd_apply(p, ps, a, n, out, n - 1, sa, sb) == KD_ERR_SIZE);
        memset(sx, 0x5A, 32);
        CHECK(kd_apply(p, ps, a, n, out, n, sx, sb) == KD_ERR_ORIGINAL);
        CHECK(kd_apply(p, ps, a, n, out, n, sa, sx) == KD_ERR_RESULT_NAME);
        memcpy(q, p, ps); q[0] ^= 1; CHECK(kd_apply(q, ps, a, n, out, n, sa, sb) == KD_ERR_MAGIC);
        memcpy(q, p, ps); q[4] = 2; CHECK(kd_apply(q, ps, a, n, out, n, sa, sb) == KD_ERR_MAGIC);
        memcpy(q, p, ps); q[5] ^= 1; CHECK(kd_apply(q, ps, a, n, out, n, sa, sb) == KD_ERR_LANG);
        a[5] ^= 1;                                             /* the console's file is not the known one */
        CHECK(kd_apply(p, ps, a, n, out, n, sa, sb) == KD_ERR_ORIGINAL);
        a[5] ^= 1;
        memcpy(q, p, ps); q[ps] = 0; CHECK(kd_apply(q, ps + 1, a, n, out, n, sa, sb) == (ps > KD_HEAD_SIZE || round ? KD_ERR_TRAILING : KD_ERR_TRAILING));
        if (ps > KD_HEAD_SIZE) {
            memcpy(q, p, ps); CHECK(kd_apply(q, ps - 1, a, n, out, n, sa, sb) == KD_ERR_PIECE);
            memcpy(q, p, ps); be32(q + KD_HEAD_SIZE + 4, 0); CHECK(kd_apply(q, ps, a, n, out, n, sa, sb) != KD_OK);
            memcpy(q, p, ps); be32(q + KD_HEAD_SIZE, (uint32_t)n); CHECK(kd_apply(q, ps, a, n, out, n, sa, sb) == KD_ERR_PIECE);
            memcpy(q, p, ps); be32(q + KD_HEAD_SIZE, 0xFFFFFFF0u); CHECK(kd_apply(q, ps, a, n, out, n, sa, sb) == KD_ERR_PIECE);
            memcpy(q, p, ps); be32(q + KD_HEAD_SIZE + 4, 0xFFFFFFF0u); CHECK(kd_apply(q, ps, a, n, out, n, sa, sb) == KD_ERR_PIECE);
            memcpy(q, p, ps); q[ps - 1] ^= 0x40; CHECK(kd_apply(q, ps, a, n, out, n, sa, sb) == KD_ERR_RESULT);
            memcpy(q, p, ps); be32(q + 76, 0); CHECK(kd_apply(q, ps, a, n, out, n, sa, sb) == KD_ERR_TRAILING);
        }
        /* random damage anywhere: never KD_OK with another result, never out of bounds (ASan) */
        for (int k = 0; k < 300; k++) {
            memcpy(q, p, ps);
            size_t qs = ps;
            const int what = (int)(rnd() % 3);
            if (what == 0) q[rnd() % ps] ^= (uint8_t)(1 + rnd() % 255);
            else if (what == 1) qs = rnd() % (ps + 1);
            else { size_t at = KD_HEAD_SIZE + rnd() % 16; if (at + 4 <= ps) be32(q + at, rnd()); }
            const kd_err e = kd_apply(q, qs, a, n, out, n, sa, sb);
            if (e == KD_OK) CHECK(!memcmp(out, b, n));
        }
    }
    CHECK(kd_apply(NULL, 0, a, 10, out, 10, sa, sb) == KD_ERR_SHORT);
    CHECK(!strcmp(kd_err_name(KD_ERR_RESULT), "KD_ERR_RESULT"));
    test_clear_and_overlap();
    printf("%ld checks, %ld failed\n", g_checks, g_fail);
    free(a); free(b); free(out); free(p); free(q);
    return g_fail != 0;
}
