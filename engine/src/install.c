/* Installer: kp_recover / kp_status / kp_apply / kp_restore (docs/package-format.md, "본체·CLI 설치 절차").
 *
 * Power-loss safety: the live file P only ever changes by rename. New contents are written to
 * P.kptmp and read back first; then P -> P.kpold, P.kptmp -> P, remove P.kpold. No step renames onto
 * an existing path (some devoptabs refuse that). kp_recover resolves every intermediate state.
 * kp_apply first checks every file (preflight) and installs nothing unless all are ready.
 * The backup B/P is written as B/P.kptmp, read back, then renamed, and is never overwritten. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kp_internal.h"

#define NEED_KEY (-100) /* internal: bfttf variant and no usable key */

typedef struct {
    const kp_options *o;
    const kp_manifest *m;
    kp_report *r;
    const char *op;
    int key_state; /* 0 not loaded, 1 ok, -1 missing, -2 malformed */
    uint32_t key;
    int checking;              /* preflight: "missing" and "already" are not reported */
    kp_event_kind last;        /* last event emitted */
    char owner[96];            /* what keep_owner said about the last file */
} run;

typedef struct { char *p, *ptmp, *pold, *b, *btmp; } fpaths;

static const char *const kind_names[] = {
    "applied", "updated", "already", "restored", "already-original", "missing",
    "skip-mismatch", "skip-backup", "skip-key", "recovered", "failed", "status", "begin", "check"
};
static const char *const state_names[] = { "missing", "original", "patched", "old-patch", "unknown" };

/* ---------------------------------------------------------------- events and log */

