/* kopatch — PC command line front end of the engine (same code the Wii U homebrew uses). */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700 /* realpath */
#endif
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/statvfs.h>
#endif
#include <ctype.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kopatch.h"
#include "../src/kp_internal.h"
#ifndef _WIN32
#include "../net/kp_http.h"
#endif

static const char *const kind_names[] = {
    "applied", "updated", "already", "restored", "already-original", "missing",
    "skip-mismatch", "skip-backup", "skip-key", "recovered", "failed", "status", "begin", "check", "fetch", "kept-copy"
};
static const char *const state_names[] = { "missing", "original", "patched", "old-patch", "unknown" };

static void usage(void)
{
    fputs("usage:\n"
          "  kopatch status|apply|restore|recover --mlc <mlc01> --pkg <dir> --backup <dir>\n"
          "          [--key <file>] [--log <file>] [--dry-run] [--partial]\n"
          "          [--other <dir>] [--originals <common key file> [--server <url>]]\n"
          "  kopatch diff-apply <kdf> <out> <src0> [ref...]\n"
          "  kopatch yaz0 c|d <in> <out> [align]\n"
          "apply checks every file first and installs nothing unless all are ready; --partial installs what it can\n"
          "--other: keep copies of files that are another patch's; --originals: download originals that are needed\n"
          "exit: 0 ok, 1 not ready, or some files failed or were skipped, 2 usage or manifest error\n", stderr);
}

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#ifndef _WIN32 /* only the realpath branch of resolve() needs it */
/* out = a + "/" + b, 0 when it does not fit */
static int join2(char *out, size_t outlen, const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    if (la + 1 + lb + 1 > outlen) return 0;
    memcpy(out, a, la);
    out[la] = '/';
    memcpy(out + la + 1, b, lb + 1);
    return 1;
}
#endif

/* absolute, symlink-free form of path; a missing last component is resolved through its parent.
 * Returns 0 and leaves out empty when it cannot be resolved. */
static int resolve(const char *path, char *out, size_t outlen)
{
    char tmp[PATH_MAX], *slash;
    out[0] = '\0';
#ifdef _WIN32
    (void)tmp; (void)slash;
    return _fullpath(out, path, outlen) ? 1 : 0;
#else
    if (outlen < PATH_MAX) return 0;
    if (realpath(path, out)) return 1;
    if (strlen(path) >= sizeof tmp) return 0;
    strcpy(tmp, path);
    while (strlen(tmp) > 1 && tmp[strlen(tmp) - 1] == '/') tmp[strlen(tmp) - 1] = '\0';
    slash = strrchr(tmp, '/');
    if (!slash) { /* bare name in the current folder */
        char cwd[PATH_MAX];
        if (!realpath(".", cwd)) return 0;
        return join2(out, outlen, cwd, tmp);
    }
    *slash = '\0';
    {
        char parent[PATH_MAX];
        if (!realpath(*tmp ? tmp : "/", parent)) return 0;
        return join2(out, outlen, strcmp(parent, "/") ? parent : "", slash + 1);
    }
#endif
}

/* free bytes where --mlc / --backup live (the backup folder may not exist yet: ask its parents) */
static int free_space(void *ctx, int mlc, uint64_t *out)
{
    const kp_options *o = (const kp_options *)ctx;
    const char *p = mlc ? o->mlc_root : o->backup_root;
    char buf[PATH_MAX];
    size_t n = strlen(p);
    if (n == 0 || n >= sizeof buf) return -1;
    memcpy(buf, p, n + 1);
    for (;;) {
#ifdef _WIN32
        ULARGE_INTEGER a;
        if (GetDiskFreeSpaceExA(buf, &a, NULL, NULL)) { *out = a.QuadPart; return 0; }
#else
        struct statvfs s;
        if (statvfs(buf, &s) == 0) { *out = (uint64_t)s.f_bavail * s.f_frsize; return 0; }
#endif
        while (n > 0 && buf[n - 1] != '/' && buf[n - 1] != '\\') n--;
        while (n > 1 && (buf[n - 1] == '/' || buf[n - 1] == '\\')) n--;
        if (n == 0) { if (!strcmp(buf, ".")) return -1; strcpy(buf, "."); n = 0; continue; }
        if (!strcmp(buf, "/")) return -1;
        buf[n] = '\0';
    }
}

