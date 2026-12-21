/* manifest.txt parser (docs/package-format.md, "manifest.txt"). Strict about known keys, silent
 * about unknown ones. Errors carry the 1-based line number. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kp_internal.h"

#define MAXTOK 8

enum {
    F_ORIG = 1 << 0, F_ORIGSIZE = 1 << 1, F_WRAP = 1 << 2, F_UNPACKED = 1 << 3, F_RESULT = 1 << 4,
    F_RESULTSIZE = 1 << 5, F_PACKED = 1 << 6, F_DIFF = 1 << 7, F_DIFFSHA = 1 << 8
};
#define F_REQUIRED (F_ORIG | F_ORIGSIZE | F_WRAP | F_UNPACKED | F_RESULT | F_RESULTSIZE | F_DIFF | F_DIFFSHA)

typedef struct {
    kp_manifest *m;
    char *err; size_t errlen;
    unsigned line;
} parser;

static int fail(parser *p, const char *fmt, ...)
{
    va_list ap;
    if (p->err && p->errlen) {
        int n = snprintf(p->err, p->errlen, "line %u: ", p->line);
        if (n >= 0 && (size_t)n < p->errlen) {
            va_start(ap, fmt);
            vsnprintf(p->err + n, p->errlen - (size_t)n, fmt, ap);
            va_end(ap);
        }
    }
    return KP_E_FORMAT;
}

/* grow *arr (element size es) so that index `count` is valid; new memory is zeroed */
static int grow(void **arr, size_t count, size_t es)
{
    void *n;
    if (count > ((size_t)-1) / es - 1) return KP_E_NOMEM;
    n = realloc(*arr, (count + 1) * es);
    if (!n) return KP_E_NOMEM;
    memset((char *)n + count * es, 0, es);
    *arr = n;
    return KP_OK;
}

static int parse_u64(const char *s, uint64_t max, uint64_t *out)
{
    uint64_t v = 0;
    if (!*s) return -1;
    for (; *s; s++) {
        unsigned d;
        if (*s < '0' || *s > '9') return -1;
        d = (unsigned)(*s - '0');
        if (v > (max - d) / 10) return -1;
        v = v * 10 + d;
    }
    *out = v;
    return 0;
}

