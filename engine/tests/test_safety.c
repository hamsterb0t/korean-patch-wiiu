/* Safety tests for conditions that only show up on a real console: damaged data after a power cut, memory
 * running out, file permissions, a disk that fails at fsync. Synthetic data only. Unlike test_engine.c this
 * needs no fork or shell, so it also runs with MinGW gcc on Windows: make test-safety
 * malloc/realloc/chmod/fsync (_commit) are reached through the linker's --wrap (see Makefile). */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include "kopatch.h"
#include "../src/kp_internal.h"

static int g_pass, g_fail;
#define CHECK(c) check_((c) ? 1 : 0, #c, __LINE__)
static void check_(int ok, const char *what, int line)
{
    if (ok) g_pass++;
    else { g_fail++; fprintf(stderr, "FAIL test_safety.c:%d: %s\n", line, what); }
}

/* ---------------------------------------------------------------- wrapped calls */
static size_t g_big;         /* allocations of at least this size fail (0: off) */
static int g_sync_errno;     /* fsync fails with this errno (0: off) */
static int g_chmods, g_chmod_fail;
static unsigned g_chmod_mode;

void *__real_malloc(size_t n);
void *__real_realloc(void *p, size_t n);
void *__wrap_malloc(size_t n) { return g_big && n >= g_big ? NULL : __real_malloc(n); }
void *__wrap_realloc(void *p, size_t n) { return g_big && n >= g_big ? NULL : __real_realloc(p, n); }
int __real_chmod(const char *path, mode_t mode);
int __wrap_chmod(const char *path, mode_t mode)
{
    g_chmods++; g_chmod_mode = (unsigned)mode;
    if (g_chmod_fail) { errno = EPERM; return -1; }
    return __real_chmod(path, mode);
}
#ifdef _WIN32
extern int (*__real___imp__commit)(int fd); /* a DLL import: the wrapped symbol is the pointer */
static int fake_commit(int fd) { if (g_sync_errno) { errno = g_sync_errno; return -1; } return __real___imp__commit(fd); }
int (*__wrap___imp__commit)(int fd) = fake_commit;
#else
int __real_fsync(int fd);
int __wrap_fsync(int fd) { if (g_sync_errno) { errno = g_sync_errno; return -1; } return __real_fsync(fd); }
#endif

/* ---------------------------------------------------------------- fixture: one file, two variants A and B */
#define ROOT "build/safety"
#define REL "sys/title/00050010/10040000/content/a.szs"
#define P ROOT "/mlc/" REL
#define B ROOT "/bak/" REL
#define N 60000u

static kp_buf A0, A1, B0, B1, A0z, A1z, B0z; /* unpacked original/result; z = packed */
static kp_manifest *M;
static kp_report R;
static kp_event_kind g_kind;
static char g_msg[400];

static void on_event(void *ctx, const kp_event *e)
{
    (void)ctx;
    g_kind = e->kind;
    snprintf(g_msg, sizeof g_msg, "%s", e->message);
}

static void put(const char *path, const uint8_t *d, size_t n)
{
    if (kp_mkdirs_for(path) != KP_OK || kp_write_file(path, d, n) != KP_OK) { fprintf(stderr, "put %s\n", path); exit(2); }
}
static int is(const char *path, const kp_buf *want)
{
    kp_buf b;
    int ok;
    if (kp_read_file(path, &b) != KP_OK) return 0;
    ok = b.size == want->size && !memcmp(b.data, want->data, b.size);
    kp_buf_free(&b);
    return ok;
}
static int yaz_is(const char *path, const kp_buf *want)
{
    kp_buf b, u;
    int ok = 0;
    if (kp_read_file(path, &b) != KP_OK) return 0;
    if (kp_yaz0_decompress(b.data, b.size, &u) == KP_OK) ok = u.size == want->size && !memcmp(u.data, want->data, u.size);
    kp_buf_free(&b); kp_buf_free(&u);
    return ok;
}

static void varint(kp_buf *b, uint32_t v)
{
    while (v > 127) { kp_buf_append_byte(b, (uint8_t)(v | 128)); v >>= 7; }
    kp_buf_append_byte(b, (uint8_t)v);
}