#ifndef _WIN32
/* --originals: the download source. The title version is read from the mlc tree itself (code/title.tmd). */
typedef struct { kp_options o; kp_nus *nus; kp_http http; } cli_ctx;

static int installed_version(void *ctx, uint64_t tid)
{
    /* kp_nus_io has one ctx for get and title_version: it is x->http */
    const cli_ctx *x = (const cli_ctx *)(const void *)((const char *)ctx - offsetof(cli_ctx, http));
    char rel[64];
    char *p;
    kp_buf b;
    int v = -1;
    snprintf(rel, sizeof rel, "sys/title/%08x/%08x/code/title.tmd", (unsigned)(tid >> 32), (unsigned)tid);
    p = kp_path_join(x->o.mlc_root, rel, NULL);
    if (p && kp_read_file(p, &b) == KP_OK) {
        if (b.size >= 0x1DE) v = (int)b.data[0x1DC] << 8 | b.data[0x1DD];
        kp_buf_free(&b);
    }
    free(p);
    return v;
}

static int fetch(void *ctx, const char *rel, const uint8_t (*accept)[20], size_t count, kp_buf *out, char *why, size_t why_size)
{
    return kp_nus_fetch(((cli_ctx *)ctx)->nus, rel, accept, count, out, why, why_size);
}

static int setup_originals(cli_ctx *x, const char *key_file, const char *server)
{
    kp_nus_io io;
    kp_buf b;
    size_t i, k;
    const char *proxy = getenv("http_proxy");
    memset(&io, 0, sizeof io);
    if (kp_read_file(key_file, &b) != KP_OK) return -1;
    /* the first run of exactly 32 hex digits */
    for (i = 0; i + 32 <= b.size; i++) {
        char hex[3] = {0};
        for (k = 0; i + k < b.size && isxdigit(b.data[i + k]); k++) {}
        if (k != 32) { i += k; continue; }
        for (k = 0; k < 16; k++) { memcpy(hex, b.data + i + 2 * k, 2); io.common_key[k] = (uint8_t)strtoul(hex, NULL, 16); }
        break;
    }
    i = i + 32 <= b.size;
    kp_buf_free(&b);
    if (!i) return -1;
    x->http.base = server ? server : KP_NUS_URL;
    x->http.proxy = proxy && *proxy ? proxy : NULL;
    io.ctx = &x->http;
    io.get = kp_http_get;
    io.title_version = installed_version;
    if (kp_nus_new(&io, &x->nus) != KP_OK) return -1;
    x->o.fetch_original = fetch;
    return 0;
}
#endif

static void on_event(void *ctx, const kp_event *ev)
{
    (void)ctx;
    if (ev->kind == KP_EV_CHECK || ev->kind == KP_EV_BEGIN || ev->kind == KP_EV_FETCH) return;
    if (ev->kind == KP_EV_STATUS)
        printf("[%u/%u] %-10s %s%s%s\n", (unsigned)(ev->index + 1), (unsigned)ev->total, state_names[ev->state],
               ev->path, *ev->message ? "  -- " : "", ev->message);
    else
        printf("[%u/%u] %-16s %s%s%s\n", (unsigned)(ev->index + 1), (unsigned)ev->total, kind_names[ev->kind],
               ev->path, *ev->message ? "  -- " : "", ev->message);
    fflush(stdout);
}

