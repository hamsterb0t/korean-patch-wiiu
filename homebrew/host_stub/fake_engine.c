/* Fake engine: implements the kp_* functions the UI calls, emitting scripted events. */
#include "fake_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

fake_engine g_fake;

void fake_reset(void)
{
    memset(&g_fake, 0, sizeof(g_fake));
    g_fake.package = "korean-patch-wiiu";
    g_fake.version = "2.4.0";
    g_fake.fail_index = -1;
    g_fake.recover_index = -1;
}

static char *dup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = (char *)malloc(n);
    if (d)
        memcpy(d, s, n);
    return d;
}

int kp_manifest_load(const char *pkg_dir, kp_manifest **out, char *err, size_t errlen)
{
    kp_manifest *m;
    size_t i;
    (void)pkg_dir;
    g_fake.load_calls++;
    *out = NULL;
    if (g_fake.load_rc < 0) {
        snprintf(err, errlen, "%s", g_fake.load_err ? g_fake.load_err : "");
        return g_fake.load_rc;
    }
    m = (kp_manifest *)calloc(1, sizeof(*m));
    m->package = dup(g_fake.package);
    m->version = dup(g_fake.version);
    m->file_count = g_fake.file_count;
    m->files = (kp_file *)calloc(g_fake.file_count ? g_fake.file_count : 1, sizeof(kp_file));
    for (i = 0; i < g_fake.file_count; i++) {
        m->files[i].path = dup(g_fake.paths[i]);
        m->files[i].variant_count = 1;
        m->files[i].variants = (kp_variant *)calloc(1, sizeof(kp_variant));
        m->files[i].variants[0].orig_size = g_fake.orig_size[i];
    }
    g_fake.live_manifests++;
    *out = m;
    return KP_OK;
}

void kp_manifest_free(kp_manifest *m)
{
    size_t i;
    if (!m)
        return;
    g_fake.free_calls++;
    g_fake.live_manifests--;
    for (i = 0; i < m->file_count; i++) {
        free(m->files[i].path);
        free(m->files[i].variants);
    }
    free(m->files);
    free(m->package);
    free(m->version);
    free(m);
}

const char *kp_strerror(int code)
{
    switch (code) {
    case KP_OK: return "ok";
    case KP_E_IO: return "I/O error";
    case KP_E_FORMAT: return "bad format";
    case KP_E_NOMEM: return "out of memory";
    case KP_E_HASH: return "hash mismatch";
    case KP_E_RANGE: return "out of range";
    case KP_E_ARG: return "bad argument";
    case KP_E_NOTREADY: return "not ready";
    case KP_E_FONT: return "font";
    }
    return "unknown error";
}

static void emit(const kp_options *o, kp_event_kind k, kp_state st, size_t i, size_t total, const char *path,
                 const char *msg)
{
    kp_event ev;
    ev.kind = k;
    ev.state = st;
    ev.index = i;
    ev.total = total;
    ev.path = path;
    ev.message = msg;
    if (o->on_event)
        o->on_event(o->ctx, &ev);
}

int kp_status(const kp_options *o, const kp_manifest *m, kp_report *r)
{
    size_t i;
    g_fake.status_calls++;
    g_fake.last_status_opt = *o;
    memset(r, 0, sizeof(*r));
    r->total = m->file_count;
    for (i = 0; i < m->file_count; i++) {
        kp_state st = g_fake.state[i];
        r->state_count[st]++;
        if (g_fake.leftover[i]) r->leftovers++;
        emit(o, KP_EV_STATUS, st, i, m->file_count, m->files[i].path,
             g_fake.leftover[i] ? "leftovers of an interrupted run present" : st == KP_ST_UNKNOWN ? "no variant matches" : "");
    }
    return g_fake.status_rc;
}

static int recover(const kp_options *o, const kp_manifest *m, kp_report *r)
{
    if (g_fake.recover_index >= 0 && (size_t)g_fake.recover_index < m->file_count) {
        size_t i = (size_t)g_fake.recover_index;
        r->recovered++;
        emit(o, KP_EV_RECOVERED, g_fake.state[i], i, m->file_count, m->files[i].path, "removed leftover .kptmp");
    }
    return 0;
}

