/* Mutation fuzzer for the kopatch engine. Plain C driver: seeded PRNG, valid inputs generated here,
 * then mutated. Synthetic data only. Meant to run under ASan+UBSan (make fuzz).
 *
 * usage: fuzz_engine [iterations-per-target] [seed] [target]
 *   targets: diff yaz0 zlib bfttf manifest package (default: all)
 *
 * Checks besides "no sanitizer report":
 *   diff      differential against a small reference interpreter written here (same accept/reject,
 *             same output); a failed apply never hands back a buffer
 *   yaz0      compress -> decompress round trip; mutated streams against a reference decoder
 *   zlib      wrap -> unwrap round trip (both modes); an accepted mutated stream re-inflates to the
 *             same bytes with zlib's own uncompress() and honours the szlib size field
 *   bfttf     encrypt -> decrypt round trip; accepted input satisfies the size rule
 *   manifest  accepted manifests are well formed (safe paths, >=1 variant, no duplicate paths or
 *             orig-sha1 within a file)
 *   package   mutated manifest.txt / .kdf applied to a temp mlc tree: every file is afterwards either
 *             byte-identical to its original or unpacks to exactly the expected result, the backup is
 *             absent or exact, no .kptmp/.kpold is left, and restore brings the original back.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>
#include "kopatch.h"
#include "../src/kp_internal.h"

static uint64_t g_seed;
static unsigned long g_iters_total;

static uint32_t rnd(void)
{
    /* xorshift64* */
    g_seed ^= g_seed >> 12; g_seed ^= g_seed << 25; g_seed ^= g_seed >> 27;
    return (uint32_t)((g_seed * 2685821657736338717ull) >> 32);
}
static uint32_t below(uint32_t n) { return n ? rnd() % n : 0; }

static void die(const char *what, unsigned long it)
{
    fprintf(stderr, "FUZZ FAILURE: %s (iteration %lu)\n", what, it);
    abort();
}

static void bset(kp_buf *b, const void *d, size_t n)
{
    kp_buf_init(b);
    if (kp_buf_append(b, d, n) != KP_OK) abort();
}

/* data of a few shapes: random, text-like, runs, repeated blocks */
static void gen_data(kp_buf *b, size_t n)
{
    size_t i;
    uint32_t shape = below(4);
    kp_buf_init(b);
    if (kp_buf_reserve(b, n + 1) != KP_OK) abort();
    for (i = 0; i < n; i++) {
        uint8_t v;
        switch (shape) {
        case 0: v = (uint8_t)rnd(); break;
        case 1: v = (uint8_t)("etaoin shrdlu{p}[c:1]\n"[below(22)]); break;
        case 2: v = (i && below(8)) ? b->data[i - 1] : (uint8_t)below(4); break;
        default: v = (i >= 37 && below(16)) ? b->data[i - 1 - below(36)] : (uint8_t)rnd(); break;
        }
        b->data[i] = v;
    }
    b->size = n;
}

static size_t rand_size(size_t max)
{
    switch (below(4)) {
    case 0: return below(16);
    case 1: return below(300);
    case 2: return below(5000);
    default: return below((uint32_t)max + 1);
    }
}

/* in-place mutations of a byte buffer (may grow or shrink it) */
static void mutate(kp_buf *b, unsigned rounds)
{
    static const uint8_t interesting[] = { 0x00, 0x01, 0x02, 0x03, 0x7F, 0x80, 0x81, 0xFF, 0x0F, 0x10, 0x12, 0x11 };
    unsigned r;
    for (r = 0; r < rounds; r++) {
        size_t n = b->size, at = n ? below((uint32_t)n) : 0;
        switch (below(8)) {
        case 0: if (n) b->data[at] ^= (uint8_t)(1u << below(8)); break;
        case 1: if (n) b->data[at] = interesting[below(sizeof interesting)]; break;
        case 2: if (n) b->data[at] = (uint8_t)rnd(); break;
        case 3: { /* insert 1..8 bytes */
            size_t k = 1 + below(8), i;
            uint8_t ins[8];
            for (i = 0; i < k; i++) ins[i] = below(2) ? interesting[below(sizeof interesting)] : (uint8_t)rnd();
            if (kp_buf_reserve(b, n + k) != KP_OK) abort();
            memmove(b->data + at + k, b->data + at, n - at);
            memcpy(b->data + at, ins, k);
            b->size += k;
            break;
        }
        case 4: if (n) { size_t k = 1 + below((uint32_t)(n - at < 16 ? n - at : 16)); memmove(b->data + at, b->data + at + k, n - at - k); b->size -= k; } break;
        case 5: if (n) b->size = below((uint32_t)n); break; /* truncate */
        case 6: if (n > 1) { /* copy a chunk over another place */
            size_t from = below((uint32_t)n), k = 1 + below(32);
            if (k > n - from) k = n - from;
            if (k > n - at) k = n - at;
            memmove(b->data + at, b->data + from, k);
        }
            break;
        default: if (n >= 4) { size_t a = below((uint32_t)(n - 3)); uint32_t v = rnd(); if (below(2)) v &= 0xFF; kp_wr32be(b->data + a, v); } break;
        }
    }
}

/* ---------------------------------------------------------------- diff */

static void put_varint(kp_buf *b, uint32_t v)
{
    do {
        uint8_t byte = (uint8_t)(v & 0x7F);
        v >>= 7;
        if (v) byte |= 0x80;
        if (kp_buf_append_byte(b, byte) != KP_OK) abort();
    } while (v);
}

/* reference .kdf interpreter: independent of src/diff.c. Returns 1 and fills *out on success. */
static int ref_varint(const uint8_t *d, size_t n, size_t *pos, uint64_t *v)
{
    int i;
    *v = 0;
    for (i = 0; i < 5; i++) {
        if (*pos >= n) return 0;
        *v |= (uint64_t)(d[*pos] & 0x7F) << (7 * i);
        if (!(d[(*pos)++] & 0x80)) return *v <= 0xFFFFFFFFull;
    }
    return 0;
}