static int cmd_diff_apply(int argc, char **argv)
{
    kp_buf diff, out, *src;
    const uint8_t **ptr;
    size_t *len, n, i;
    int rc = 2;
    if (argc < 5) { usage(); return 2; }
    n = (size_t)(argc - 4);
    src = (kp_buf *)calloc(n, sizeof *src);
    ptr = (const uint8_t **)calloc(n, sizeof *ptr);
    len = (size_t *)calloc(n, sizeof *len);
    kp_buf_init(&diff); kp_buf_init(&out);
    if (!src || !ptr || !len) { fputs("out of memory\n", stderr); goto done; }
    if (kp_read_file(argv[2], &diff) != KP_OK) { fprintf(stderr, "cannot read %s\n", argv[2]); goto done; }
    for (i = 0; i < n; i++) {
        if (kp_read_file(argv[4 + i], &src[i]) != KP_OK) { fprintf(stderr, "cannot read %s\n", argv[4 + i]); goto done; }
        ptr[i] = src[i].data; len[i] = src[i].size;
    }
    rc = kp_diff_apply(diff.data, diff.size, ptr, len, n, &out);
    if (rc != KP_OK) { fprintf(stderr, "diff-apply: %s\n", kp_strerror(rc)); rc = 1; goto done; }
    if (kp_write_file(argv[3], out.data, out.size) != KP_OK) { fprintf(stderr, "cannot write %s\n", argv[3]); rc = 1; goto done; }
    printf("wrote %s (%lu bytes)\n", argv[3], (unsigned long)out.size);
    rc = 0;
done:
    if (src) for (i = 0; i < n; i++) kp_buf_free(&src[i]);
    free(src); free(ptr); free(len);
    kp_buf_free(&diff); kp_buf_free(&out);
    return rc;
}

static int cmd_yaz0(int argc, char **argv)
{
    kp_buf in, out;
    unsigned long long align = 0;
    int rc;
    if (argc < 5 || argc > 6 || (strcmp(argv[2], "c") && strcmp(argv[2], "d"))) { usage(); return 2; }
    if (argc == 6) {
        char *end;
        align = strtoull(argv[5], &end, 0);
        if (*end || align > 0xFFFFFFFFull) { usage(); return 2; }
    }
    if (kp_read_file(argv[3], &in) != KP_OK) { fprintf(stderr, "cannot read %s\n", argv[3]); return 1; }
    rc = argv[2][0] == 'c' ? kp_yaz0_compress(in.data, in.size, (uint32_t)align, &out)
                           : kp_yaz0_decompress(in.data, in.size, &out);
    kp_buf_free(&in);
    if (rc != KP_OK) { fprintf(stderr, "yaz0: %s\n", kp_strerror(rc)); return 1; }
    rc = kp_write_file(argv[4], out.data, out.size);
    if (rc == KP_OK) printf("wrote %s (%lu bytes)\n", argv[4], (unsigned long)out.size);
    else fprintf(stderr, "cannot write %s\n", argv[4]);
    kp_buf_free(&out);
    return rc == KP_OK ? 0 : 1;
}

