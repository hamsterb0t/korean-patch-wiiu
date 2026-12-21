/* File helpers on stdio + stat/mkdir/rename/remove only, so that the same code works on the console
 * through devoptabs ("storage_mlc:/sys/...", "fs:/vol/external01/..."). Paths are joined as plain
 * strings; nothing is canonicalised. Files are read whole into memory. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define KP_MKDIR(p) _mkdir(p)
#define KP_FSYNC(f) _commit(_fileno(f))
#else
#include <unistd.h>
#define KP_MKDIR(p) mkdir((p), 0777)
#define KP_FSYNC(f) fsync(fileno(f))
#endif
#include "kp_internal.h"

#define IOCHUNK ((size_t)1 << 16)

char *kp_strdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = (char *)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

char *kp_strcat3(const char *a, const char *b, const char *c)
{
    size_t la = strlen(a), lb = strlen(b), lc = strlen(c);
    char *p = (char *)malloc(la + lb + lc + 1);
    if (!p) return NULL;
    memcpy(p, a, la);
    memcpy(p + la, b, lb);
    memcpy(p + la + lb, c, lc + 1);
    return p;
}

char *kp_path_join(const char *root, const char *rel, const char *suffix)
{
    size_t lr = strlen(root), lrel = strlen(rel), ls = suffix ? strlen(suffix) : 0;
    char *p;
    while (lr > 0 && root[lr - 1] == '/') lr--;
    p = (char *)malloc(lr + 1 + lrel + ls + 1);
    if (!p) return NULL;
    memcpy(p, root, lr);
    p[lr] = '/';
    memcpy(p + lr + 1, rel, lrel);
    if (ls) memcpy(p + lr + 1 + lrel, suffix, ls);
    p[lr + 1 + lrel + ls] = '\0';
    return p;
}

int kp_path_is_safe(const char *rel)
{
    const char *seg = rel;
    if (!rel || !*rel || *rel == '/') return 0;
    for (;;) {
        const char *e = seg;
        size_t n;
        while (*e && *e != '/') {
            unsigned char ch = (unsigned char)*e;
            if (ch < 0x20 || ch == 0x7F || ch == '\\' || ch == ':') return 0;
            e++;
        }
        n = (size_t)(e - seg);
        if (n == 0) return 0;                                   /* "a//b", trailing '/' */
        if (n == 1 && seg[0] == '.') return 0;
        if (n == 2 && seg[0] == '.' && seg[1] == '.') return 0;
        if (!*e) return 1;
        seg = e + 1;
    }
}

static int is_lower_hex8(const char *s)
{
    int i;
    for (i = 0; i < 8; i++)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return 0;
    return s[8] == '/';
}

int kp_mlc_path_is_safe(const char *rel)
{
    /* sys|usr/title/<8 lowercase hex>/<8 lowercase hex>/<rest>, not ending in .kptmp/.kpold;
     * same rule as tools/kpkg_manifest.py */
    if (!kp_path_is_safe(rel)) return 0;
    if (strncmp(rel, "sys/title/", 10) != 0 && strncmp(rel, "usr/title/", 10) != 0) return 0;
    rel += 10;
    if (!is_lower_hex8(rel)) return 0;
    rel += 9;
    if (!is_lower_hex8(rel)) return 0;
    if (rel[9] == '\0') return 0;
    {   /* the installer's own temp names (P.kptmp, P.kpold) must never be package paths */
        size_t n = strlen(rel);
        if (n >= 6 && (!strcmp(rel + n - 6, ".kptmp") || !strcmp(rel + n - 6, ".kpold"))) return 0;
    }
    return 1;
}

int kp_path_exists(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    if (S_ISREG(st.st_mode)) return 1;
    if (S_ISDIR(st.st_mode)) return 2;
    return 0;
}