/* check_sha 0: ignore the trailing sha1 (used to re-seal a mutated body); *sha_at gets its offset */
static int ref_apply(const uint8_t *d, size_t n, const uint8_t *const *src, const size_t *slen, size_t ns, kp_buf *out,
                     int check_sha, size_t *sha_at)
{
    size_t pos = 4;
    uint64_t target, nsrc, a, b, c;
    uint8_t sha[20];
    kp_buf_init(out);
    if (n < 4 || memcmp(d, "KDF1", 4)) return 0;
    if (!ref_varint(d, n, &pos, &target) || !ref_varint(d, n, &pos, &nsrc)) return 0;
    if (nsrc != ns || ns == 0 || target > KP_MAX_SIZE) return 0;
    for (;;) {
        if (pos >= n) goto bad;
        switch (d[pos++]) {
        case 0:
            if (out->size != target || n - pos != 20) goto bad;
            if (sha_at) *sha_at = pos;
            if (check_sha) {
                kp_sha1(out->data, out->size, sha);
                if (memcmp(sha, d + pos, 20)) goto bad;
            }
            return 1;
        case 1:
            if (!ref_varint(d, n, &pos, &a) || !ref_varint(d, n, &pos, &b) || !ref_varint(d, n, &pos, &c)) goto bad;
            if (a >= nsrc || c == 0 || b + c > slen[a] || out->size + c > target) goto bad;
            if (kp_buf_append(out, src[a] + b, (size_t)c) != KP_OK) abort();
            break;
        case 2:
            if (!ref_varint(d, n, &pos, &a) || a == 0 || a > n - pos || out->size + a > target) goto bad;
            if (kp_buf_append(out, d + pos, (size_t)a) != KP_OK) abort();
            pos += (size_t)a;
            break;
        case 3:
            if (!ref_varint(d, n, &pos, &a) || a == 0 || pos >= n || out->size + a > target) goto bad;
            for (b = 0; b < a; b++) if (kp_buf_append_byte(out, d[pos]) != KP_OK) abort();
            pos++;
            break;
        default: goto bad;
        }
    }
bad:
    kp_buf_free(out);
    return 0;
}

/* a valid random diff over the given sources; *result receives what it produces */
static void gen_diff(const uint8_t *const *src, const size_t *slen, size_t ns, kp_buf *diff, kp_buf *result)
{
    kp_buf ops;
    uint8_t sha[20];
    unsigned nops = below(12), i;
    kp_buf_init(&ops); kp_buf_init(result);
    for (i = 0; i < nops; i++) {
        uint32_t kind = below(3);
        if (kind == 0) {
            uint32_t s = below((uint32_t)ns), off, len;
            if (!slen[s]) continue;
            off = below((uint32_t)slen[s]);
            len = 1 + below((uint32_t)(slen[s] - off));
            kp_buf_append_byte(&ops, 1); put_varint(&ops, s); put_varint(&ops, off); put_varint(&ops, len);
            kp_buf_append(result, src[s] + off, len);
        } else if (kind == 1) {
            uint32_t len = 1 + below(64), j;
            kp_buf_append_byte(&ops, 2); put_varint(&ops, len);
            for (j = 0; j < len; j++) { uint8_t v = (uint8_t)rnd(); kp_buf_append_byte(&ops, v); kp_buf_append_byte(result, v); }
        } else {
            uint32_t len = 1 + below(200), j;
            uint8_t v = (uint8_t)rnd();
            kp_buf_append_byte(&ops, 3); put_varint(&ops, len); kp_buf_append_byte(&ops, v);
            for (j = 0; j < len; j++) kp_buf_append_byte(result, v);
        }
    }
    kp_buf_init(diff);
    kp_buf_append(diff, "KDF1", 4);
    put_varint(diff, (uint32_t)result->size);
    put_varint(diff, (uint32_t)ns);
    if (ops.size) kp_buf_append(diff, ops.data, ops.size);
    kp_buf_append_byte(diff, 0);
    kp_sha1(result->data, result->size, sha);
    kp_buf_append(diff, sha, 20);
    kp_buf_free(&ops);
}

static void fuzz_diff(unsigned long iters)
{
    unsigned long it;
    for (it = 0; it < iters; it++) {
        kp_buf s[3], diff, want, got, ref;
        const uint8_t *src[3];
        size_t slen[3], ns = 1 + below(3), i;
        int rc, ok;
        for (i = 0; i < ns; i++) { gen_data(&s[i], rand_size(3000)); src[i] = s[i].data; slen[i] = s[i].size; }
        gen_diff(src, slen, ns, &diff, &want);
        rc = kp_diff_apply(diff.data, diff.size, src, slen, ns, &got);
        if (rc != KP_OK || got.size != want.size || (got.size && memcmp(got.data, want.data, got.size))) die("valid diff rejected or wrong", it);
        kp_buf_free(&got);
        if (below(4) == 0) { /* wrong source count must be refused (sources beyond ns are never read) */
            size_t wrong = (ns > 1 && below(2)) ? ns - 1 : ns + 1;
            const uint8_t *src4[4] = { src[0], ns > 1 ? src[1] : src[0], ns > 2 ? src[2] : src[0], src[0] };
            size_t len4[4] = { slen[0], ns > 1 ? slen[1] : slen[0], ns > 2 ? slen[2] : slen[0], slen[0] };
            if (kp_diff_apply(diff.data, diff.size, src4, len4, wrong, &got) == KP_OK) die("source count mismatch accepted", it);
            if (got.data || got.size) die("failed apply returned a buffer", it);
        }
        mutate(&diff, 1 + below(4));
        if (below(2)) { /* re-seal: fix the trailing sha1 so that the mutated body itself is judged */
            size_t at = 0;
            if (ref_apply(diff.data, diff.size, src, slen, ns, &ref, 0, &at)) kp_sha1(ref.data, ref.size, diff.data + at);
            kp_buf_free(&ref);
        }
        rc = kp_diff_apply(diff.data, diff.size, src, slen, ns, &got);
        ok = ref_apply(diff.data, diff.size, src, slen, ns, &ref, 1, NULL);
        if (rc != KP_OK && (got.data || got.size)) die("failed apply returned a buffer", it);
        if ((rc == KP_OK) != ok) die(ok ? "engine rejected a diff the reference accepts" : "engine accepted a diff the reference rejects", it);
        if (ok && (got.size != ref.size || (got.size && memcmp(got.data, ref.data, got.size)))) die("engine output differs from reference", it);
        kp_buf_free(&got); kp_buf_free(&ref);
        kp_buf_free(&diff); kp_buf_free(&want);
        for (i = 0; i < ns; i++) kp_buf_free(&s[i]);
    }
    g_iters_total += iters;
}