int main(int argc, char **argv)
{
#ifndef _WIN32
    static cli_ctx x;
#define o x.o
    const char *key_file = NULL, *server = NULL;
#else
    kp_options o;
#endif
    kp_manifest *m = NULL;
    kp_report r;
    char err[512];
    const char *cmd;
    int i, rc;

    if (argc < 2) { usage(); return 2; }
    cmd = argv[1];
    if (!strcmp(cmd, "diff-apply")) return cmd_diff_apply(argc, argv);
    if (!strcmp(cmd, "yaz0")) return cmd_yaz0(argc, argv);
    if (strcmp(cmd, "status") && strcmp(cmd, "apply") && strcmp(cmd, "restore") && strcmp(cmd, "recover")) {
        usage();
        return 2;
    }
    memset(&o, 0, sizeof o);
    for (i = 2; i < argc; i++) {
        const char **dst = NULL;
        if (!strcmp(argv[i], "--dry-run")) { o.dry_run = 1; continue; }
        if (!strcmp(argv[i], "--partial")) { o.partial = 1; continue; }
        if (!strcmp(argv[i], "--mlc")) dst = &o.mlc_root;
        else if (!strcmp(argv[i], "--pkg")) dst = &o.pkg_dir;
        else if (!strcmp(argv[i], "--backup")) dst = &o.backup_root;
        else if (!strcmp(argv[i], "--key")) dst = &o.bfttf_key_file;
        else if (!strcmp(argv[i], "--log")) dst = &o.log_file;
        else if (!strcmp(argv[i], "--other")) dst = &o.foreign_root;
#ifndef _WIN32
        else if (!strcmp(argv[i], "--originals")) dst = &key_file;
        else if (!strcmp(argv[i], "--server")) dst = &server;
#endif
        if (!dst || i + 1 >= argc) { usage(); return 2; }
        *dst = argv[++i];
    }
    if (!o.mlc_root || !o.pkg_dir || (!o.backup_root && strcmp(cmd, "status") != 0)) { usage(); return 2; }
    o.on_event = on_event;
    o.free_space = free_space; o.ctx = &o; /* free_space reads the options: they are the first member of x */
#ifndef _WIN32
    if (key_file && setup_originals(&x, key_file, server) != 0) { fprintf(stderr, "cannot read a common key from %s\n", key_file); return 2; }
#endif
    if (o.backup_root) {
        /* the backup must live outside the mlc tree: with --backup == --mlc, "backing up" P would
         * find P itself and the patch would then replace the only copy of the original */
        char rm[PATH_MAX], rb[PATH_MAX];
        int ok_m = resolve(o.mlc_root, rm, sizeof rm), ok_b = resolve(o.backup_root, rb, sizeof rb);
        if (kp_roots_overlap(o.mlc_root, o.backup_root) || (ok_m && ok_b && kp_roots_overlap(rm, rb))) {
            fprintf(stderr, "--backup must be a folder outside --mlc (got %s inside %s)\n", o.backup_root, o.mlc_root);
            return 2;
        }
    }
    if (o.foreign_root) {
        char rm[PATH_MAX], rf[PATH_MAX];
        if (kp_roots_overlap(o.mlc_root, o.foreign_root) ||
            (resolve(o.mlc_root, rm, sizeof rm) && resolve(o.foreign_root, rf, sizeof rf) && kp_roots_overlap(rm, rf))) {
            fprintf(stderr, "--other must be a folder outside --mlc\n");
            return 2;
        }
    }

    rc = kp_manifest_load(o.pkg_dir, &m, err, sizeof err);
    if (rc != KP_OK) { fprintf(stderr, "manifest: %s\n", *err ? err : kp_strerror(rc)); return 2; }
    printf("package %s %s (%u files)%s\n", m->package, m->version, (unsigned)m->file_count, o.dry_run ? " [dry run]" : "");
    if (!m->has_total) puts("note: older package without 'total'/'eof': a manifest that was cut short cannot be detected");

    if (!strcmp(cmd, "status")) rc = kp_status(&o, m, &r);
    else if (!strcmp(cmd, "apply")) rc = kp_apply(&o, m, &r);
    else if (!strcmp(cmd, "restore")) rc = kp_restore(&o, m, &r);
    else rc = kp_recover(&o, m, &r);
    kp_manifest_free(m);
#ifndef _WIN32
    kp_nus_free(x.nus);
    if (r.fetched || r.foreign_saved) printf("originals downloaded %u, copies kept %u\n", (unsigned)r.fetched, (unsigned)r.foreign_saved);
#endif
    if (rc != KP_OK) fprintf(stderr, "error: %s\n", kp_strerror(rc));
    if (rc != KP_OK && rc != KP_E_NOTREADY && rc != KP_E_FONT) return 2;

    if (!strcmp(cmd, "status"))
        printf("summary: original %u, patched %u, old-patch %u, unknown %u, missing %u, failed %u\n",
               (unsigned)r.state_count[KP_ST_ORIGINAL], (unsigned)r.state_count[KP_ST_PATCHED],
               (unsigned)r.state_count[KP_ST_OLD_PATCH], (unsigned)r.state_count[KP_ST_UNKNOWN],
               (unsigned)r.state_count[KP_ST_MISSING], (unsigned)r.failed);
    else
        printf("summary: applied %u, updated %u, already %u, restored %u, already-original %u, missing %u, "
               "skipped %u, failed %u, recovered %u\n",
               (unsigned)r.applied, (unsigned)r.updated, (unsigned)r.already, (unsigned)r.restored,
               (unsigned)r.already_original, (unsigned)r.missing, (unsigned)r.skipped, (unsigned)r.failed,
               (unsigned)r.recovered);
    if (!strcmp(cmd, "status")) return r.failed ? 1 : 0;
    return (rc != KP_OK || r.failed || r.skipped) ? 1 : 0;
}
#ifndef _WIN32
#undef o
#endif