static int parse_hex32(const char *s, uint32_t *out)
{
    uint32_t v = 0;
    int i;
    for (i = 0; i < 8; i++) {
        char ch = s[i];
        uint32_t d;
        if (ch >= '0' && ch <= '9') d = (uint32_t)(ch - '0');
        else if (ch >= 'a' && ch <= 'f') d = (uint32_t)(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F') d = (uint32_t)(ch - 'A' + 10);
        else return -1;
        v = (v << 4) | d;
    }
    if (s[8]) return -1;
    *out = v;
    return 0;
}

static int set_str(parser *p, char **dst, const char *v, const char *key)
{
    if (*dst) return fail(p, "duplicate '%s'", key);
    if (!(*dst = kp_strdup(v))) return KP_E_NOMEM;
    return KP_OK;
}

static int is_variant_key(const char *k)
{
    static const char *const keys[] = { "orig-sha1", "orig-size", "wrap", "unpacked-orig-sha1", "result-sha1",
                                        "result-size", "packed-sha1", "diff", "diff-sha1", "ref",
                                        "prev-result-sha1", NULL };
    int i;
    for (i = 0; keys[i]; i++) if (!strcmp(k, keys[i])) return 1;
    return 0;
}

static int need_args(parser *p, int ntok, int want, const char *key)
{
    if (ntok != want + 1) return fail(p, "'%s' takes %d value%s", key, want, want == 1 ? "" : "s");
    return KP_OK;
}

static int variant_key(parser *p, kp_file *f, kp_variant *v, unsigned *have, char **t, int ntok)
{
    const char *k = t[0];
    int rc;
    uint64_t u;
    if (!strcmp(k, "orig-sha1") || !strcmp(k, "unpacked-orig-sha1") || !strcmp(k, "result-sha1") ||
        !strcmp(k, "packed-sha1") || !strcmp(k, "diff-sha1") || !strcmp(k, "prev-result-sha1")) {
        uint8_t d[20];
        unsigned flag = 0;
        if ((rc = need_args(p, ntok, 1, k)) != KP_OK) return rc;
        if (kp_hex_digest(t[1], d) != 0) return fail(p, "'%s' needs 40 hex digits", k);
        if (!strcmp(k, "prev-result-sha1")) {
            if ((rc = grow((void **)&v->prev_result_sha1, v->prev_count, 20)) != KP_OK) return rc;
            memcpy(v->prev_result_sha1[v->prev_count++], d, 20);
            return KP_OK;
        }
        if (!strcmp(k, "orig-sha1")) { flag = F_ORIG; memcpy(v->orig_sha1, d, 20); }
        else if (!strcmp(k, "unpacked-orig-sha1")) { flag = F_UNPACKED; memcpy(v->unpacked_orig_sha1, d, 20); }
        else if (!strcmp(k, "result-sha1")) { flag = F_RESULT; memcpy(v->result_sha1, d, 20); }
        else if (!strcmp(k, "packed-sha1")) { flag = F_PACKED; memcpy(v->packed_sha1, d, 20); v->has_packed_sha1 = 1; }
        else { flag = F_DIFFSHA; memcpy(v->diff_sha1, d, 20); }
        if (*have & flag) return fail(p, "duplicate '%s'", k);
        *have |= flag;
        return KP_OK;
    }
    if (!strcmp(k, "orig-size") || !strcmp(k, "result-size")) {
        int is_orig = k[0] == 'o';
        unsigned flag = is_orig ? F_ORIGSIZE : F_RESULTSIZE;
        if ((rc = need_args(p, ntok, 1, k)) != KP_OK) return rc;
        if (*have & flag) return fail(p, "duplicate '%s'", k);
        if (parse_u64(t[1], is_orig ? (uint64_t)-1 : 0xFFFFFFFFu, &u) != 0) return fail(p, "bad number for '%s'", k);
        if (is_orig) v->orig_size = u; else v->result_size = u;
        *have |= flag;
        return KP_OK;
    }
    if (!strcmp(k, "wrap")) {
        if (*have & F_WRAP) return fail(p, "duplicate 'wrap'");
        if (ntok < 2) return fail(p, "'wrap' needs a kind");
        if (!strcmp(t[1], "none")) {
            if (ntok != 2) return fail(p, "'wrap none' takes no argument");
            v->wrap = KP_WRAP_NONE; v->wrap_arg = 0;
        } else if (!strcmp(t[1], "yaz0")) {
            if (ntok != 3 || parse_u64(t[2], 0xFFFFFFFFu, &u) != 0) return fail(p, "'wrap yaz0' needs a decimal align");
            v->wrap = KP_WRAP_YAZ0; v->wrap_arg = (uint32_t)u;
        } else if (!strcmp(t[1], "zlib") || !strcmp(t[1], "szlib")) {
            if (ntok != 3 || parse_u64(t[2], 9, &u) != 0) return fail(p, "'wrap %s' needs a level 0-9", t[1]);
            v->wrap = t[1][0] == 's' ? KP_WRAP_SZLIB : KP_WRAP_ZLIB; v->wrap_arg = (uint32_t)u;
        } else if (!strcmp(t[1], "bfttf")) {
            uint32_t mg;
            if (ntok != 3 || parse_hex32(t[2], &mg) != 0) return fail(p, "'wrap bfttf' needs an 8-digit hex magic");
            v->wrap = KP_WRAP_BFTTF; v->wrap_arg = mg;
        } else {
            return fail(p, "unknown wrap '%s'", t[1]);
        }
        *have |= F_WRAP;
        return KP_OK;
    }
    if (!strcmp(k, "diff")) {
        if ((rc = need_args(p, ntok, 1, k)) != KP_OK) return rc;
        if (*have & F_DIFF) return fail(p, "duplicate 'diff'");
        if (!kp_path_is_safe(t[1])) return fail(p, "unsafe diff path '%s'", t[1]);
        if (!(v->diff = kp_strdup(t[1]))) return KP_E_NOMEM;
        *have |= F_DIFF;
        return KP_OK;
    }
    if (!strcmp(k, "ref")) {
        kp_ref *r;
        if ((rc = need_args(p, ntok, 2, k)) != KP_OK) return rc;
        if (!kp_mlc_path_is_safe(t[1])) return fail(p, "unsafe ref path '%s' (need sys|usr/title/<hi>/<lo>/...)", t[1]);
        if ((rc = grow((void **)&v->refs, v->ref_count, sizeof(kp_ref))) != KP_OK) return rc;
        r = &v->refs[v->ref_count];
        if (kp_hex_digest(t[2], r->sha1) != 0) return fail(p, "'ref' needs 40 hex digits");
        if (!(r->path = kp_strdup(t[1]))) return KP_E_NOMEM;
        v->ref_count++;
        return KP_OK;
    }
    (void)f;
    return KP_OK; /* not reached for known keys */
}

static int finish_variant(parser *p, kp_file *f, unsigned have)
{
    static const struct { unsigned flag; const char *name; } req[] = {
        { F_ORIG, "orig-sha1" }, { F_ORIGSIZE, "orig-size" }, { F_WRAP, "wrap" },
        { F_UNPACKED, "unpacked-orig-sha1" }, { F_RESULT, "result-sha1" }, { F_RESULTSIZE, "result-size" },
        { F_DIFF, "diff" }, { F_DIFFSHA, "diff-sha1" }
    };
    kp_variant *v = &f->variants[f->variant_count - 1];
    size_t i;
    for (i = 0; i < sizeof req / sizeof req[0]; i++)
        if (!(have & req[i].flag)) return fail(p, "variant of %s has no '%s'", f->path, req[i].name);
    for (i = 0; i + 1 < f->variant_count; i++)
        if (!memcmp(f->variants[i].orig_sha1, v->orig_sha1, 20))
            return fail(p, "two variants of %s share orig-sha1", f->path);
    return KP_OK;
}

int kp_manifest_parse(const char *text, size_t len, kp_manifest **out, char *err, size_t errlen)
{
    parser P;
    kp_manifest *m;
    char *scratch;
    size_t pos = 0;
    int header = 0, in_variant = 0, eof = 0, rc = KP_OK;
    uint64_t want_files = 0, want_variants = 0;
    size_t variants = 0;
    unsigned have = 0;
    kp_file *cur = NULL;

    if (err && errlen) err[0] = '\0';
    if (!out) return KP_E_ARG;
    *out = NULL;
    if (!text && len) return KP_E_ARG;
    if (len > KP_MAX_SIZE) return KP_E_RANGE;
    P.err = err; P.errlen = errlen; P.line = 0;
    m = (kp_manifest *)calloc(1, sizeof *m);
    scratch = (char *)malloc(len + 1);
    if (!m || !scratch) { free(m); free(scratch); return KP_E_NOMEM; }
    P.m = m;
    if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
        pos = 3; /* UTF-8 BOM */

    while (pos < len) {
        char *t[MAXTOK];
        int ntok = 0;
        size_t e = pos, i;
        char *s;
        P.line++;
        while (e < len && text[e] != '\n') e++;
        memcpy(scratch, text + pos, e - pos);
        scratch[e - pos] = '\0';
        if (memchr(text + pos, '\0', e - pos)) { rc = fail(&P, "NUL byte"); goto done; }
        pos = e < len ? e + 1 : e;
        /* tokens split on space/tab/CR; a token starting with '#' starts a comment */
        s = scratch;
        for (;;) {
            while (*s == ' ' || *s == '\t' || *s == '\r') s++;
            if (!*s || *s == '#') break;
            if (ntok < MAXTOK) t[ntok] = s; /* extra tokens are only counted (unknown keys may have many) */
            ntok++;
            while (*s && *s != ' ' && *s != '\t' && *s != '\r') s++;
            if (*s) *s++ = '\0';
        }
        if (ntok == 0) continue;
        if (eof) { rc = fail(&P, "text after 'eof'"); goto done; }

        if (!header) {
            if (strcmp(t[0], "KOPATCH") != 0) { rc = fail(&P, "first line must be 'KOPATCH 1'"); goto done; }
            /* 2: the same manifest, diffs may be KDF2 (an older engine stops here instead of failing per file) */
            if (ntok != 2 || (strcmp(t[1], "1") != 0 && strcmp(t[1], "2") != 0)) {
                rc = fail(&P, "unsupported package format (need 'KOPATCH 1' or 'KOPATCH 2')"); goto done;
            }
            header = 1;
            continue;
        }
        if (in_variant) {
            kp_variant *v = &cur->variants[cur->variant_count - 1];
            if (!strcmp(t[0], "end")) {
                if (ntok != 1) { rc = fail(&P, "'end' takes no value"); goto done; }
                if ((rc = finish_variant(&P, cur, have)) != KP_OK) goto done;
                in_variant = 0;
            } else if (!strcmp(t[0], "variant") || !strcmp(t[0], "file")) {
                rc = fail(&P, "'%s' inside a variant (missing 'end')", t[0]);
                goto done;
            } else if (is_variant_key(t[0])) {
                if ((rc = variant_key(&P, cur, v, &have, t, ntok)) != KP_OK) goto done;
            } /* unknown keys are ignored */
            continue;
        }
        if (!strcmp(t[0], "file")) {
            if (ntok != 2) { rc = fail(&P, "'file' takes one path"); goto done; }
            if (cur && cur->variant_count == 0) { rc = fail(&P, "file %s has no variant", cur->path); goto done; }
            if (!kp_mlc_path_is_safe(t[1])) { rc = fail(&P, "unsafe file path '%s' (need sys|usr/title/<hi>/<lo>/...)", t[1]); goto done; }
            for (i = 0; i < m->file_count; i++)
                if (!strcmp(m->files[i].path, t[1])) { rc = fail(&P, "file %s listed twice", t[1]); goto done; }
            if ((rc = grow((void **)&m->files, m->file_count, sizeof(kp_file))) != KP_OK) goto done;
            cur = &m->files[m->file_count++];
            if (!(cur->path = kp_strdup(t[1]))) { rc = KP_E_NOMEM; goto done; }
        } else if (!strcmp(t[0], "variant")) {
            if (ntok != 1) { rc = fail(&P, "'variant' takes no value"); goto done; }
            if (!cur) { rc = fail(&P, "'variant' before any 'file'"); goto done; }
            if ((rc = grow((void **)&cur->variants, cur->variant_count, sizeof(kp_variant))) != KP_OK) goto done;
            cur->variant_count++;
            variants++;
            in_variant = 1;
            have = 0;
        } else if (!strcmp(t[0], "end")) {
            rc = fail(&P, "'end' without 'variant'");
            goto done;
        } else if (is_variant_key(t[0])) {
            rc = fail(&P, "'%s' outside a variant", t[0]);
            goto done;
        } else if (!strcmp(t[0], "package") || !strcmp(t[0], "version") || !strcmp(t[0], "created")) {
            char **dst = t[0][0] == 'p' ? &m->package : t[0][0] == 'v' ? &m->version : &m->created;
            if (ntok != 2) { rc = fail(&P, "'%s' takes one value", t[0]); goto done; }
            if ((rc = set_str(&P, dst, t[1], t[0])) != KP_OK) goto done;
        } else if (!strcmp(t[0], "prev-version")) {
            if (ntok != 2) { rc = fail(&P, "'prev-version' takes one value"); goto done; }
            if ((rc = grow((void **)&m->prev_versions, m->prev_version_count, sizeof(char *))) != KP_OK) goto done;
            if (!(m->prev_versions[m->prev_version_count] = kp_strdup(t[1]))) { rc = KP_E_NOMEM; goto done; }
            m->prev_version_count++;
        } else if (!strcmp(t[0], "total")) {
            if (m->has_total) { rc = fail(&P, "duplicate 'total'"); goto done; }
            if (ntok != 3 || parse_u64(t[1], 0xFFFFFFFFu, &want_files) != 0 || parse_u64(t[2], 0xFFFFFFFFu, &want_variants) != 0) {
                rc = fail(&P, "'total <files> <variants>'");
                goto done;
            }
            m->has_total = 1;
        } else if (!strcmp(t[0], "eof")) {
            if (ntok != 1) { rc = fail(&P, "'eof' takes no value"); goto done; }
            eof = 1;
        } /* unknown keys are ignored */
    }
    P.line++;
    if (!header) { rc = fail(&P, "empty manifest (need 'KOPATCH 1')"); goto done; }
    if (in_variant) { rc = fail(&P, "end of file inside a variant (missing 'end')"); goto done; }
    if (cur && cur->variant_count == 0) { rc = fail(&P, "file %s has no variant", cur->path); goto done; }
    if (m->file_count == 0) { rc = fail(&P, "no 'file' entries"); goto done; }
    /* a list cut after an 'end' is still well-formed: 'total' at the top and 'eof' at the bottom tell.
     * Packages from before these keys have neither and are read as they always were. */
    if (m->has_total != eof) { rc = fail(&P, eof ? "'eof' without 'total'" : "manifest is cut short ('eof' missing)"); goto done; }
    if (m->has_total && (want_files != m->file_count || want_variants != variants)) {
        rc = fail(&P, "manifest is incomplete: %u of %u files", (unsigned)m->file_count, (unsigned)want_files);
        goto done;
    }
    /* absent informational strings become "" so callers never see NULL */
    if (!m->package && !(m->package = kp_strdup(""))) rc = KP_E_NOMEM;
    if (!m->version && !(m->version = kp_strdup(""))) rc = KP_E_NOMEM;
    if (!m->created && !(m->created = kp_strdup(""))) rc = KP_E_NOMEM;
done:
    free(scratch);
    if (rc == KP_E_NOMEM && err && errlen) snprintf(err, errlen, "line %u: out of memory", P.line);
    if (rc != KP_OK) { kp_manifest_free(m); return rc; }
    *out = m;
    return KP_OK;
}

int kp_manifest_load(const char *pkg_dir, kp_manifest **out, char *err, size_t errlen)
{
    kp_buf b;
    char *path;
    int rc;
    if (err && errlen) err[0] = '\0';
    if (!pkg_dir || !out) return KP_E_ARG;
    *out = NULL;
    if (!(path = kp_path_join(pkg_dir, "manifest.txt", NULL))) return KP_E_NOMEM;
    rc = kp_read_file(path, &b);
    if (rc != KP_OK) {
        if (err && errlen) snprintf(err, errlen, "cannot read %s (%s)", path, kp_strerror(rc));
        free(path);
        return rc;
    }
    free(path);
    rc = kp_manifest_parse((const char *)b.data, b.size, out, err, errlen);
    kp_buf_free(&b);
    return rc;
}

void kp_manifest_free(kp_manifest *m)
{
    size_t i, j, k;
    if (!m) return;
    for (i = 0; i < m->file_count; i++) {
        kp_file *f = &m->files[i];
        for (j = 0; j < f->variant_count; j++) {
            kp_variant *v = &f->variants[j];
            for (k = 0; k < v->ref_count; k++) free(v->refs[k].path);
            free(v->refs);
            free(v->prev_result_sha1);
            free(v->diff);
        }
        free(f->variants);
        free(f->path);
    }
    free(m->files);
    for (i = 0; i < m->prev_version_count; i++) free(m->prev_versions[i]);
    free(m->prev_versions);
    free(m->package); free(m->version); free(m->created);
    free(m);
}