/* ---------------------------------------------------------------- yaz0 */

/* reference decoder (independent of src/yaz0.c): same documented rules (clip an overlong last match,
 * ignore bytes after the stream) */
static int ref_yaz0(const uint8_t *in, size_t n, kp_buf *out)
{
    size_t size, ip = 16;
    kp_buf_init(out);
    if (n < 16 || memcmp(in, "Yaz0", 4)) return 0;
    size = kp_rd32be(in + 4);
    if (size > KP_MAX_SIZE) return 0;
    while (out->size < size) {
        int bit;
        uint8_t fl;
        if (ip >= n) goto bad;
        fl = in[ip++];
        for (bit = 7; bit >= 0 && out->size < size; bit--) {
            if ((fl >> bit) & 1) {
                if (ip >= n) goto bad;
                kp_buf_append_byte(out, in[ip++]);
            } else {
                size_t len, dist, k;
                if (ip + 2 > n) goto bad;
                dist = (((size_t)in[ip] & 15) << 8 | in[ip + 1]) + 1;
                len = in[ip] >> 4;
                ip += 2;
                if (len == 0) { if (ip >= n) goto bad; len = (size_t)in[ip++] + 0x12; }
                else len += 2;
                if (dist > out->size) goto bad;
                for (k = 0; k < len && out->size < size; k++) kp_buf_append_byte(out, out->data[out->size - dist]);
            }
        }
    }
    return 1;
bad:
    kp_buf_free(out);
    return 0;
}

static void fuzz_yaz0(unsigned long iters)
{
    unsigned long it;
    for (it = 0; it < iters; it++) {
        kp_buf in, c, d, r;
        uint32_t align = below(2) ? 0 : (uint32_t)rnd();
        int rc, ok;
        gen_data(&in, rand_size(20000));
        if (kp_yaz0_compress(in.data, in.size, align, &c) != KP_OK) die("yaz0 compress failed", it);
        if (c.size > 16 + in.size + in.size / 8 + 2) die("yaz0 output larger than its bound", it);
        if (kp_rd32be(c.data + 8) != align || kp_rd32be(c.data + 4) != in.size) die("yaz0 header", it);
        if (kp_yaz0_decompress(c.data, c.size, &d) != KP_OK || d.size != in.size || (d.size && memcmp(d.data, in.data, d.size)))
            die("yaz0 round trip", it);
        kp_buf_free(&d);
        if (!ref_yaz0(c.data, c.size, &r) || r.size != in.size || (r.size && memcmp(r.data, in.data, r.size)))
            die("yaz0 stream not decodable by the reference", it);
        kp_buf_free(&r);
        mutate(&c, 1 + below(4));
        if (c.size >= 8 && below(3) == 0) kp_wr32be(c.data + 4, below(2) ? (uint32_t)rnd() : (uint32_t)below(70000));
        rc = kp_yaz0_decompress(c.data, c.size, &d);
        ok = ref_yaz0(c.data, c.size, &r);
        if (rc != KP_OK && (d.data || d.size)) die("failed yaz0 returned a buffer", it);
        if ((rc == KP_OK) != ok) die("yaz0 accept/reject differs from reference", it);
        if (ok && (d.size != r.size || (d.size && memcmp(d.data, r.data, d.size)))) die("yaz0 output differs from reference", it);
        kp_buf_free(&d); kp_buf_free(&r); kp_buf_free(&c); kp_buf_free(&in);
    }
    g_iters_total += iters;
}

/* ---------------------------------------------------------------- zlib / szlib */

static void fuzz_zlib(unsigned long iters)
{
    unsigned long it;
    for (it = 0; it < iters; it++) {
        kp_buf in, w, u;
        int with_size = (int)below(2), level = (int)below(10), rc;
        gen_data(&in, rand_size(20000));
        if (kp_zlib_wrap(in.data, in.size, with_size, level, &w) != KP_OK) die("zlib wrap failed", it);
        if (kp_zlib_unwrap(w.data, w.size, with_size, &u) != KP_OK || u.size != in.size || (u.size && memcmp(u.data, in.data, u.size)))
            die("zlib round trip", it);
        kp_buf_free(&u);
        mutate(&w, 1 + below(3));
        if (with_size && w.size >= 4 && below(3) == 0) kp_wr32be(w.data, below(2) ? (uint32_t)rnd() : (uint32_t)below(30000));
        rc = kp_zlib_unwrap(w.data, w.size, with_size, &u);
        if (rc != KP_OK && (u.data || u.size)) die("failed zlib unwrap returned a buffer", it);
        if (rc == KP_OK) {
            const uint8_t *zs = w.data + (with_size ? 4 : 0);
            size_t zn = w.size - (with_size ? 4 : 0);
            uLongf dn = (uLongf)u.size + 1;
            uint8_t *chk = (uint8_t *)malloc(dn);
            uLong srcn = (uLong)zn;
            if (!chk) abort();
            if (with_size && kp_rd32be(w.data) != u.size) die("szlib size field not honoured", it);
            if (uncompress2(chk, &dn, zs, &srcn) != Z_OK || dn != u.size || (dn && memcmp(chk, u.data, dn)))
                die("accepted zlib stream does not re-inflate identically", it);
            if (srcn != zn) die("zlib unwrap accepted trailing bytes", it);
            free(chk);
        }
        kp_buf_free(&u);
        /* the other mode on the same bytes must not crash either */
        rc = kp_zlib_unwrap(w.data, w.size, !with_size, &u);
        if (rc != KP_OK && (u.data || u.size)) die("failed zlib unwrap returned a buffer", it);
        kp_buf_free(&u); kp_buf_free(&w); kp_buf_free(&in);
    }
    g_iters_total += iters;
}