int kp_apply(const kp_options *o, const kp_manifest *m, kp_report *r)
{
    size_t i;
    g_fake.apply_calls++;
    g_fake.last_apply_opt = *o;
    g_fake.busy_at_apply = g_fake.busy_flag ? *g_fake.busy_flag : -1;
    memset(r, 0, sizeof(*r));
    r->total = m->file_count;
    recover(o, m, r);
    for (i = 0; i < 2; i++)
        g_fake.space_rc[i] = o->free_space ? o->free_space(o->ctx, (int)i, &g_fake.space[i]) : -99;
    if (g_fake.not_ready) {
        for (i = 0; i < m->file_count; i++) {
            if ((int)i == g_fake.fail_index) { r->failed++; emit(o, KP_EV_FAILED, g_fake.state[i], i, m->file_count, m->files[i].path, g_fake.fail_msg); }
            else emit(o, KP_EV_CHECK, g_fake.state[i], i, m->file_count, m->files[i].path, "");
        }
        return KP_E_NOTREADY;
    }
    for (i = 0; i < m->file_count; i++)
        emit(o, KP_EV_CHECK, g_fake.state[i], i, m->file_count, m->files[i].path, "");
    for (i = 0; i < m->file_count; i++) {
        kp_state st = g_fake.state[i];
        const char *p = m->files[i].path;
        emit(o, KP_EV_BEGIN, KP_ST_UNKNOWN, i, m->file_count, p, "");
        if ((int)i == g_fake.fail_index) {
            r->failed++;
            emit(o, KP_EV_FAILED, st, i, m->file_count, p, g_fake.fail_msg ? g_fake.fail_msg : "");
            continue;
        }
        switch (st) {
        case KP_ST_ORIGINAL:
            r->applied++;
            g_fake.state[i] = KP_ST_PATCHED;
            emit(o, KP_EV_APPLIED, st, i, m->file_count, p, "");
            break;
        case KP_ST_OLD_PATCH:
            r->updated++;
            g_fake.state[i] = KP_ST_PATCHED;
            emit(o, KP_EV_UPDATED, st, i, m->file_count, p, "");
            break;
        case KP_ST_PATCHED:
            r->already++;
            emit(o, KP_EV_ALREADY, st, i, m->file_count, p, "");
            break;
        case KP_ST_MISSING:
            r->missing++;
            emit(o, KP_EV_MISSING, st, i, m->file_count, p, NULL); /* NULL message on purpose */
            break;
        case KP_ST_UNKNOWN:
            if (o->fetch_original) {
                kp_buf b = {0, 0, 0};
                char why[64];
                emit(o, KP_EV_FOREIGN, st, i, m->file_count, p, "copy of the file that is there now");
                r->foreign_saved++;
                emit(o, KP_EV_FETCH, st, i, m->file_count, p, "");
                if (o->fetch_original(o->ctx, p, NULL, 0, &b, why, sizeof why) == KP_OK) {
                    r->fetched++;
                    r->applied++;
                    g_fake.state[i] = KP_ST_PATCHED;
                    emit(o, KP_EV_APPLIED, st, i, m->file_count, p, "original downloaded; ");
                    break;
                }
            }
            r->skipped++;
            emit(o, KP_EV_SKIP_MISMATCH, st, i, m->file_count, p, "file differs from every known version");
            break;
        }
    }
    return g_fake.apply_rc;
}

int kp_restore(const kp_options *o, const kp_manifest *m, kp_report *r)
{
    size_t i;
    g_fake.restore_calls++;
    g_fake.last_restore_opt = *o;
    g_fake.busy_at_restore = g_fake.busy_flag ? *g_fake.busy_flag : -1;
    memset(r, 0, sizeof(*r));
    r->total = m->file_count;
    recover(o, m, r);
    for (i = 0; i < m->file_count; i++) {
        kp_state st = g_fake.state[i];
        const char *p = m->files[i].path;
        emit(o, KP_EV_BEGIN, KP_ST_UNKNOWN, i, m->file_count, p, "");
        switch (st) {
        case KP_ST_PATCHED:
        case KP_ST_OLD_PATCH:
            r->restored++;
            g_fake.state[i] = KP_ST_ORIGINAL;
            emit(o, KP_EV_RESTORED, st, i, m->file_count, p, "");
            break;
        case KP_ST_ORIGINAL:
            r->already_original++;
            emit(o, KP_EV_ALREADY_ORIGINAL, st, i, m->file_count, p, "");
            break;
        case KP_ST_MISSING:
            r->missing++;
            emit(o, KP_EV_MISSING, st, i, m->file_count, p, "");
            break;
        case KP_ST_UNKNOWN:
            r->skipped++;
            emit(o, KP_EV_SKIP_BACKUP, st, i, m->file_count, p, "no backup with a known hash");
            break;
        }
    }
    return g_fake.restore_rc;
}