int kp_read_file(const char *path, kp_buf *out)
{
    FILE *f;
    int rc = KP_OK;
    kp_buf_init(out);
    if (kp_path_exists(path) != 1) return KP_E_IO;
    f = fopen(path, "rb");
    if (!f) return KP_E_IO;
    for (;;) {
        size_t got;
        if (out->size > KP_MAX_SIZE) { rc = KP_E_RANGE; break; }
        if (out->cap - out->size < IOCHUNK) {
            /* never ask for more than KP_MAX_SIZE + 1: reading that one extra byte proves "too big" */
            size_t want = KP_MAX_SIZE + 1 - out->size < IOCHUNK ? KP_MAX_SIZE + 1 : out->size + IOCHUNK;
            if ((rc = kp_buf_reserve(out, want)) != KP_OK) break;
        }
        got = fread(out->data + out->size, 1, out->cap - out->size, f);
        out->size += got;
        if (got == 0) {
            if (ferror(f)) rc = KP_E_IO;
            break;
        }
    }
    if (fclose(f) != 0 && rc == KP_OK) rc = KP_E_IO;
    if (rc == KP_OK && out->size > KP_MAX_SIZE) rc = KP_E_RANGE;
    if (rc != KP_OK) kp_buf_free(out);
    return rc;
}

int kp_write_file(const char *path, const uint8_t *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    int rc = KP_OK;
    if (!f) return KP_E_IO;
    if (len && fwrite(data, 1, len, f) != len) rc = KP_E_IO;
    if (fflush(f) != 0) rc = KP_E_IO;
    /* push the data to the medium before the caller renames the file into place (libmocha's
     * devoptab maps fsync to FSAFlushFile). A devoptab without fsync is fine (the caller reads the
     * file back anyway), but a real error means the data may exist only in a cache: fail. */
    if (rc == KP_OK && KP_FSYNC(f) != 0 && errno != ENOSYS && errno != ENOTSUP && errno != EINVAL) rc = KP_E_IO;
    if (fclose(f) != 0) rc = KP_E_IO;
    return rc;
}

int kp_sha1_file(const char *path, uint8_t out[20], uint64_t *size)
{
    FILE *f;
    kp_sha1_ctx c;
    uint8_t *chunk;
    uint64_t total = 0;
    int rc = KP_OK;
    if (kp_path_exists(path) != 1) return KP_E_IO;
    chunk = (uint8_t *)malloc(IOCHUNK);
    if (!chunk) return KP_E_NOMEM;
    f = fopen(path, "rb");
    if (!f) { free(chunk); return KP_E_IO; }
    kp_sha1_init(&c);
    for (;;) {
        size_t got = fread(chunk, 1, IOCHUNK, f);
        if (got == 0) { /* a short read is not the end; only a read of nothing is */
            if (ferror(f)) rc = KP_E_IO;
            break;
        }
        kp_sha1_update(&c, chunk, got);
        total += got;
    }
    if (fclose(f) != 0) rc = KP_E_IO;
    free(chunk);
    kp_sha1_final(&c, out);
    if (size) *size = total;
    return rc;
}

int kp_mkdirs_for(const char *file_path)
{
    char *p = kp_strdup(file_path);
    char *slash;
    size_t i;
    int ok;
    if (!p) return KP_E_NOMEM;
    slash = strrchr(p, '/');
    if (!slash) { free(p); return KP_OK; }            /* bare name: current folder */
    *slash = '\0';
    if (!*p) { free(p); return KP_OK; }               /* "/name" */
    /* walk every prefix ending before a '/'; device roots ("fs:", "storage_mlc:") and
     * existing folders are skipped, errors are ignored until the final check */
    for (i = 1; p[i]; i++) {
        if (p[i] == '/' && p[i - 1] != ':' && p[i - 1] != '/') {
            p[i] = '\0';
            if (kp_path_exists(p) == 0) (void)KP_MKDIR(p);
            p[i] = '/';
        }
    }
    if (kp_path_exists(p) == 0) (void)KP_MKDIR(p);
    ok = kp_path_exists(p) == 2;
    free(p);
    return ok ? KP_OK : KP_E_IO;
}

int kp_copy_mode(const char *from, const char *to)
{
    struct stat a, b;
    if (stat(from, &a) != 0) return KP_E_IO;
#ifdef _WIN32
    (void)chmod(to, (a.st_mode & 0777) | _S_IWRITE); /* a read-only file could not be replaced later */
#else
    (void)chmod(to, a.st_mode & 07777);
#endif
    /* a refused chmod only matters when somebody who could read the old file cannot read the new one */
    if (stat(to, &b) != 0 || (a.st_mode & 0444 & ~b.st_mode)) return KP_E_IO;
    return KP_OK;
}

int kp_rename(const char *from, const char *to) { return rename(from, to) == 0 ? KP_OK : KP_E_IO; }

int kp_remove(const char *path) { return remove(path) == 0 ? KP_OK : KP_E_IO; }