/* ---------------------------------------------------------------- bfttf */

static void fuzz_bfttf(unsigned long iters)
{
    unsigned long it;
    for (it = 0; it < iters; it++) {
        kp_buf in, e, d;
        uint32_t key = rnd(), magic = rnd(), m2 = 0;
        int rc;
        gen_data(&in, rand_size(5000));
        if (kp_bfttf_encrypt(in.data, in.size, key, magic, &e) != KP_OK) die("bfttf encrypt failed", it);
        if (kp_bfttf_decrypt(e.data, e.size, key, &m2, &d) != KP_OK || m2 != magic || d.size != in.size ||
            (d.size && memcmp(d.data, in.data, d.size)))
            die("bfttf round trip", it);
        kp_buf_free(&d);
        if (in.size && kp_bfttf_decrypt(e.data, e.size, key ^ 0x01000000u, &m2, &d) == KP_OK)
            die("bfttf accepted a wrong key whose size word differs", it);
        kp_buf_free(&d);
        mutate(&e, 1 + below(3));
        rc = kp_bfttf_decrypt(e.data, e.size, key, &m2, &d);
        if (rc != KP_OK && (d.data || d.size)) die("failed bfttf returned a buffer", it);
        if (rc == KP_OK && (e.size < 8 || d.size != e.size - 8 || (kp_rd32be(e.data + 4) ^ key) != d.size)) die("bfttf accepted a bad size", it);
        kp_buf_free(&d); kp_buf_free(&e); kp_buf_free(&in);
    }
    g_iters_total += iters;
}

/* ---------------------------------------------------------------- manifest */

static void hex40(const uint8_t d[20], char out[41]) { kp_sha1_hex(d, out); }

static void rand_sha(char out[41])
{
    uint8_t d[20];
    int i;
    for (i = 0; i < 20; i++) d[i] = (uint8_t)rnd();
    hex40(d, out);
}

static const char *const words[] = {
    "KOPATCH", "1", "2", "package", "version", "prev-version", "created", "file", "variant", "end", "orig-sha1",
    "orig-size", "wrap", "none", "yaz0", "zlib", "szlib", "bfttf", "unpacked-orig-sha1", "result-sha1",
    "result-size", "packed-sha1", "diff", "diff-sha1", "ref", "prev-result-sha1", "#", "..", ".", "/", "a/../b",
    "sys/title/00050010/10047000/content/x.szs", "diffs/0001.kdf", "4294967295", "4294967296",
    "18446744073709551615", "18446744073709551616", "0", "9", "10", "0001ffff", "zzzzzzzz", "\t", "\r", "C:/x", "a\\b"
};

static void gen_manifest(kp_buf *t)
{
    char line[512], h[5][41];
    unsigned nf = 1 + below(4), f, v, k;
    kp_buf_init(t);
#define EMIT(...) do { snprintf(line, sizeof line, __VA_ARGS__); kp_buf_append(t, line, strlen(line)); } while (0)
    if (below(8) == 0) kp_buf_append(t, "\xEF\xBB\xBF", 3);
    EMIT("# comment\nKOPATCH 1\npackage p\nversion 1.%u\n", below(10));
    if (below(2)) EMIT("prev-version 0.9\ncreated 2026-01-01\nfuture-key a b c d e f g h i j\n");
    for (f = 0; f < nf; f++) {
        unsigned nv = 1 + below(3);
        EMIT("file sys/title/0005001%u/1004%04x/content/f%u.bin\n", below(10), below(0x10000), f);
        for (v = 0; v < nv; v++) {
            static const char *const wraps[] = { "none", "yaz0 128", "zlib 6", "szlib 9", "bfttf 00010000" };
            for (k = 0; k < 5; k++) rand_sha(h[k]);
            EMIT("variant\norig-sha1 %s\norig-size %u\nwrap %s\nunpacked-orig-sha1 %s\nresult-sha1 %s\nresult-size %u\n",
                 h[0], rnd(), wraps[below(5)], h[1], h[2], below(100000));
            if (below(2)) EMIT("packed-sha1 %s   # informational\n", h[3]);
            EMIT("diff diffs/%04u.kdf\ndiff-sha1 %s\r\n", f * 4 + v, h[4]);
            for (k = below(3); k > 0; k--) { rand_sha(h[0]); EMIT("ref sys/title/0005001b/10042400/content/r%u.ttf %s\n", k, h[0]); }
            for (k = below(3); k > 0; k--) { rand_sha(h[0]); EMIT("prev-result-sha1 %s\n", h[0]); }
            EMIT("unknown-variant-key 1\nend\n\n");
        }
    }
#undef EMIT
}