static void variant(char *man, size_t cap, const char *diff, const kp_buf *o0, const kp_buf *oz, const kp_buf *r)
{
    kp_buf d;
    uint8_t s[20];
    char h[5][41], path[200];
    kp_buf_init(&d);
    kp_buf_append(&d, "KDF1", 4); varint(&d, N); varint(&d, 1);
    kp_buf_append_byte(&d, 2); varint(&d, 16); kp_buf_append(&d, r->data, 16);
    kp_buf_append_byte(&d, 1); varint(&d, 0); varint(&d, 16); varint(&d, N - 16);
    kp_buf_append_byte(&d, 0);
    kp_sha1(r->data, r->size, s); kp_buf_append(&d, s, 20); kp_sha1_hex(s, h[2]);
    kp_sha1(oz->data, oz->size, s); kp_sha1_hex(s, h[0]);
    kp_sha1(o0->data, o0->size, s); kp_sha1_hex(s, h[1]);
    kp_sha1(d.data, d.size, s); kp_sha1_hex(s, h[3]);
    snprintf(path, sizeof path, ROOT "/pkg/%s", diff);
    put(path, d.data, d.size);
    snprintf(man + strlen(man), cap - strlen(man),
             "variant\norig-sha1 %s\norig-size %u\nwrap yaz0 0\nunpacked-orig-sha1 %s\nresult-sha1 %s\n"
             "result-size %u\ndiff %s\ndiff-sha1 %s\nend\n", h[0], (unsigned)oz->size, h[1], h[2], N, diff, h[3]);
    kp_buf_free(&d);
}

static void setup(void)
{
    char man[3000] = "KOPATCH 1\npackage t\nversion 1\nfile " REL "\n", err[200];
    uint32_t x = 7, i;
    kp_buf *all[4];
    all[0] = &A0; all[1] = &A1; all[2] = &B0; all[3] = &B1;
    for (i = 0; i < 4; i++) { kp_buf_init(all[i]); kp_buf_reserve(all[i], N); all[i]->size = N; }
    for (i = 0; i < N; i++) {
        x = x * 1103515245u + 12345u;
        A0.data[i] = A1.data[i] = (uint8_t)(x >> 16);
        B0.data[i] = B1.data[i] = (uint8_t)(x >> 20);
    }
    memcpy(A1.data, "HANGUL-PATCH-A!!", 16);
    memcpy(B1.data, "HANGUL-PATCH-B!!", 16);
    kp_yaz0_compress(A0.data, N, 0, &A0z); kp_yaz0_compress(A1.data, N, 0, &A1z); kp_yaz0_compress(B0.data, N, 0, &B0z);
    variant(man, sizeof man, "diffs/1.kdf", &A0, &A0z, &A1);
    variant(man, sizeof man, "diffs/2.kdf", &B0, &B0z, &B1);
    if (kp_manifest_parse(man, strlen(man), &M, err, sizeof err) != KP_OK) { fprintf(stderr, "%s\n", err); exit(2); }
}

static kp_options opt(void)
{
    kp_options o;
    memset(&o, 0, sizeof o);
    o.mlc_root = ROOT "/mlc"; o.pkg_dir = ROOT "/pkg"; o.backup_root = ROOT "/bak"; o.on_event = on_event;
    return o;
}

static void fresh(void)
{
    g_big = 0; g_sync_errno = 0; g_chmod_fail = 0;
    remove(P); remove(P ".kptmp"); remove(P ".kpold"); remove(B); remove(B ".kptmp");
    put(P, A0z.data, A0z.size);
}

/* power cut after the renames, but the new contents never reached the medium: the good .kpold must not go */
static void test_damaged_new_file(void)
{
    kp_options o = opt();
    fresh();
    put(B, A0z.data, A0z.size);
    put(P ".kpold", A0z.data, A0z.size);
    put(P, A1z.data, A1z.size / 2);
    CHECK(kp_recover(&o, M, &R) == KP_OK);
    CHECK(is(P, &A0z));
    CHECK(R.recovered >= 1 && R.failed == 0);
    CHECK(!kp_path_exists(P ".kpold") && !kp_path_exists(P ".kptmp"));
    /* empty new file and a stale .kptmp as well; the older state was the patched one (interrupted restore) */
    put(P ".kpold", A1z.data, A1z.size);
    put(P ".kptmp", (const uint8_t *)"x", 1);
    put(P, NULL, 0);
    kp_recover(&o, M, &R);
    CHECK(is(P, &A1z) && !kp_path_exists(P ".kpold") && !kp_path_exists(P ".kptmp"));
    /* no memory to look at the new file: that is no proof of damage, keep both */
    put(P ".kpold", A0z.data, A0z.size);
    put(P, A1z.data, A1z.size);
    g_big = N;
    kp_recover(&o, M, &R);
    g_big = 0;
    CHECK(R.failed == 1 && is(P, &A1z) && is(P ".kpold", &A0z));
    /* neither is recognised: keep both and say so */
    put(P ".kpold", (const uint8_t *)"old", 3);
    put(P, (const uint8_t *)"new", 3);
    kp_recover(&o, M, &R);
    CHECK(R.failed == 1 && kp_path_exists(P) == 1 && kp_path_exists(P ".kpold") == 1);
}