static void log_line(run *R, const char *text)
{
    FILE *f;
    char ts[32] = "";
    time_t now;
    struct tm *tm;
    if (!R->o->log_file || !*R->o->log_file) return;
    f = fopen(R->o->log_file, "ab");
    if (!f) return;
    now = time(NULL);
    tm = localtime(&now);
    if (!tm || !strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", tm)) strcpy(ts, "-");
    fprintf(f, "%s %s%s %s\n", ts, R->op, R->o->dry_run ? "(dry-run)" : "", text);
    fclose(f);
}

static void emit(run *R, kp_event_kind kind, kp_state st, size_t idx, const char *path, const char *fmt, ...)
{
    char msg[384], line[1024];
    kp_event ev;
    va_list ap;
    kp_report *r = R->r;
    msg[0] = '\0';
    if (fmt) {
        va_start(ap, fmt);
        vsnprintf(msg, sizeof msg, fmt, ap);
        va_end(ap);
    }
    switch (kind) {
    case KP_EV_APPLIED: r->applied++; break;
    case KP_EV_UPDATED: r->updated++; break;
    case KP_EV_ALREADY: r->already++; break;
    case KP_EV_RESTORED: r->restored++; break;
    case KP_EV_ALREADY_ORIGINAL: r->already_original++; break;
    case KP_EV_MISSING: r->missing++; break;
    case KP_EV_SKIP_MISMATCH: case KP_EV_SKIP_BACKUP: case KP_EV_SKIP_KEY: r->skipped++; break;
    case KP_EV_RECOVERED: r->recovered++; break;
    case KP_EV_FAILED: r->failed++; break;
    case KP_EV_STATUS: case KP_EV_BEGIN: case KP_EV_CHECK: break;
    }
    if (kind != KP_EV_BEGIN) R->last = kind;
    ev.kind = kind; ev.state = st; ev.index = idx; ev.total = R->m->file_count;
    ev.path = path; ev.message = msg;
    if (R->o->on_event) R->o->on_event(R->o->ctx, &ev);
    if (kind == KP_EV_CHECK || kind == KP_EV_BEGIN) return; /* progress only, not logged */
    if (kind == KP_EV_STATUS)
        snprintf(line, sizeof line, "%s %u/%u %s: %s%s%s", kind_names[kind], (unsigned)(idx + 1),
                 (unsigned)R->m->file_count, path, state_names[st], *msg ? " - " : "", msg);
    else
        snprintf(line, sizeof line, "%s %u/%u %s%s%s", kind_names[kind], (unsigned)(idx + 1),
                 (unsigned)R->m->file_count, path, *msg ? ": " : "", msg);
    log_line(R, line);
}

/* ---------------------------------------------------------------- helpers */

static void paths_free(fpaths *fp)
{
    free(fp->p); free(fp->ptmp); free(fp->pold); free(fp->b); free(fp->btmp);
    memset(fp, 0, sizeof *fp);
}

static int paths_make(run *R, const char *rel, fpaths *fp)
{
    memset(fp, 0, sizeof *fp);
    fp->p = kp_path_join(R->o->mlc_root, rel, NULL);
    fp->ptmp = kp_path_join(R->o->mlc_root, rel, ".kptmp");
    fp->pold = kp_path_join(R->o->mlc_root, rel, ".kpold");
    if (R->o->backup_root && *R->o->backup_root) {
        fp->b = kp_path_join(R->o->backup_root, rel, NULL);
        fp->btmp = kp_path_join(R->o->backup_root, rel, ".kptmp");
        if (!fp->b || !fp->btmp) { paths_free(fp); return KP_E_NOMEM; }
    }
    if (!fp->p || !fp->ptmp || !fp->pold) { paths_free(fp); return KP_E_NOMEM; }
    return KP_OK;
}

static int is_hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

static void load_key(run *R)
{
    char *path;
    kp_buf b;
    size_t s = 0, e, i;
    uint32_t v = 0;
    if (R->key_state) return;
    R->key_state = -1;
    path = R->o->bfttf_key_file ? kp_strdup(R->o->bfttf_key_file) : kp_path_join(R->o->pkg_dir, "bfttf_key.txt", NULL);
    if (!path) return;
    if (kp_read_file(path, &b) != KP_OK) { free(path); return; }
    free(path);
    R->key_state = -2;
    e = b.size;
    if (e >= 3 && b.data[0] == 0xEF && b.data[1] == 0xBB && b.data[2] == 0xBF) s = 3;
    while (s < e && (b.data[s] == ' ' || b.data[s] == '\t' || b.data[s] == '\r' || b.data[s] == '\n')) s++;
    while (e > s && (b.data[e - 1] == ' ' || b.data[e - 1] == '\t' || b.data[e - 1] == '\r' || b.data[e - 1] == '\n')) e--;
    if (e - s == 10 && b.data[s] == '0' && (b.data[s + 1] == 'x' || b.data[s + 1] == 'X')) s += 2;
    if (e - s == 8) {
        for (i = s; i < e && is_hex((char)b.data[i]); i++) {
            char c = (char)b.data[i];
            v = (v << 4) | (uint32_t)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
        }
        if (i == e) { R->key = v; R->key_state = 1; }
    }
    kp_buf_free(&b);
}

static int unwrap(run *R, const kp_variant *v, const uint8_t *raw, size_t n, kp_buf *out)
{
    uint32_t magic = 0;
    int rc;
    kp_buf_init(out);
    switch (v->wrap) {
    case KP_WRAP_NONE:
        if ((rc = kp_buf_append(out, raw, n)) != KP_OK) kp_buf_free(out);
        return rc;
    case KP_WRAP_YAZ0: return kp_yaz0_decompress(raw, n, out);
    case KP_WRAP_ZLIB: return kp_zlib_unwrap(raw, n, 0, out);
    case KP_WRAP_SZLIB: return kp_zlib_unwrap(raw, n, 1, out);
    case KP_WRAP_BFTTF:
        load_key(R);
        if (R->key_state != 1) return NEED_KEY;
        rc = kp_bfttf_decrypt(raw, n, R->key, &magic, out);
        if (rc == KP_OK && magic != v->wrap_arg) { kp_buf_free(out); rc = KP_E_FORMAT; }
        return rc;
    }
    return KP_E_ARG;
}

static int rewrap(run *R, const kp_variant *v, const uint8_t *data, size_t n, kp_buf *out)
{
    int rc;
    kp_buf_init(out);
    switch (v->wrap) {
    case KP_WRAP_NONE:
        if ((rc = kp_buf_append(out, data, n)) != KP_OK) kp_buf_free(out);
        return rc;
    case KP_WRAP_YAZ0: return kp_yaz0_compress(data, n, v->wrap_arg, out);
    case KP_WRAP_ZLIB: return kp_zlib_wrap(data, n, 0, (int)v->wrap_arg, out);
    case KP_WRAP_SZLIB: return kp_zlib_wrap(data, n, 1, (int)v->wrap_arg, out);
    case KP_WRAP_BFTTF:
        load_key(R);
        if (R->key_state != 1) return NEED_KEY;
        return kp_bfttf_encrypt(data, n, R->key, v->wrap_arg, out);
    }
    return KP_E_ARG;
}

/* sha1 of the unwrapped form; KP_OK, NEED_KEY or an unwrap error */
static int unwrapped_sha1(run *R, const kp_variant *v, const uint8_t *raw, size_t n, uint8_t out[20])
{
    kp_buf u;
    int rc;
    if (v->wrap == KP_WRAP_NONE) { kp_sha1(raw, n, out); return KP_OK; } /* no copy needed */
    rc = unwrap(R, v, raw, n, &u);
    if (rc != KP_OK) return rc;
    kp_sha1(u.data, u.size, out);
    kp_buf_free(&u);
    return KP_OK;
}

static int find_orig(const kp_file *f, const uint8_t sha[20])
{
    size_t i;
    for (i = 0; i < f->variant_count; i++)
        if (!memcmp(f->variants[i].orig_sha1, sha, 20)) return (int)i;
    return -1;
}

/* ---------------------------------------------------------------- classification */

typedef struct {
    kp_state st;
    int vi;          /* matching variant (ORIGINAL / PATCHED / OLD_PATCH), else -1 */
    int need_key;    /* a bfttf variant could not be checked */
    int read_error;  /* P exists but could not be read */
    int nomem;       /* ... or not unpacked, for lack of memory: the state is not known */
    kp_buf raw;      /* contents of P when it exists */
    uint8_t sha[20]; /* raw sha1 of P */
    uint8_t usha[20]; /* unpacked sha1 of P (PATCHED / OLD_PATCH) */
} classif;

static const char *read_why(const classif *c) { return c->nomem ? "out of memory while checking; file unchanged" : "cannot read file"; }

/* is sha (unpacked) what this package, or a version it updates, makes from variant v's original? */
static int variant_makes(const kp_variant *v, const uint8_t sha[20])
{
    size_t j;
    if (!memcmp(v->result_sha1, sha, 20)) return 1;
    for (j = 0; j < v->prev_count; j++)
        if (!memcmp(v->prev_result_sha1[j], sha, 20)) return 1;
    return 0;
}

static void classify(run *R, const kp_file *f, const fpaths *fp, classif *c)
{
    size_t i, j;
    uint8_t (*us)[20];
    int *urc;
    int rc = KP_OK, old = -1;
    memset(c, 0, sizeof *c);
    kp_buf_init(&c->raw);
    c->vi = -1;
    c->st = KP_ST_MISSING;
    i = (size_t)kp_path_exists(fp->p);
    if (i == 0) return;
    c->st = KP_ST_UNKNOWN;
    if (i != 1 || (rc = kp_read_file(fp->p, &c->raw)) != KP_OK) { c->read_error = 1; c->nomem = i == 1 && rc == KP_E_NOMEM; return; }
    kp_sha1(c->raw.data, c->raw.size, c->sha);
    if ((c->vi = find_orig(f, c->sha)) >= 0) { c->st = KP_ST_ORIGINAL; return; }

    us = (uint8_t (*)[20])malloc(f->variant_count * 20);
    urc = (int *)malloc(f->variant_count * sizeof(int));
    if (!us || !urc) { free(us); free(urc); c->read_error = c->nomem = 1; return; }
    for (i = 0; i < f->variant_count; i++) {
        const kp_variant *v = &f->variants[i];
        /* variants with the same wrap share one unwrap */
        for (j = 0; j < i; j++)
            if (f->variants[j].wrap == v->wrap && f->variants[j].wrap_arg == v->wrap_arg) break;
        if (j < i) { urc[i] = urc[j]; memcpy(us[i], us[j], 20); }
        else urc[i] = unwrapped_sha1(R, v, c->raw.data, c->raw.size, us[i]);
        if (urc[i] == NEED_KEY) c->need_key = 1;
        if (urc[i] == KP_E_NOMEM) c->nomem = 1;
        if (urc[i] != KP_OK) continue;
        if (!memcmp(us[i], v->result_sha1, 20)) { c->st = KP_ST_PATCHED; c->vi = (int)i; break; }
        for (j = 0; j < v->prev_count && old < 0; j++)
            if (!memcmp(us[i], v->prev_result_sha1[j], 20)) old = (int)i;
    }
    if (c->st != KP_ST_PATCHED && old >= 0) { c->st = KP_ST_OLD_PATCH; c->vi = old; }
    if (c->st == KP_ST_UNKNOWN && c->nomem) c->read_error = 1; /* not "unknown": we could not look */
    if (c->vi >= 0) memcpy(c->usha, us[c->vi], 20);
    free(us); free(urc);
}

/* ---------------------------------------------------------------- file replacement */

/* replace P by `data` through P.kptmp / P.kpold. Returns KP_OK, or an error with *why set and the
 * live file unchanged (unless *why says it was left as .kpold). *note gets a non-fatal remark. */
static int replace_file(run *R, const fpaths *fp, const uint8_t *data, size_t n, const char **why, const char **note)
{
    uint8_t want[20], got[20];
    uint64_t gotn = 0;
    *why = ""; *note = ""; R->owner[0] = '\0';
    if (kp_path_exists(fp->pold) || kp_path_exists(fp->ptmp) == 2) { *why = "leftover .kpold/.kptmp could not be cleared"; return KP_E_IO; }
    if (kp_write_file(fp->ptmp, data, n) != KP_OK) { kp_remove(fp->ptmp); *why = "cannot write temp file (file unchanged)"; return KP_E_IO; }
    kp_sha1(data, n, want);
    if (kp_sha1_file(fp->ptmp, got, &gotn) != KP_OK || gotn != (uint64_t)n || memcmp(want, got, 20) != 0) {
        kp_remove(fp->ptmp);
        *why = "temp file read-back mismatch (file unchanged)";
        return KP_E_HASH;
    }
    /* a new file gets the installer's default permissions; other system titles must still be able to read it */
    if (kp_copy_mode(fp->p, fp->ptmp) != KP_OK) { kp_remove(fp->ptmp); *why = "cannot keep the file permissions (file unchanged)"; return KP_E_IO; }
    if (R->o->keep_owner && R->o->keep_owner(R->o->ctx, fp->p, fp->ptmp, R->owner, sizeof(R->owner)) != 0) {
        kp_remove(fp->ptmp);
        snprintf(R->owner + strlen(R->owner), sizeof(R->owner) - strlen(R->owner), "%scannot keep the owner (file unchanged)", R->owner[0] ? ": " : "");
        *why = R->owner;
        return KP_E_IO;
    }
    if (kp_rename(fp->p, fp->pold) != KP_OK) { kp_remove(fp->ptmp); *why = "cannot rename file to .kpold (file unchanged)"; return KP_E_IO; }
    if (kp_rename(fp->ptmp, fp->p) != KP_OK) {
        if (kp_rename(fp->pold, fp->p) != KP_OK) { *why = "rename failed; original kept as .kpold, run again to recover"; return KP_E_IO; }
        kp_remove(fp->ptmp);
        *why = "cannot rename temp file into place (file unchanged)";
        return KP_E_IO;
    }
    if (kp_remove(fp->pold) != KP_OK) *note = " (could not remove .kpold; removed on next run)";
    return KP_OK;
}

/* make sure B/P holds `orig` (sha1 = orig_sha1). 0 ok, else SKIP_BACKUP reason in *why */
static int ensure_backup(const fpaths *fp, const uint8_t *orig, size_t n, const uint8_t orig_sha1[20], const char **why)
{
    uint8_t got[20];
    uint64_t gotn = 0;
    int e = kp_path_exists(fp->b);
    if (e == 1) {
        if (kp_sha1_file(fp->b, got, NULL) != KP_OK) { *why = "cannot read existing backup"; return -1; }
        if (memcmp(got, orig_sha1, 20) != 0) { *why = "existing backup differs from the original; not overwritten"; return -1; }
        return 0;
    }
    if (e == 2) { *why = "backup path is a folder"; return -1; }
    if (kp_mkdirs_for(fp->b) != KP_OK) { *why = "cannot create backup folder"; return -1; }
    if (kp_path_exists(fp->btmp) == 2) { *why = "backup temp path is a folder"; return -1; }
    if (kp_write_file(fp->btmp, orig, n) != KP_OK) { kp_remove(fp->btmp); *why = "cannot write backup"; return -1; }
    if (kp_sha1_file(fp->btmp, got, &gotn) != KP_OK || gotn != (uint64_t)n || memcmp(got, orig_sha1, 20) != 0) {
        kp_remove(fp->btmp);
        *why = "backup read-back mismatch";
        return -1;
    }
    if (kp_rename(fp->btmp, fp->b) != KP_OK) { kp_remove(fp->btmp); *why = "cannot rename backup into place"; return -1; }
    return 0;
}

/* ---------------------------------------------------------------- per-file operations */

static int read_ref(run *R, const kp_ref *ref, kp_buf *out)
{
    char *p;
    uint8_t sha[20];
    int pass;
    for (pass = 0; pass < 2; pass++) {
        const char *root = pass ? R->o->backup_root : R->o->mlc_root;
        if (!root || !*root) continue;
        if (!(p = kp_path_join(root, ref->path, NULL))) return KP_E_NOMEM;
        if (kp_read_file(p, out) == KP_OK) {
            kp_sha1(out->data, out->size, sha);
            if (!memcmp(sha, ref->sha1, 20)) { free(p); return KP_OK; }
            kp_buf_free(out);
        }
        free(p);
    }
    return KP_E_HASH;
}

/* compute the wrapped result of variant v from the raw original; emits FAILED/SKIP_KEY itself */
static int build_result(run *R, size_t idx, const kp_file *f, const kp_variant *v, kp_state st,
                        const uint8_t *orig, size_t orig_n, kp_buf *packed)
{
    kp_buf diff, unpacked, result, check;
    kp_buf *refs = NULL;
    const uint8_t **srcs = NULL;
    size_t *lens = NULL, i, nref = v->ref_count;
    uint8_t sha[20];
    char *dpath;
    int rc, ret = -1;

    kp_buf_init(packed); kp_buf_init(&diff); kp_buf_init(&unpacked); kp_buf_init(&result); kp_buf_init(&check);
    if (!(dpath = kp_path_join(R->o->pkg_dir, v->diff, NULL))) { emit(R, KP_EV_FAILED, st, idx, f->path, "out of memory"); return -1; }
    rc = kp_read_file(dpath, &diff);
    free(dpath);
    if (rc != KP_OK) { emit(R, KP_EV_FAILED, st, idx, f->path, "cannot read diff %s", v->diff); goto out; }
    kp_sha1(diff.data, diff.size, sha);
    if (memcmp(sha, v->diff_sha1, 20) != 0) { emit(R, KP_EV_FAILED, st, idx, f->path, "diff %s hash mismatch (damaged package?)", v->diff); goto out; }

    refs = (kp_buf *)calloc(nref + 1, sizeof(kp_buf));
    srcs = (const uint8_t **)calloc(nref + 1, sizeof(*srcs));
    lens = (size_t *)calloc(nref + 1, sizeof(size_t));
    if (!refs || !srcs || !lens) { emit(R, KP_EV_FAILED, st, idx, f->path, "out of memory"); goto out; }
    for (i = 0; i < nref; i++) {
        if (read_ref(R, &v->refs[i], &refs[i]) != KP_OK) {
            emit(R, KP_EV_FAILED, st, idx, f->path, "reference %s not found with the expected hash", v->refs[i].path);
            goto out;
        }
        srcs[i + 1] = refs[i].data; lens[i + 1] = refs[i].size;
    }

    rc = unwrap(R, v, orig, orig_n, &unpacked);
    if (rc == NEED_KEY) { emit(R, KP_EV_SKIP_KEY, st, idx, f->path, "bfttf key file missing or malformed"); goto out; }
    if (rc != KP_OK) { emit(R, KP_EV_FAILED, st, idx, f->path, "cannot unpack original: %s", kp_strerror(rc)); goto out; }
    kp_sha1(unpacked.data, unpacked.size, sha);
    if (memcmp(sha, v->unpacked_orig_sha1, 20) != 0) { emit(R, KP_EV_FAILED, st, idx, f->path, "unpacked original hash mismatch"); goto out; }

    srcs[0] = unpacked.data; lens[0] = unpacked.size;
    rc = kp_diff_apply(diff.data, diff.size, srcs, lens, nref + 1, &result);
    if (rc != KP_OK) { emit(R, KP_EV_FAILED, st, idx, f->path, "diff apply failed: %s", kp_strerror(rc)); goto out; }
    kp_buf_free(&unpacked); kp_buf_free(&diff);
    for (i = 0; i < nref; i++) kp_buf_free(&refs[i]);
    kp_sha1(result.data, result.size, sha);
    if ((uint64_t)result.size != v->result_size || memcmp(sha, v->result_sha1, 20) != 0) {
        emit(R, KP_EV_FAILED, st, idx, f->path, "result hash mismatch");
        goto out;
    }

    rc = rewrap(R, v, result.data, result.size, packed);
    if (rc != KP_OK) { emit(R, KP_EV_FAILED, st, idx, f->path, "cannot repack result: %s", kp_strerror(rc)); goto out; }
    kp_buf_free(&result);
    rc = unwrap(R, v, packed->data, packed->size, &check);
    if (rc == KP_OK) kp_sha1(check.data, check.size, sha);
    if (rc != KP_OK || memcmp(sha, v->result_sha1, 20) != 0) {
        emit(R, KP_EV_FAILED, st, idx, f->path, "repacked result does not unpack to the expected hash");
        goto out;
    }
    ret = 0;
out:
    if (ret != 0) kp_buf_free(packed);
    kp_buf_free(&diff); kp_buf_free(&unpacked); kp_buf_free(&result); kp_buf_free(&check);
    if (refs) for (i = 0; i < nref; i++) kp_buf_free(&refs[i]);
    free(refs); free(srcs); free(lens);
    return ret;
}

/* what kp_apply would do with one file */
typedef struct {
    fpaths fp;
    classif c;
    kp_buf backup;
    const kp_variant *v;
    const uint8_t *orig; size_t orig_n; /* the original: in c.raw, or in backup for an update */
    int update;
} plan;

static void plan_free(plan *p) { kp_buf_free(&p->c.raw); kp_buf_free(&p->backup); paths_free(&p->fp); }

/* 1: to be installed, plan filled in. 0: nothing to do or not possible, said by an event. Writes nothing.
 * The caller calls plan_free either way. */
static int plan_one(run *R, size_t idx, const kp_file *f, plan *p)
{
    classif *c = &p->c;
    uint8_t sha[20];
    int w, e;

    memset(p, 0, sizeof *p);
    kp_buf_init(&p->backup); kp_buf_init(&c->raw);
    if (paths_make(R, f->path, &p->fp) != KP_OK) { emit(R, KP_EV_FAILED, KP_ST_UNKNOWN, idx, f->path, "out of memory"); return 0; }
    classify(R, f, &p->fp, c);
    R->r->state_count[c->st]++;
    if (c->read_error) { emit(R, KP_EV_FAILED, c->st, idx, f->path, "%s", read_why(c)); return 0; }
    switch (c->st) {
    case KP_ST_MISSING: if (!R->checking) emit(R, KP_EV_MISSING, c->st, idx, f->path, ""); return 0;
    case KP_ST_PATCHED: if (!R->checking) emit(R, KP_EV_ALREADY, c->st, idx, f->path, ""); return 0;
    case KP_ST_UNKNOWN:
        if (c->need_key) emit(R, KP_EV_SKIP_KEY, c->st, idx, f->path, "bfttf key file missing or malformed");
        else emit(R, KP_EV_SKIP_MISMATCH, c->st, idx, f->path, "file is neither the original nor a known patch; left untouched");
        return 0;
    case KP_ST_ORIGINAL:
        p->v = &f->variants[c->vi];
        p->orig = c->raw.data; p->orig_n = c->raw.size;
        break;
    case KP_ST_OLD_PATCH:
        if (!p->fp.b || kp_read_file(p->fp.b, &p->backup) != KP_OK) {
            emit(R, KP_EV_SKIP_BACKUP, c->st, idx, f->path, "older patch found but no backup of the original");
            return 0;
        }
        kp_sha1(p->backup.data, p->backup.size, sha);
        if ((w = find_orig(f, sha)) < 0) {
            emit(R, KP_EV_SKIP_BACKUP, c->st, idx, f->path, "older patch found but the backup is not a known original");
            return 0;
        }
        if (!variant_makes(&f->variants[w], c->usha)) {
            emit(R, KP_EV_SKIP_BACKUP, c->st, idx, f->path, "backup belongs to another system version of this file");
            return 0;
        }
        p->v = &f->variants[w];
        p->orig = p->backup.data; p->orig_n = p->backup.size;
        p->update = 1;
        break;
    }
    if (!p->fp.b) { emit(R, KP_EV_SKIP_BACKUP, c->st, idx, f->path, "no backup folder given"); return 0; }
    if (!p->update) {
        /* refuse early when a foreign backup is in the way, before doing any work */
        e = kp_path_exists(p->fp.b);
        if (e == 2) { emit(R, KP_EV_SKIP_BACKUP, c->st, idx, f->path, "backup path is a folder"); return 0; }
        if (e == 1 && (kp_sha1_file(p->fp.b, sha, NULL) != KP_OK || memcmp(sha, p->v->orig_sha1, 20) != 0)) {
            emit(R, KP_EV_SKIP_BACKUP, c->st, idx, f->path, "existing backup differs from the original; not overwritten");
            return 0;
        }
    }
    return 1;
}

static void apply_one(run *R, size_t idx, const kp_file *f)
{
    plan p;
    kp_buf packed;
    const char *why = "", *note = "";

    kp_buf_init(&packed);
    if (!plan_one(R, idx, f, &p)) goto out;
    if (build_result(R, idx, f, p.v, p.c.st, p.orig, p.orig_n, &packed) != 0) goto out;
    if (R->o->dry_run) {
        emit(R, p.update ? KP_EV_UPDATED : KP_EV_APPLIED, p.c.st, idx, f->path, "dry run: would %s", p.update ? "update" : "apply");
        goto out;
    }
    if (ensure_backup(&p.fp, p.orig, p.orig_n, p.v->orig_sha1, &why) != 0) { emit(R, KP_EV_SKIP_BACKUP, p.c.st, idx, f->path, "%s", why); goto out; }
    kp_buf_free(&p.c.raw); kp_buf_free(&p.backup); /* orig is no longer needed */
    if (replace_file(R, &p.fp, packed.data, packed.size, &why, &note) != KP_OK) { emit(R, KP_EV_FAILED, p.c.st, idx, f->path, "%s", why); goto out; }
    emit(R, p.update ? KP_EV_UPDATED : KP_EV_APPLIED, p.c.st, idx, f->path, "%s%s", R->owner, *note && !R->owner[0] ? note + 1 : note);
out:
    kp_buf_free(&packed);
    plan_free(&p);
}

/* ---------------------------------------------------------------- the check before kp_apply */

/* shared system font: Korean texts are unreadable without the one of the package */
static int is_font(const kp_file *f) { return !strcmp(f->path, "sys/title/0005001b/10042400/content/CafeStd.ttf"); }

/* About how big the new file will be, on the safe side. The manifest has no packed size, and the worst
 * case of a Yaz0 file (9/8 of the unpacked size) would refuse consoles with plenty of space, so: size of
 * the file now, plus what the contents grow by, plus 1/8 for a weaker compressor; never above the worst case. */
static uint64_t new_size(const kp_variant *v, const uint8_t *raw, size_t n)
{
    uint64_t top = v->result_size + v->result_size / 8 + 64, est, unpacked;
    if (v->wrap == KP_WRAP_NONE) return v->result_size;
    if (v->wrap == KP_WRAP_YAZ0 && n >= 16) unpacked = kp_rd32be(raw + 4);
    else if (v->wrap == KP_WRAP_SZLIB && n >= 4) unpacked = kp_rd32be(raw);
    else return top;
    est = (uint64_t)n + n / 8 + 64;
    if (v->result_size > unpacked) est += (v->result_size - unpacked) + (v->result_size - unpacked) / 8;
    return est < top ? est : top;
}

#define SPACE_RESERVE ((uint64_t)1024 * 1024)
#define CLUSTER(n) (((uint64_t)(n) + 65535) & ~(uint64_t)65535) /* files fill whole clusters (FAT32: up to 64 KiB) */

typedef struct { uint64_t free[2], need[2], grown; int known[2]; } space;

static void check_one(run *R, size_t idx, const kp_file *f, space *sp)
{
    plan p;
    char *dpath;
    uint8_t sha[20];
    size_t i;
    kp_buf b;
    int rc;

    if (!plan_one(R, idx, f, &p)) {
        if (is_font(f) && p.c.st == KP_ST_MISSING && !p.c.read_error && p.fp.p)
            emit(R, KP_EV_FAILED, KP_ST_MISSING, idx, f->path, "the system font is not there; Korean text would be unreadable");
        goto out;
    }
    if (!R->o->dry_run && (kp_path_exists(p.fp.pold) || kp_path_exists(p.fp.ptmp) == 2)) {
        emit(R, KP_EV_FAILED, p.c.st, idx, f->path, "leftover .kpold/.kptmp could not be cleared");
        goto out;
    }
    if (p.v->wrap == KP_WRAP_BFTTF && (load_key(R), R->key_state != 1)) {
        emit(R, KP_EV_SKIP_KEY, p.c.st, idx, f->path, "bfttf key file missing or malformed");
        goto out;
    }
    if (!(dpath = kp_path_join(R->o->pkg_dir, p.v->diff, NULL))) { emit(R, KP_EV_FAILED, p.c.st, idx, f->path, "out of memory"); goto out; }
    rc = kp_sha1_file(dpath, sha, NULL);
    free(dpath);
    if (rc != KP_OK) { emit(R, KP_EV_FAILED, p.c.st, idx, f->path, "cannot read diff %s", p.v->diff); goto out; }
    if (memcmp(sha, p.v->diff_sha1, 20) != 0) { emit(R, KP_EV_FAILED, p.c.st, idx, f->path, "diff %s hash mismatch (damaged package?)", p.v->diff); goto out; }
    for (i = 0; i < p.v->ref_count; i++) {
        if (read_ref(R, &p.v->refs[i], &b) != KP_OK) {
            emit(R, KP_EV_FAILED, p.c.st, idx, f->path, "reference %s not found with the expected hash", p.v->refs[i].path);
            goto out;
        }
        kp_buf_free(&b);
    }
    /* space: the backups add up; on the system storage the old file stays until the new one is complete */
    {
        uint64_t n = new_size(p.v, p.c.raw.data, p.c.raw.size), peak = sp->grown + CLUSTER(n);
        if (kp_path_exists(p.fp.b) != 1) sp->need[0] += CLUSTER(p.orig_n);
        if (peak > sp->need[1]) sp->need[1] = peak;
        if (n > p.c.raw.size) sp->grown += CLUSTER(n - p.c.raw.size);
    }
    emit(R, KP_EV_CHECK, p.c.st, idx, f->path, "");
out:
    plan_free(&p);
}

/* index of the i-th file to work on: the font first, then manifest order (older packages list it later) */
static size_t in_order(size_t font, size_t i) { return i == 0 ? font : i <= font ? i - 1 : i; }

/* nothing but reading. KP_E_NOTREADY when any file (or the recovery before) had a problem */
static int preflight(run *R, size_t font)
{
    const kp_manifest *m = R->m;
    kp_report *r = R->r;
    space sp;
    size_t i, idx;
    int k;
    memset(&sp, 0, sizeof sp);
    for (k = 0; k < 2; k++)
        sp.known[k] = R->o->free_space && R->o->free_space(R->o->ctx, k, &sp.free[k]) == 0;
    R->checking = 1;
    for (i = 0; i < m->file_count; i++) { idx = in_order(font, i); check_one(R, idx, &m->files[idx], &sp); }
    R->checking = 0;
    for (k = 0; k < 2; k++)
        if (sp.known[k] && sp.need[k] && sp.need[k] + SPACE_RESERVE > sp.free[k])
            emit(R, KP_EV_FAILED, KP_ST_UNKNOWN, font, m->files[font].path, "not enough space on the %s: about %u MB needed, %u MB free",
                 k ? "system storage" : "SD card (backup)", (unsigned)((sp.need[k] + SPACE_RESERVE + 1048575) >> 20), (unsigned)(sp.free[k] >> 20));
    if (r->failed || r->skipped) return KP_E_NOTREADY;
    memset(r->state_count, 0, sizeof r->state_count); /* counted again while installing */
    return KP_OK;
}

static void restore_one(run *R, size_t idx, const kp_file *f)
{
    fpaths fp;
    classif c;
    kp_buf backup;
    uint8_t bsha[20];
    const char *why = "", *note = "";

    kp_buf_init(&backup);
    if (paths_make(R, f->path, &fp) != KP_OK) { emit(R, KP_EV_FAILED, KP_ST_UNKNOWN, idx, f->path, "out of memory"); return; }
    classify(R, f, &fp, &c);
    R->r->state_count[c.st]++;
    if (c.read_error) { emit(R, KP_EV_FAILED, c.st, idx, f->path, "%s", read_why(&c)); goto out; }
    if (c.st == KP_ST_MISSING) { emit(R, KP_EV_MISSING, c.st, idx, f->path, ""); goto out; }
    if (!fp.b || kp_path_exists(fp.b) != 1) {
        if (c.st == KP_ST_ORIGINAL) emit(R, KP_EV_ALREADY_ORIGINAL, c.st, idx, f->path, "no backup, file is an original");
        else emit(R, KP_EV_SKIP_BACKUP, c.st, idx, f->path, "no backup");
        goto out;
    }
    if (kp_read_file(fp.b, &backup) != KP_OK) { emit(R, KP_EV_SKIP_BACKUP, c.st, idx, f->path, "cannot read backup"); goto out; }
    kp_sha1(backup.data, backup.size, bsha);
    if (find_orig(f, bsha) < 0) { emit(R, KP_EV_SKIP_BACKUP, c.st, idx, f->path, "backup is not a known original"); goto out; }
    if (!memcmp(bsha, c.sha, 20)) { emit(R, KP_EV_ALREADY_ORIGINAL, c.st, idx, f->path, ""); goto out; }
    if (c.st == KP_ST_ORIGINAL) { emit(R, KP_EV_ALREADY_ORIGINAL, c.st, idx, f->path, "file is an original (differs from the backup); left untouched"); goto out; }
    if (c.st == KP_ST_UNKNOWN) {
        /* never put an old backup over a file we do not recognise (e.g. after a system update) */
        if (c.need_key) emit(R, KP_EV_SKIP_KEY, c.st, idx, f->path, "bfttf key file missing or malformed");
        else emit(R, KP_EV_SKIP_MISMATCH, c.st, idx, f->path, "file is not a known patch result; left untouched");
        goto out;
    }
    if (!variant_makes(&f->variants[find_orig(f, bsha)], c.usha)) {
        emit(R, KP_EV_SKIP_BACKUP, c.st, idx, f->path, "backup belongs to another system version of this file");
        goto out;
    }
    if (R->o->dry_run) { emit(R, KP_EV_RESTORED, c.st, idx, f->path, "dry run: would restore"); goto out; }
    kp_buf_free(&c.raw);
    if (replace_file(R, &fp, backup.data, backup.size, &why, &note) != KP_OK) { emit(R, KP_EV_FAILED, c.st, idx, f->path, "%s", why); goto out; }
    emit(R, KP_EV_RESTORED, c.st, idx, f->path, "%s%s", R->owner, *note && !R->owner[0] ? note + 1 : note);
out:
    kp_buf_free(&c.raw); kp_buf_free(&backup);
    paths_free(&fp);
}

/* does `data` (a leftover P.kptmp) equal a known original or a known result of this file? */
static int tmp_is_known(run *R, const kp_file *f, const uint8_t *data, size_t n)
{
    uint8_t sha[20];
    size_t i;
    kp_sha1(data, n, sha);
    if (find_orig(f, sha) >= 0) return 1;
    for (i = 0; i < f->variant_count; i++)
        if (unwrapped_sha1(R, &f->variants[i], data, n, sha) == KP_OK && !memcmp(sha, f->variants[i].result_sha1, 20))
            return 1;
    return 0;
}

/* 1: the file at `path` is a known original, result or older result; 0: it is none of them (damaged,
 * unreadable, foreign); -1: could not tell (no memory, no key) */
static int file_known(run *R, const kp_file *f, const char *path)
{
    fpaths fp;
    classif c;
    int known;
    memset(&fp, 0, sizeof fp);
    fp.p = (char *)path; /* classify only reads fp.p */
    classify(R, f, &fp, &c);
    known = c.st != KP_ST_UNKNOWN ? 1 : c.nomem || c.need_key ? -1 : 0;
    kp_buf_free(&c.raw);
    return known;
}

static void recover_one(run *R, size_t idx, const kp_file *f)
{
    fpaths fp;
    int eP, eOld, eTmp, knownP, dry = R->o->dry_run;
    const kp_state st = KP_ST_UNKNOWN;

    if (paths_make(R, f->path, &fp) != KP_OK) { emit(R, KP_EV_FAILED, st, idx, f->path, "out of memory"); return; }
    eP = kp_path_exists(fp.p) == 1;
    eOld = kp_path_exists(fp.pold) == 1;
    eTmp = kp_path_exists(fp.ptmp) == 1;

    if (!eP && eOld) { /* interrupted between "P -> P.kpold" and "P.kptmp -> P": undo */
        if (dry) emit(R, KP_EV_RECOVERED, st, idx, f->path, "dry run: would move .kpold back");
        else if (kp_rename(fp.pold, fp.p) != KP_OK) emit(R, KP_EV_FAILED, st, idx, f->path, "cannot move .kpold back into place");
        else { emit(R, KP_EV_RECOVERED, st, idx, f->path, "interrupted replace undone (.kpold moved back)"); eP = 1; eOld = 0; }
    }
    if (eP && eOld && (knownP = file_known(R, f, fp.p)) != 1) {
        /* the new file did not survive (data lost in a power cut). .kpold is the last good copy on the
         * console: put it back when it is recognised, and never delete it otherwise */
        if (knownP < 0 || file_known(R, f, fp.pold) != 1) {
            emit(R, KP_EV_FAILED, st, idx, f->path, knownP < 0 ? "could not check the file (memory or key); .kpold kept" : "file not recognised; .kpold kept, nothing changed");
            paths_free(&fp);
            return;
        }
        if (dry) emit(R, KP_EV_RECOVERED, st, idx, f->path, "dry run: would put .kpold back over a damaged file");
        else if ((eTmp && kp_remove(fp.ptmp) != KP_OK) || kp_rename(fp.p, fp.ptmp) != KP_OK)
            emit(R, KP_EV_FAILED, st, idx, f->path, "damaged file could not be moved away; .kpold kept");
        else if (kp_rename(fp.pold, fp.p) != KP_OK)
            emit(R, KP_EV_FAILED, st, idx, f->path, "cannot move .kpold back into place; run again");
        else {
            emit(R, KP_EV_RECOVERED, st, idx, f->path, "damaged file replaced by .kpold");
            (void)kp_remove(fp.ptmp);
        }
        eOld = eTmp = 0;
    }
    if (eP && eOld) { /* replace finished, only the cleanup is missing */
        if (dry) emit(R, KP_EV_RECOVERED, st, idx, f->path, "dry run: would remove .kpold");
        else if (kp_remove(fp.pold) != KP_OK) emit(R, KP_EV_FAILED, st, idx, f->path, "cannot remove leftover .kpold");
        else emit(R, KP_EV_RECOVERED, st, idx, f->path, "removed leftover .kpold");
    }
    if (eP && eTmp) { /* unfinished new contents; P is intact */
        if (dry) emit(R, KP_EV_RECOVERED, st, idx, f->path, "dry run: would remove .kptmp");
        else if (kp_remove(fp.ptmp) != KP_OK) emit(R, KP_EV_FAILED, st, idx, f->path, "cannot remove leftover .kptmp");
        else emit(R, KP_EV_RECOVERED, st, idx, f->path, "removed unfinished .kptmp");
    }
    if (!eP && !eOld && eTmp) { /* only the temp file is left: keep it if it is complete, else use the backup */
        kp_buf t, b;
        uint8_t sha[20];
        int done = 0;
        kp_buf_init(&b);
        if (kp_read_file(fp.ptmp, &t) == KP_OK && tmp_is_known(R, f, t.data, t.size)) {
            if (dry) emit(R, KP_EV_RECOVERED, st, idx, f->path, "dry run: would move verified .kptmp into place");
            else if (kp_rename(fp.ptmp, fp.p) != KP_OK) emit(R, KP_EV_FAILED, st, idx, f->path, "cannot move .kptmp into place");
            else emit(R, KP_EV_RECOVERED, st, idx, f->path, "verified .kptmp moved into place");
            done = 1;
        }
        kp_buf_free(&t);
        if (!done && fp.b && kp_read_file(fp.b, &b) == KP_OK && (kp_sha1(b.data, b.size, sha), find_orig(f, sha) >= 0)) {
            if (dry) emit(R, KP_EV_RECOVERED, st, idx, f->path, "dry run: would restore from backup");
            else {
                /* P is absent, so overwrite P.kptmp in place (never remove it first: a power cut right
                 * after a remove would leave no trace that P is missing) and rename it to P */
                uint8_t got[20];
                uint64_t gotn = 0;
                const char *why = NULL;
                if (kp_write_file(fp.ptmp, b.data, b.size) != KP_OK ||
                    kp_sha1_file(fp.ptmp, got, &gotn) != KP_OK || gotn != (uint64_t)b.size || memcmp(got, sha, 20) != 0)
                    why = "cannot write backup copy (.kptmp kept; run again)"; /* .kptmp stays as the marker */
                else if (kp_rename(fp.ptmp, fp.p) != KP_OK)
                    why = "cannot move backup copy into place";
                if (why) emit(R, KP_EV_FAILED, st, idx, f->path, "%s", why);
                else emit(R, KP_EV_RECOVERED, st, idx, f->path, "damaged .kptmp replaced by the backup");
            }
            done = 1;
        }
        kp_buf_free(&b);
        if (!done) emit(R, KP_EV_FAILED, st, idx, f->path, "file missing, .kptmp unverified and no usable backup; left as is");
    }
    if (fp.btmp && kp_path_exists(fp.btmp) == 1) { /* unfinished backup write */
        if (dry) emit(R, KP_EV_RECOVERED, st, idx, f->path, "dry run: would remove unfinished backup .kptmp");
        else if (kp_remove(fp.btmp) != KP_OK) emit(R, KP_EV_FAILED, st, idx, f->path, "cannot remove unfinished backup .kptmp");
        else emit(R, KP_EV_RECOVERED, st, idx, f->path, "removed unfinished backup .kptmp");
    }
    paths_free(&fp);
}

static void status_one(run *R, size_t idx, const kp_file *f)
{
    fpaths fp;
    classif c;
    const char *extra;
    int left;
    if (paths_make(R, f->path, &fp) != KP_OK) { emit(R, KP_EV_FAILED, KP_ST_UNKNOWN, idx, f->path, "out of memory"); return; }
    classify(R, f, &fp, &c);
    R->r->state_count[c.st]++;
    left = kp_path_exists(fp.ptmp) || kp_path_exists(fp.pold);
    if (left) R->r->leftovers++;
    extra = left ? "leftovers of an interrupted run present" : "";
    if (c.read_error) emit(R, KP_EV_FAILED, c.st, idx, f->path, "%s", read_why(&c));
    else if (c.st == KP_ST_UNKNOWN && c.need_key) emit(R, KP_EV_STATUS, c.st, idx, f->path, "bfttf key needed to check%s%s", *extra ? "; " : "", extra);
    else emit(R, KP_EV_STATUS, c.st, idx, f->path, "%s", extra);
    kp_buf_free(&c.raw);
    paths_free(&fp);
}

/* ---------------------------------------------------------------- entry points */

typedef void (*per_file_fn)(run *R, size_t idx, const kp_file *f);

/* B/P must never be P (a backup "made" over the live file would be replaced by the patch):
 * a backup root equal to the mlc root or inside it is refused. Plain string check; the PC CLI
 * also compares resolved paths. */
#define IS_SEP(c) ((c) == '/' || (c) == '\\') /* '\\' for Windows paths given to the PC CLI */
int kp_roots_overlap(const char *mlc, const char *bak)
{
    size_t lm = strlen(mlc), lb = strlen(bak);
    while (lm > 1 && IS_SEP(mlc[lm - 1])) lm--;
    while (lb > 1 && IS_SEP(bak[lb - 1])) lb--;
    if (lb < lm || strncmp(mlc, bak, lm) != 0) return 0;
    return lb == lm || IS_SEP(bak[lm]) || mlc[lm - 1] == ':' || IS_SEP(mlc[lm - 1]);
}

static int run_all(const kp_options *o, const kp_manifest *m, kp_report *r, const char *op, int recover_first, per_file_fn fn)
{
    run R;
    kp_report local;
    size_t i, idx, font = 0;
    int rc = KP_OK, install = fn == apply_one;
    char line[256];
    if (!o || !m || !o->mlc_root || !*o->mlc_root || !o->pkg_dir || !*o->pkg_dir) return KP_E_ARG;
    if (o->backup_root && *o->backup_root && kp_roots_overlap(o->mlc_root, o->backup_root)) return KP_E_ARG;
    if (!r) r = &local;
    memset(r, 0, sizeof *r);
    r->total = m->file_count;
    memset(&R, 0, sizeof R);
    R.o = o; R.m = m; R.r = r; R.op = op;
    snprintf(line, sizeof line, "start %s %s, %u files", m->package ? m->package : "", m->version ? m->version : "",
             (unsigned)m->file_count);
    log_line(&R, line);
    if (recover_first) {
        R.op = "recover";
        for (i = 0; i < m->file_count; i++) recover_one(&R, i, &m->files[i]);
        R.op = op;
    }
    if (install) {
        for (i = 0; i < m->file_count; i++) if (is_font(&m->files[i])) font = i;
        if (!o->partial && m->file_count) rc = preflight(&R, font);
    }
    if (fn && rc == KP_OK) for (i = 0; i < m->file_count; i++) {
        idx = in_order(font, i);
        if (fn != status_one) emit(&R, KP_EV_BEGIN, KP_ST_UNKNOWN, idx, m->files[idx].path, NULL);
        fn(&R, idx, &m->files[idx]);
        if (install && i == 0 && is_font(&m->files[idx]) &&
            R.last != KP_EV_APPLIED && R.last != KP_EV_UPDATED && R.last != KP_EV_ALREADY) { rc = KP_E_FONT; break; }
    }
    if (rc != KP_OK) { snprintf(line, sizeof line, "stopped: %s", kp_strerror(rc)); log_line(&R, line); }
    snprintf(line, sizeof line,
             "done applied=%u updated=%u already=%u restored=%u already-original=%u missing=%u skipped=%u failed=%u recovered=%u",
             (unsigned)r->applied, (unsigned)r->updated, (unsigned)r->already, (unsigned)r->restored,
             (unsigned)r->already_original, (unsigned)r->missing, (unsigned)r->skipped, (unsigned)r->failed,
             (unsigned)r->recovered);
    log_line(&R, line);
    return rc;
}

int kp_recover(const kp_options *o, const kp_manifest *m, kp_report *r) { return run_all(o, m, r, "recover", 1, NULL); }
int kp_status(const kp_options *o, const kp_manifest *m, kp_report *r) { return run_all(o, m, r, "status", 0, status_one); }
int kp_apply(const kp_options *o, const kp_manifest *m, kp_report *r) { return run_all(o, m, r, "apply", 1, apply_one); }
int kp_restore(const kp_options *o, const kp_manifest *m, kp_report *r) { return run_all(o, m, r, "restore", 1, restore_one); }