/* line/token level edits keep more of the structure than byte flips */
static void mutate_text(kp_buf *t)
{
    size_t starts[512], n = 0, i;
    unsigned r, rounds = 1 + below(3);
    for (r = 0; r < rounds; r++) {
        n = 0;
        if (t->size) starts[n++] = 0;
        for (i = 0; i + 1 < t->size && n < 512; i++) if (t->data[i] == '\n') starts[n++] = i + 1;
        switch (below(6)) {
        case 0: mutate(t, 1 + below(3)); break;
        case 1: if (n) { /* delete a line */
            size_t a = starts[below((uint32_t)n)], b = a;
            while (b < t->size && t->data[b] != '\n') b++;
            if (b < t->size) b++;
            memmove(t->data + a, t->data + b, t->size - b); t->size -= b - a;
        }
            break;
        case 2: if (n) { /* duplicate a line somewhere */
            size_t a = starts[below((uint32_t)n)], b = a, at = starts[below((uint32_t)n)], k;
            kp_buf ln;
            while (b < t->size && t->data[b] != '\n') b++;
            bset(&ln, t->data + a, b - a);
            kp_buf_append_byte(&ln, '\n');
            k = ln.size;
            kp_buf_reserve(t, t->size + k);
            memmove(t->data + at + k, t->data + at, t->size - at);
            memcpy(t->data + at, ln.data, k);
            t->size += k;
            kp_buf_free(&ln);
        }
            break;
        default: if (t->size) { /* replace a token with a dictionary word */
            size_t a = below((uint32_t)t->size), b;
            const char *w = words[below(sizeof words / sizeof words[0])];
            size_t wl = strlen(w);
            while (a > 0 && t->data[a - 1] != ' ' && t->data[a - 1] != '\n') a--;
            b = a;
            while (b < t->size && t->data[b] != ' ' && t->data[b] != '\n') b++;
            kp_buf_reserve(t, t->size + wl);
            memmove(t->data + a + wl, t->data + b, t->size - b);
            memcpy(t->data + a, w, wl);
            t->size = t->size - (b - a) + wl;
        }
            break;
        }
    }
}

static void check_manifest(const kp_manifest *m, unsigned long it)
{
    size_t i, j, k;
    if (!m->package || !m->version || !m->created || m->file_count == 0) die("manifest: missing parts accepted", it);
    for (i = 0; i < m->file_count; i++) {
        const kp_file *f = &m->files[i];
        if (!kp_path_is_safe(f->path) || f->variant_count == 0) die("manifest: bad file accepted", it);
        for (j = 0; j < i; j++) if (!strcmp(m->files[j].path, f->path)) die("manifest: duplicate path accepted", it);
        for (j = 0; j < f->variant_count; j++) {
            const kp_variant *v = &f->variants[j];
            if (!v->diff || !kp_path_is_safe(v->diff)) die("manifest: bad diff path accepted", it);
            if ((v->wrap == KP_WRAP_ZLIB || v->wrap == KP_WRAP_SZLIB) && v->wrap_arg > 9) die("manifest: zlib level > 9", it);
            if (v->result_size > 0xFFFFFFFFu) die("manifest: result-size > u32", it);
            for (k = 0; k < v->ref_count; k++) if (!v->refs[k].path || !kp_path_is_safe(v->refs[k].path)) die("manifest: bad ref accepted", it);
            for (k = 0; k < j; k++) if (!memcmp(f->variants[k].orig_sha1, v->orig_sha1, 20)) die("manifest: shared orig-sha1 accepted", it);
        }
    }
}

static void fuzz_manifest(unsigned long iters)
{
    unsigned long it;
    char err[64];
    for (it = 0; it < iters; it++) {
        kp_buf t;
        kp_manifest *m = NULL;
        int rc;
        gen_manifest(&t);
        rc = kp_manifest_parse((const char *)t.data, t.size, &m, err, sizeof err);
        if (rc != KP_OK) { fprintf(stderr, "%s\n%.*s\n", err, (int)t.size, (const char *)t.data); die("generated manifest rejected", it); }
        check_manifest(m, it);
        kp_manifest_free(m); m = NULL;
        mutate_text(&t);
        /* the parser takes a length, not a C string: give it an exact-size heap copy so ASan sees overreads */
        {
            char *exact = (char *)malloc(t.size ? t.size : 1);
            if (!exact) abort();
            if (t.size) memcpy(exact, t.data, t.size);
            rc = kp_manifest_parse(exact, t.size, &m, below(8) ? err : NULL, below(8) ? sizeof err : 0);
            free(exact);
        }
        if (rc != KP_OK && m) die("failed parse returned a manifest", it);
        if (rc == KP_OK) { check_manifest(m, it); kp_manifest_free(m); }
        kp_buf_free(&t);
    }
    g_iters_total += iters;
}

/* ---------------------------------------------------------------- whole package */

#define NPF 5
static const char *const pkg_paths[NPF] = {
    "sys/title/00050010/10047000/content/Common/Message/AllMessage.szs",
    "sys/title/0005001b/10042400/content/CafeStd.ttf",
    "sys/title/00050010/10040000/content/data.zlib",
    "sys/title/00050010/10040000/content/data.szlib",
    "sys/title/0005001b/10042400/content/font.bfttf",
};
static const char *const ref_path = "sys/title/0005001b/10042400/content/CafeKr.ttf";
static const kp_wrap_kind pkg_wraps[NPF] = { KP_WRAP_YAZ0, KP_WRAP_NONE, KP_WRAP_ZLIB, KP_WRAP_SZLIB, KP_WRAP_BFTTF };
static const uint32_t pkg_args[NPF] = { 0x80, 0, 6, 9, 0x00010000u };
static const uint32_t FKEY = 0x1BADB002u;

typedef struct {
    kp_buf unpacked, raw, result, diff;
    int has_ref;
} pvar;

typedef struct {
    char root[128], mlc[160], pkg[160], bak[160], log[160];
    pvar v[NPF][2];          /* [file][variant]; variant 1 is another region's original (not on disk) */
    kp_buf ref;
} pkgenv;

static char *jp(const char *root, const char *rel, const char *suffix)
{
    static char bufs[8][512];
    static int k;
    char *b = bufs[k++ & 7];
    snprintf(b, 512, "%s/%s%s", root, rel, suffix ? suffix : "");
    return b;
}

static void putf(const char *path, const uint8_t *d, size_t n)
{
    if (kp_mkdirs_for(path) != KP_OK || kp_write_file(path, d, n) != KP_OK) { fprintf(stderr, "write %s\n", path); exit(2); }
}