/* not enough memory to unpack the patched file: that is not "unknown file", and nothing may change */
static void test_out_of_memory(void)
{
    kp_options o = opt();
    fresh();
    kp_apply(&o, M, &R);
    CHECK(R.applied == 1 && yaz_is(P, &A1));
    g_big = N; /* the packed file (read in doubling steps) needs more than N too */
    kp_restore(&o, M, &R);
    g_big = 0;
    CHECK(R.failed == 1 && R.skipped == 0 && strstr(g_msg, "memory") != NULL);
    CHECK(yaz_is(P, &A1) && is(B, &A0z));
    kp_restore(&o, M, &R);
    CHECK(R.restored == 1 && is(P, &A0z));
    g_big = N;
    kp_apply(&o, M, &R);
    g_big = 0;
    CHECK(R.failed == 1 && is(P, &A0z));
}

/* a backup of another system version's original must not be put under this file */
static void test_foreign_backup(void)
{
    kp_options o = opt();
    fresh();
    kp_apply(&o, M, &R);
    put(B, B0z.data, B0z.size);
    kp_restore(&o, M, &R);
    CHECK(R.restored == 0 && R.skipped == 1 && g_kind == KP_EV_SKIP_BACKUP);
    CHECK(yaz_is(P, &A1));
}

/* the new file gets the permission bits of the one it replaces */
static void test_permissions(void)
{
    kp_options o = opt();
    struct stat a, b;
    fresh();
#ifndef _WIN32
    __real_chmod(P, 0604);
#endif
    stat(P, &a);
    g_chmods = 0;
    kp_apply(&o, M, &R);
    stat(P, &b);
    CHECK(R.applied == 1 && g_chmods == 1 && (g_chmod_mode & 0777) == (unsigned)(a.st_mode & 0777) && a.st_mode == b.st_mode);
    kp_restore(&o, M, &R);
    stat(P, &b);
    CHECK(R.restored == 1 && g_chmods == 2 && a.st_mode == b.st_mode);
#ifndef _WIN32
    /* chmod refused and the new file less readable than the old one: leave the file alone */
    { mode_t um = umask(077);
      __real_chmod(P, 0644);
      g_chmod_fail = 1;
      kp_apply(&o, M, &R);
      CHECK(R.failed == 1 && is(P, &A0z) && !kp_path_exists(P ".kptmp"));
      umask(um); }
#endif
}

/* a real write error at fsync stops before the live file is touched; "not supported" does not */
/* the console hands over owner and group through a callback; when it cannot, nothing is replaced */
static int g_owner_rc, g_owner_calls;
static char g_owner_to[300];
static int keep_owner(void *ctx, const char *from, const char *to, char *note, size_t n)
{
    (void)ctx;
    g_owner_calls++;
    snprintf(g_owner_to, sizeof g_owner_to, "%s", to);
    CHECK(kp_path_exists(from) == 1 && kp_path_exists(to) == 1);
    snprintf(note, n, "%s", g_owner_rc ? "ioctl -5" : "owner 1:2");
    return g_owner_rc;
}
static void test_owner(void)
{
    kp_options o = opt();
    fresh();
    o.keep_owner = keep_owner;
    g_owner_rc = -1; g_owner_calls = 0;
    kp_apply(&o, M, &R);
    CHECK(R.applied == 0 && R.failed == 1 && g_owner_calls == 1 && is(P, &A0z) && !kp_path_exists(P ".kptmp") && !kp_path_exists(P ".kpold"));
    g_owner_rc = 0;
    kp_apply(&o, M, &R);
    CHECK(R.applied == 1 && g_owner_calls == 2 && !strcmp(g_owner_to, P ".kptmp"));
    g_owner_rc = -1;
    kp_restore(&o, M, &R);
    CHECK(R.restored == 0 && R.failed == 1 && !kp_path_exists(P ".kptmp"));
    g_owner_rc = 0;
    kp_restore(&o, M, &R);
    CHECK(R.restored == 1 && is(P, &A0z));
}