static void wrap_with(kp_wrap_kind w, uint32_t arg, const kp_buf *in, kp_buf *out)
{
    int rc = KP_E_ARG;
    switch (w) {
    case KP_WRAP_NONE: bset(out, in->data, in->size); rc = KP_OK; break;
    case KP_WRAP_YAZ0: rc = kp_yaz0_compress(in->data, in->size, arg, out); break;
    case KP_WRAP_ZLIB: rc = kp_zlib_wrap(in->data, in->size, 0, (int)arg, out); break;
    case KP_WRAP_SZLIB: rc = kp_zlib_wrap(in->data, in->size, 1, (int)arg, out); break;
    case KP_WRAP_BFTTF: rc = kp_bfttf_encrypt(in->data, in->size, FKEY, arg, out); break;
    }
    if (rc != KP_OK) abort();
}

static int unwrap_with(kp_wrap_kind w, const kp_buf *in, kp_buf *out)
{
    uint32_t magic;
    switch (w) {
    case KP_WRAP_NONE: bset(out, in->data, in->size); return KP_OK;
    case KP_WRAP_YAZ0: return kp_yaz0_decompress(in->data, in->size, out);
    case KP_WRAP_ZLIB: return kp_zlib_unwrap(in->data, in->size, 0, out);
    case KP_WRAP_SZLIB: return kp_zlib_unwrap(in->data, in->size, 1, out);
    default: return kp_bfttf_decrypt(in->data, in->size, FKEY, &magic, out);
    }
}

static void pkgenv_init(pkgenv *E)
{
    int f, j;
    const char *base = access("/dev/shm", W_OK) == 0 ? "/dev/shm" : "/tmp";
    char key[16];
    snprintf(E->root, sizeof E->root, "%s/kpfuzz.XXXXXX", base);
    if (!mkdtemp(E->root)) { perror("mkdtemp"); exit(2); }
    snprintf(E->mlc, sizeof E->mlc, "%s/mlc01", E->root);
    snprintf(E->pkg, sizeof E->pkg, "%s/pkg", E->root);
    snprintf(E->bak, sizeof E->bak, "%s/backup", E->root);
    snprintf(E->log, sizeof E->log, "%s/log.txt", E->root);
    gen_data(&E->ref, 3000 + below(3000));
    for (f = 0; f < NPF; f++) {
        for (j = 0; j < 2; j++) {
            pvar *v = &E->v[f][j];
            const uint8_t *src[2];
            size_t len[2];
            gen_data(&v->unpacked, 500 + below(8000));
            wrap_with(pkg_wraps[f], pkg_args[f], &v->unpacked, &v->raw);
            v->has_ref = f == 1;
            src[0] = v->unpacked.data; len[0] = v->unpacked.size;
            src[1] = E->ref.data; len[1] = E->ref.size;
            do {
                kp_buf_free(&v->diff); kp_buf_free(&v->result);
                gen_diff(src, len, v->has_ref ? 2 : 1, &v->diff, &v->result);
            } while (v->result.size == v->unpacked.size && !memcmp(v->result.data, v->unpacked.data, v->result.size));
        }
    }
    snprintf(key, sizeof key, "%08x\n", (unsigned)FKEY);
    putf(jp(E->pkg, "bfttf_key.txt", NULL), (const uint8_t *)key, strlen(key));
}

/* manifest text; per variant the caller may override diff-sha1 / result-sha1 / result-size */
typedef struct { int set; uint8_t diff_sha[20], result_sha[20]; uint32_t result_size; } over;

static void write_manifest(const pkgenv *E, over ov[NPF][2], kp_buf *t)
{
    char line[600], h[4][41];
    int f, j;
    kp_buf_init(t);
#define EMIT(...) do { snprintf(line, sizeof line, __VA_ARGS__); kp_buf_append(t, line, strlen(line)); } while (0)
    EMIT("KOPATCH 1\npackage fuzz\nversion 1.0\n");
    for (f = 0; f < NPF; f++) {
        EMIT("file %s\n", pkg_paths[f]);
        for (j = 0; j < 2; j++) {
            const pvar *v = &E->v[f][j];
            uint8_t d[20];
            static const char *const wn[] = { "none", "yaz0", "zlib", "szlib", "bfttf" };
            char arg[16] = "";
            uint32_t rsize = (uint32_t)v->result.size;
            kp_sha1(v->raw.data, v->raw.size, d); hex40(d, h[0]);
            kp_sha1(v->unpacked.data, v->unpacked.size, d); hex40(d, h[1]);
            kp_sha1(v->result.data, v->result.size, d); hex40(d, h[2]);
            kp_sha1(v->diff.data, v->diff.size, d); hex40(d, h[3]);
            if (ov[f][j].set) { hex40(ov[f][j].diff_sha, h[3]); if (ov[f][j].set > 1) { hex40(ov[f][j].result_sha, h[2]); rsize = ov[f][j].result_size; } }
            if (pkg_wraps[f] == KP_WRAP_BFTTF) snprintf(arg, sizeof arg, " %08x", (unsigned)pkg_args[f]);
            else if (pkg_wraps[f] != KP_WRAP_NONE) snprintf(arg, sizeof arg, " %u", (unsigned)pkg_args[f]);
            EMIT("variant\norig-sha1 %s\norig-size %u\nwrap %s%s\nunpacked-orig-sha1 %s\nresult-sha1 %s\nresult-size %u\n"
                 "diff diffs/%d_%d.kdf\ndiff-sha1 %s\n",
                 h[0], (unsigned)v->raw.size, wn[pkg_wraps[f]], arg, h[1], h[2], (unsigned)rsize, f, j, h[3]);
            if (v->has_ref) { kp_sha1(E->ref.data, E->ref.size, d); hex40(d, h[0]); EMIT("ref %s %s\n", ref_path, h[0]); }
            EMIT("end\n");
        }
    }
#undef EMIT
}

static int file_equals(const char *path, const kp_buf *want)
{
    kp_buf b;
    int ok;
    if (kp_read_file(path, &b) != KP_OK) return 0;
    ok = b.size == want->size && (!b.size || !memcmp(b.data, want->data, b.size));
    kp_buf_free(&b);
    return ok;
}

static void fuzz_package(unsigned long iters)
{
    pkgenv E;
    unsigned long it, applied_ok = 0;
    int f, j;
    memset(&E, 0, sizeof E);
    pkgenv_init(&E);
    for (it = 0; it < iters; it++) {
        over ov[NPF][2];
        kp_buf before[NPF], after[NPF], alt[NPF][2], man;
        int has_alt[NPF][2];
        kp_manifest *m = NULL;
        kp_options o;
        kp_report r;
        char err[200];
        uint32_t mode = below(10);
        int ref_damaged = 0;
        memset(ov, 0, sizeof ov);
        memset(has_alt, 0, sizeof has_alt);

        /* reset the tree */
        for (f = 0; f < NPF; f++) {
            unlink(jp(E.mlc, pkg_paths[f], ".kptmp")); unlink(jp(E.mlc, pkg_paths[f], ".kpold"));
            unlink(jp(E.bak, pkg_paths[f], NULL)); unlink(jp(E.bak, pkg_paths[f], ".kptmp"));
            bset(&before[f], E.v[f][0].raw.data, E.v[f][0].raw.size);
            if (mode == 9 && below(3) == 0) mutate(&before[f], 1); /* damaged / unknown file on the console */
            putf(jp(E.mlc, pkg_paths[f], NULL), before[f].data, before[f].size);
        }
        if (mode == 9 && below(4) == 0) { kp_buf d; bset(&d, E.ref.data, E.ref.size); mutate(&d, 1); putf(jp(E.mlc, ref_path, NULL), d.data, d.size); kp_buf_free(&d); ref_damaged = 1; }
        else putf(jp(E.mlc, ref_path, NULL), E.ref.data, E.ref.size);

        /* package, possibly with one damaged .kdf */
        for (f = 0; f < NPF; f++) for (j = 0; j < 2; j++) {
            kp_buf d;
            char rel[48];
            bset(&d, E.v[f][j].diff.data, E.v[f][j].diff.size);
            if (mode >= 4 && mode <= 7 && below(NPF * 2) == 0) {
                const uint8_t *src[2] = { E.v[f][j].unpacked.data, E.ref.data };
                size_t len[2] = { E.v[f][j].unpacked.size, E.ref.size }, at = 0;
                kp_buf out;
                kp_buf_init(&out);
                mutate(&d, 1 + below(3));
                ov[f][j].set = 1;                                 /* diff-sha1 resealed */
                if (mode >= 5 && ref_apply(d.data, d.size, src, len, E.v[f][j].has_ref ? 2 : 1, &out, 0, &at)) {
                    kp_sha1(out.data, out.size, d.data + at);     /* inner sha1 resealed */
                    if (mode >= 6) {                              /* and the manifest's result: a different but valid patch */
                        ov[f][j].set = 2;
                        kp_sha1(out.data, out.size, ov[f][j].result_sha);
                        ov[f][j].result_size = (uint32_t)out.size;
                        alt[f][j] = out; has_alt[f][j] = 1;
                        kp_buf_init(&out);
                    }
                }
                kp_buf_free(&out);
                kp_sha1(d.data, d.size, ov[f][j].diff_sha);
            }
            snprintf(rel, sizeof rel, "diffs/%d_%d.kdf", f, j);
            putf(jp(E.pkg, rel, NULL), d.data, d.size);
            kp_buf_free(&d);
        }
        write_manifest(&E, ov, &man);
        if (mode <= 3) mutate_text(&man);
        putf(jp(E.pkg, "manifest.txt", NULL), man.data, man.size);
        kp_buf_free(&man);

        memset(&o, 0, sizeof o);
        o.mlc_root = E.mlc; o.pkg_dir = E.pkg; o.backup_root = E.bak;
        o.log_file = below(16) == 0 ? E.log : NULL;
        if (kp_manifest_load(E.pkg, &m, err, sizeof err) == KP_OK) {
            int rc;
            o.partial = (int)below(2);
            rc = kp_apply(&o, m, &r);
            if (rc != KP_OK && rc != KP_E_FONT && (o.partial || rc != KP_E_NOTREADY)) die("kp_apply returned an error", it);
            if (rc == KP_E_NOTREADY && (r.applied || r.updated)) die("not ready, but something was installed", it);
            if (mode == 8 && (r.applied != NPF || r.failed || r.skipped)) die("clean package not applied", it);
            applied_ok += r.applied;
        } else if (mode >= 4) {
            fprintf(stderr, "%s\n", err);
            die("unmutated manifest rejected", it);
        }

        /* oracle after apply */
        for (f = 0; f < NPF; f++) {
            const char *P = jp(E.mlc, pkg_paths[f], NULL), *B = jp(E.bak, pkg_paths[f], NULL);
            kp_buf u;
            int ok = 0;
            if (kp_read_file(P, &after[f]) != KP_OK) die("file missing after apply", it);
            if (after[f].size == before[f].size && !memcmp(after[f].data, before[f].data, before[f].size)) ok = 1;
            else if (unwrap_with(pkg_wraps[f], &after[f], &u) == KP_OK) {
                for (j = 0; j < 2 && !ok; j++) {
                    if (u.size == E.v[f][j].result.size && (!u.size || !memcmp(u.data, E.v[f][j].result.data, u.size))) ok = 1;
                    if (has_alt[f][j] && u.size == alt[f][j].size && (!u.size || !memcmp(u.data, alt[f][j].data, u.size))) ok = 1;
                }
                kp_buf_free(&u);
                if (ok && !file_equals(B, &before[f])) die("patched without an exact backup", it);
            }
            if (!ok) { fprintf(stderr, "file %s\n", pkg_paths[f]); die("file is neither the original nor an expected result", it); }
            if (kp_path_exists(B) && !file_equals(B, &before[f])) die("backup is not the exact original", it);
            if (kp_path_exists(jp(E.mlc, pkg_paths[f], ".kptmp")) || kp_path_exists(jp(E.mlc, pkg_paths[f], ".kpold")) ||
                kp_path_exists(jp(E.bak, pkg_paths[f], ".kptmp")))
                die("leftover after apply", it);
        }
        if (!ref_damaged && !file_equals(jp(E.mlc, ref_path, NULL), &E.ref)) die("ref file changed", it);

        /* restore with the same package: each file goes back to the original or stays as it was */
        if (m) {
            if (kp_restore(&o, m, &r) != KP_OK) die("kp_restore returned an error", it);
            for (f = 0; f < NPF; f++) {
                const char *P = jp(E.mlc, pkg_paths[f], NULL);
                if (!file_equals(P, &before[f]) && !file_equals(P, &after[f])) die("restore produced something new", it);
                if (mode == 8 && !file_equals(P, &before[f])) die("clean restore did not bring the original back", it);
            }
            kp_manifest_free(m);
        }
        for (f = 0; f < NPF; f++) {
            kp_buf_free(&before[f]); kp_buf_free(&after[f]);
            for (j = 0; j < 2; j++) if (has_alt[f][j]) kp_buf_free(&alt[f][j]);
        }
    }
    {
        char cmd[300];
        snprintf(cmd, sizeof cmd, "rm -rf '%s'", E.root);
        if (system(cmd) != 0) fprintf(stderr, "cleanup failed: %s\n", E.root);
    }
    for (f = 0; f < NPF; f++) for (j = 0; j < 2; j++) {
        kp_buf_free(&E.v[f][j].unpacked); kp_buf_free(&E.v[f][j].raw); kp_buf_free(&E.v[f][j].result); kp_buf_free(&E.v[f][j].diff);
    }
    kp_buf_free(&E.ref);
    fprintf(stderr, "  package: %lu files applied over %lu runs\n", applied_ok, iters);
    g_iters_total += iters;
}