static void test_fsync_error(void)
{
    kp_options o = opt();
    fresh();
    g_sync_errno = EIO;
    kp_apply(&o, M, &R);
    CHECK(R.applied == 0 && is(P, &A0z) && !kp_path_exists(P ".kptmp") && !kp_path_exists(B));
    g_sync_errno = ENOSYS;
    kp_apply(&o, M, &R);
    CHECK(R.applied == 1 && yaz_is(P, &A1));
    fresh();
    g_sync_errno = ENOTSUP; /* libmocha's errno for an unsupported FSA command */
    kp_apply(&o, M, &R);
    CHECK(R.applied == 1 && yaz_is(P, &A1));
}

/* status must tell "cut off between the two renames" from "not on this console" */
static void test_status_leftovers(void)
{
    kp_options o = opt();
    fresh();
    kp_status(&o, M, &R);
    CHECK(R.leftovers == 0);
    rename(P, P ".kpold");
    kp_status(&o, M, &R);
    CHECK(R.leftovers == 1 && R.state_count[KP_ST_MISSING] == 1 && g_msg[0]);
    kp_recover(&o, M, &R);
    CHECK(is(P, &A0z));
}

/* ---------------------------------------------------------------- nothing is written unless everything is ready
 * Three files: the menu comes first in the manifest, the system font last (as in older packages). */
#define MENU "sys/title/00050010/10040000/content/menu.szs"
#define SET "sys/title/00050010/10047000/content/set.szs"
#define FONT "sys/title/0005001b/10042400/content/CafeStd.ttf"
#define MLC(x) ROOT "/mlc/" x
static kp_manifest *M3;
static uint64_t g_free[2];
static int g_free_known;

static int free_space(void *ctx, int mlc, uint64_t *out)
{
    (void)ctx;
    if (!g_free_known) return -1;
    *out = g_free[mlc];
    return 0;
}

static void setup3(void)
{
    char man[6000] = "KOPATCH 1\npackage t\nversion 1\n", err[200];
    static const char *const path[3] = { MENU, SET, FONT }, *const diff[3] = { "diffs/31.kdf", "diffs/32.kdf", "diffs/33.kdf" };
    int i;
    for (i = 0; i < 3; i++) {
        snprintf(man + strlen(man), sizeof man - strlen(man), "file %s\n", path[i]);
        variant(man, sizeof man, diff[i], &A0, &A0z, &A1);
    }
    if (kp_manifest_parse(man, strlen(man), &M3, err, sizeof err) != KP_OK) { fprintf(stderr, "%s\n", err); exit(2); }
}

static void fresh3(void)
{
    static const char *const f[3] = { MENU, SET, FONT };
    char a[300];
    int i;
    g_big = 0; g_sync_errno = 0; g_chmod_fail = 0; g_free_known = 0;
    for (i = 0; i < 3; i++) {
        snprintf(a, sizeof a, ROOT "/bak/%s", f[i]); remove(a);
        snprintf(a, sizeof a, ROOT "/mlc/%s.kpold", f[i]); remove(a);
        snprintf(a, sizeof a, ROOT "/mlc/%s.kptmp", f[i]); remove(a);
        snprintf(a, sizeof a, ROOT "/mlc/%s", f[i]); remove(a);
        put(a, A0z.data, A0z.size);
    }
}

static int untouched3(void)
{
    return is(MLC(MENU), &A0z) && is(MLC(FONT), &A0z) && !kp_path_exists(ROOT "/bak/" MENU) && !kp_path_exists(ROOT "/bak/" FONT);
}

static void test_preflight(void)
{
    kp_options o = opt();
    kp_buf d;
    o.free_space = free_space;
    fresh3();
    CHECK(kp_apply(&o, M3, &R) == KP_OK && R.applied == 3 && R.failed == 0);
    /* a file of a title that is not installed is no reason to stop */
    fresh3();
    remove(MLC(SET));
    CHECK(kp_apply(&o, M3, &R) == KP_OK && R.applied == 2 && R.missing == 1);
    /* last file of the list is not ours (other system version, other patch): nothing at all is written */
    fresh3();
    put(MLC(SET), (const uint8_t *)"other", 5);
    CHECK(kp_apply(&o, M3, &R) == KP_E_NOTREADY && R.applied == 0 && R.skipped == 1 && untouched3());
    /* ... unless the caller asks for a partial install */
    o.partial = 1;
    CHECK(kp_apply(&o, M3, &R) == KP_OK && R.applied == 2 && R.skipped == 1);
    o.partial = 0;
    /* a diff is missing / damaged */
    fresh3();
    kp_read_file(ROOT "/pkg/diffs/32.kdf", &d);
    remove(ROOT "/pkg/diffs/32.kdf");
    CHECK(kp_apply(&o, M3, &R) == KP_E_NOTREADY && R.applied == 0 && R.failed == 1 && untouched3());
    put(ROOT "/pkg/diffs/32.kdf", d.data, d.size - 1);
    CHECK(kp_apply(&o, M3, &R) == KP_E_NOTREADY && R.applied == 0 && R.failed == 1 && untouched3());
    put(ROOT "/pkg/diffs/32.kdf", d.data, d.size);
    kp_buf_free(&d);
    /* somebody else's backup is in the way */
    put(ROOT "/bak/" SET, (const uint8_t *)"x", 1);
    CHECK(kp_apply(&o, M3, &R) == KP_E_NOTREADY && R.applied == 0 && R.skipped == 1 && untouched3());
    /* space: SD card too small, then the system storage, then both fine */
    fresh3();
    g_free_known = 1; g_free[0] = 1000; g_free[1] = 1u << 30;
    CHECK(kp_apply(&o, M3, &R) == KP_E_NOTREADY && R.applied == 0 && strstr(g_msg, "SD") && untouched3());
    g_free[0] = 1u << 30; g_free[1] = 1000;
    CHECK(kp_apply(&o, M3, &R) == KP_E_NOTREADY && R.applied == 0 && strstr(g_msg, "system storage") && untouched3());
    g_free[1] = 1u << 30;
    CHECK(kp_apply(&o, M3, &R) == KP_OK && R.applied == 3);
}

/* Korean text without Korean glyphs cannot be read: no font, no texts (also in a partial install) */
static void test_font_first(void)
{
    kp_options o = opt();
    fresh3();
    put(MLC(FONT), (const uint8_t *)"other", 5);
    o.partial = 1;
    CHECK(kp_apply(&o, M3, &R) == KP_E_FONT && R.applied == 0 && is(MLC(MENU), &A0z) && is(MLC(SET), &A0z));
    remove(MLC(FONT));
    o.partial = 0;
    CHECK(kp_apply(&o, M3, &R) != KP_OK && R.applied == 0 && is(MLC(MENU), &A0z));
    /* passes the check, fails while being written */
    fresh3();
    g_chmod_fail = 0; g_sync_errno = EIO;
    CHECK(kp_apply(&o, M3, &R) == KP_E_FONT && R.applied == 0 && R.failed + R.skipped == 1 && is(MLC(MENU), &A0z));
}

static int parse(const char *s)
{
    kp_manifest *m = NULL;
    char err[200];
    int rc = kp_manifest_parse(s, strlen(s), &m, err, sizeof err);
    kp_manifest_free(m);
    return rc;
}

static const char *cat(const char *a, const char *b, const char *c)
{
    static char out[8][16000];
    static int k;
    char *d = out[k = (k + 1) % 8];
    strcpy(d, a); strcat(d, b); strcat(d, c);
    return d;
}

static void test_manifest_complete(void)
{
    char one[2000] = "", two[2000] = "", cut[16000];
    const char *body, *full;
    g_sync_errno = 0;
    variant(one, sizeof one, "diffs/31.kdf", &A0, &A0z, &A1);
    variant(two, sizeof two, "diffs/32.kdf", &B0, &B0z, &B1);
    body = cat("KOPATCH 1\ntotal 2 3\npackage t\nversion 1\nfile " MENU "\n", one, two);
    full = cat(body, "file " FONT "\n", cat(one, "eof\n", ""));
    CHECK(parse(full) == KP_OK);
    CHECK(parse(body) != KP_OK);                                /* cut after an 'end' line */
    CHECK(parse(cat(body, "file " FONT "\n", one)) != KP_OK);   /* only the last line lost */
    CHECK(parse(cat(full, "# comments and blank lines are fine\n\n", "")) == KP_OK);
    CHECK(parse(cat(full, "junk 1\n", "")) != KP_OK);
    CHECK(parse(cat(full, "file " SET "\n", one)) != KP_OK);    /* something appended */
    CHECK(parse(cat(body, "eof\n", "")) != KP_OK);              /* a piece missing in the middle */
    strcpy(cut, full);
    cut[16] = '9';
    CHECK(parse(cut) != KP_OK);                                 /* count differs */
    CHECK(parse(cat("KOPATCH 1\npackage t\nversion 1\nfile " MENU "\n", one, "")) == KP_OK); /* packages from before 'total' */
}

int main(void)
{
    setup();
    setup3();
    test_damaged_new_file();
    test_out_of_memory();
    test_foreign_backup();
    test_permissions();
    test_owner();
    test_fsync_error();
    test_status_leftovers();
    test_preflight();
    test_font_first();
    test_manifest_complete();
    kp_manifest_free(M3);
    kp_manifest_free(M);
    printf("test_safety: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