/* ---------------------------------------------------------------- drivers */

#ifdef KP_LIBFUZZER
/* optional coverage-guided entry (make fuzz-libfuzzer, needs clang): first byte picks the target,
 * the same oracles as above judge the result */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const uint8_t s0[] = "The quick brown fox jumps over the lazy dog {p}[c:1] 0123456789";
    static const uint8_t s1[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0xFF, 0xFE };
    const uint8_t *src[2] = { s0, s1 };
    size_t len[2] = { sizeof s0 - 1, sizeof s1 };
    kp_buf a, b;
    int rc, ok;
    uint32_t magic;
    char err[64];
    kp_manifest *m = NULL;
    if (size < 1) return 0;
    switch (data[0] & 7) {
    case 0: case 1: /* diff, re-sealed when the reference can run the body */
    {
        kp_buf d;
        size_t at = 0, ns = (data[0] & 1) + 1;
        bset(&d, data + 1, size - 1);
        if (ref_apply(d.data, d.size, src, len, ns, &a, 0, &at)) kp_sha1(a.data, a.size, d.data + at);
        kp_buf_free(&a);
        rc = kp_diff_apply(d.data, d.size, src, len, ns, &b);
        ok = ref_apply(d.data, d.size, src, len, ns, &a, 1, NULL);
        if ((rc == KP_OK) != ok || (ok && (a.size != b.size || (a.size && memcmp(a.data, b.data, a.size))))) abort();
        if (rc != KP_OK && (b.data || b.size)) abort();
        kp_buf_free(&a); kp_buf_free(&b); kp_buf_free(&d);
        break;
    }
    case 2:
        rc = kp_yaz0_decompress(data + 1, size - 1, &b);
        ok = ref_yaz0(data + 1, size - 1, &a);
        if ((rc == KP_OK) != ok || (ok && (a.size != b.size || (a.size && memcmp(a.data, b.data, a.size))))) abort();
        kp_buf_free(&a); kp_buf_free(&b);
        break;
    case 3:
        if (kp_yaz0_compress(data + 1, size - 1, 0, &a) != KP_OK) abort();
        if (kp_yaz0_decompress(a.data, a.size, &b) != KP_OK || b.size != size - 1 || (b.size && memcmp(b.data, data + 1, b.size))) abort();
        kp_buf_free(&a); kp_buf_free(&b);
        break;
    case 4: case 5:
        rc = kp_zlib_unwrap(data + 1, size - 1, data[0] & 1, &a);
        if (rc != KP_OK && (a.data || a.size)) abort();
        kp_buf_free(&a);
        break;
    case 6:
        rc = kp_bfttf_decrypt(data + 1, size - 1, 0x12345678u, &magic, &a);
        if (rc == KP_OK && a.size != size - 9) abort();
        kp_buf_free(&a);
        break;
    default:
    {
        char *exact = (char *)malloc(size - 1 ? size - 1 : 1);
        if (!exact) abort();
        memcpy(exact, data + 1, size - 1);
        rc = kp_manifest_parse(exact, size - 1, &m, err, sizeof err);
        free(exact);
        if (rc == KP_OK) { check_manifest(m, 0); kp_manifest_free(m); }
        else if (m) abort();
        break;
    }
    }
    return 0;
}
#else
int main(int argc, char **argv)
{
    unsigned long n = argc > 1 ? strtoul(argv[1], NULL, 10) : 2000;
    unsigned long long seed = argc > 2 ? strtoull(argv[2], NULL, 0) : 0x5EED;
    const char *only = argc > 3 ? argv[3] : NULL;
    static const struct { const char *name; void (*fn)(unsigned long); unsigned div; } t[] = {
        { "diff", fuzz_diff, 1 }, { "yaz0", fuzz_yaz0, 4 }, { "zlib", fuzz_zlib, 4 }, { "bfttf", fuzz_bfttf, 1 },
        { "manifest", fuzz_manifest, 1 }, { "package", fuzz_package, 10 },
    };
    size_t i;
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        unsigned long k = n / t[i].div ? n / t[i].div : 1;
        if (only && strcmp(only, t[i].name)) continue;
        g_seed = (uint64_t)seed * 0x9E3779B97F4A7C15ull + i + 1;
        fprintf(stderr, "fuzz %-8s %lu iterations (seed %llu)\n", t[i].name, k, seed);
        t[i].fn(k);
    }
    printf("fuzz ok: %lu iterations\n", g_iters_total);
    return 0;
}
#endif
