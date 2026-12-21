/* See glue.h. */
#include "glue.h"

#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <stdio.h>
#include <string.h>

#include "../core/langcore.h"
#include "pad.h"

#define VERSION 0x1702
#define NUMBER(lang, mark) ((uint32_t)(lang) << 24 | VERSION << 8 | (uint32_t)(mark))      /* the first four bytes of a file */
/* How long a transfer takes is not known, and nn_ccr waits without a limit. CCRCDCGetFWInfo only copies memory and never fails, so a
 * GamePad that is gone shows only as a number that stands still. */
#define STILL_MS (5 * 60 * 1000)
#define TRANSFER_MS (30 * 60 * 1000)

/* Each language: the console's own lang_NN.bin (title 0005001010044000 / 4100 / 4200, version 5890) and the Korean file the patch makes
 * from it, with the number of pictures that differ (palettes included: the Korean set is drawn on the Japanese pictures). */
typedef struct { int lang; uint32_t size, changed; uint8_t original[32], korean[32]; } lang_entry;
#include "langs.h"

static lc_allow_entry s_allow;

size_t glue_size(int lang) { return lang >= 0 && lang < LANGUAGES && LANGS[lang].lang == lang ? LANGS[lang].size : 0; }
const uint8_t *glue_sha(int job, int lang) { return job == JOB_ORIGINAL ? LANGS[lang].original : LANGS[lang].korean; }

int glue_file(int job, int lang, const uint8_t *data, size_t size, const uint8_t *original, size_t original_size, char *why, size_t n)
{
    static lc_diff d;
    lc_err e;
    if (!glue_size(lang) || (job != JOB_ORIGINAL && job != JOB_ALL)) { snprintf(why, n, "language %d job %d", lang, job); return 1; }
    memcpy(s_allow.sha256, glue_sha(job, lang), 32);
    if (size != glue_size(lang) || lc_allowlist_find(&s_allow, 1, data, size) != 0) { snprintf(why, n, "SHA-256"); return 1; }
    if ((e = lc_check_file(data, size, NULL)) != LC_OK ||
        (e = lc_check_against_original_ex(original, original_size, data, size, job == JOB_ORIGINAL ? 0u : LC_CMP_PALETTE, &d)) != LC_OK) {
        snprintf(why, n, "%s", lc_err_name(e));
        return 1;
    }
    if (data[0] != lang) { snprintf(why, n, "language byte %d", data[0]); return 1; }
    if (d.changed_count != (job == JOB_ORIGINAL ? 0u : LANGS[lang].changed)) { snprintf(why, n, "%u pictures", (unsigned)d.changed_count); return 1; }
    return 0;
}

int glue_mark(int job, int now)
{
    const int base = (job + 1) | (job == JOB_ALL ? KOREAN_REVISION << 3 : 0);
    return base == now ? base | 4 : base;
}
int glue_has(int job, int mark) { return (mark & 3) == job + 1 && (job != JOB_ALL || (mark >> 3) == KOREAN_REVISION); }

/* ---------------------------------------------------------------- the core's steps */

typedef struct { const run_args *a; int update, percent; OSTime heard; lc_pad_state last; } run_ctx;

static uint64_t op_now(void *c) { (void)c; return (uint64_t)OSTicksToMilliseconds(OSGetSystemTime()); }
static void op_sleep(void *c, uint32_t ms) { (void)c; OSSleepTicks(OSMillisecondsToTicks(ms)); }
static void op_log(void *c, const char *msg) { ((run_ctx *)c)->a->log("core: %s", msg); }

static int32_t op_read(void *c, lc_pad_state *out)
{
    run_ctx *x = c;
    pad_info p;
    int32_t rc = 0;
    /* nn_ccr asks the GamePad nothing between the transfer, the activation and the normal state, so neither does this app: the core gets
     * what was read before. glue_run reads again when the GamePad is back, and only that counts. */
    if (x->update) { *out = x->last; return 0; }
    const int r = pad_read(&p, &rc);
    x->a->log("pad: step %d rc %d language %d version %04x.%02x bank %d", r, (int)rc, p.lang, p.version, (unsigned)p.mark & 0xFF, p.bank);
    if (r) return rc ? rc : r;
    if (!x->a->dry_run && p.mark == x->a->mark_byte) { x->a->log("the GamePad has this number already"); return -1; }
    out->lang = (uint8_t)p.lang;
    out->version = (uint16_t)p.version;
    out->bank = (uint32_t)p.bank;
    /* The level was measured without the charger a moment ago. The charger has to be there now. */
    out->battery = (uint8_t)x->a->battery;
    int now = -1;
    for (int i = 0; now < 0 && i < 60; i++) { now = pad_battery(); if (now < 0) op_sleep(c, 16); }
    out->charger = now == PAD_CHARGING;
    x->a->log("battery value %d", now);
    x->last = *out;
    return 0;
}

static int32_t op_load(void *c, uint8_t *buf, size_t cap, size_t *size)
{
    run_ctx *x = c;
    x->a->step(STEP_CHECK, -1);
    FILE *f = fopen(x->a->file_path, "rb");
    if (!f) return -1;
    setvbuf(f, NULL, _IONBF, 0);
    *size = fread(buf, 1, cap, f);
    const int bad = ferror(f);
    fclose(f);
    if (bad || *size != x->a->size) return bad ? -2 : -3;
    /* Byte 3 is checked here and the core gets the file as it is known, so its SHA-256 still covers every other byte. */
    if (buf[3] != x->a->mark_byte) { x->a->log("number %02x instead of %02x", buf[3], (unsigned)x->a->mark_byte); return -4; }
    /* the GamePad takes a file of its own language only: the console sends that one too */
    if (buf[0] != x->a->lang || x->last.lang != x->a->lang) { x->a->log("language %d, GamePad %d, chosen %d", buf[0], x->last.lang, x->a->lang); return -5; }
    buf[3] = 0;
    return 0;
}

static int32_t op_state(void *c, lc_pad_mode mode)
{
    run_ctx *x = c;
    int32_t rc;
    if (mode == LC_PAD_UPDATE) {
        x->a->step(STEP_PREPARE, -1);
        if (x->a->mark && x->a->mark()) { x->a->log("cannot write down that this begins"); return -1; }
        x->update = 1;
        rc = pad_abort(0);                                     /* something old may wait; nn_ccr ignores the answer too */
        x->a->log("old transfer dropped: %d", (int)rc);
        rc = pad_drop_quick_start();
        x->a->log("quick start data dropped: %d", (int)rc);
        if (rc) return rc;
        rc = pad_state(2);
    } else {
        x->a->step(STEP_FINISH, -1);
        if (pad_busy()) return -1;                             /* its answer is still to come: run() in main.c goes on with this */
        rc = pad_state(0);
    }
    x->a->log("pad state %d: %d", mode == LC_PAD_UPDATE ? 2 : 0, (int)rc);
    return rc;
}

static int32_t op_begin(void *c, const uint8_t *data, size_t size)
{
    run_ctx *x = c;
    (void)data; (void)size;                                    /* the system reads the file op_load has just read and the core has checked */
    x->a->step(STEP_SEND, 0);
    x->heard = OSGetSystemTime();
    const int32_t rc = pad_begin(x->a->system_path);
    x->a->log("send %s: %d", x->a->system_path, (int)rc);
    return rc;
}

static lc_poll_status op_poll(void *c, int32_t *code)
{
    run_ctx *x = c;
    int percent;
    if (pad_poll(code, &percent)) {
        x->a->log("sent: code %08x version %08x", (unsigned)*code, (unsigned)pad_version());
        if (*code) return LC_POLL_FAILED;                      /* nn_ccr goes on after FFEE0070 (the number is the same, nothing was sent); the GamePad would refuse */
        /* The activation stores this as the GamePad's language and version: only the number of the file that was sent will do. */
        if (pad_version() != NUMBER(x->last.lang, x->a->mark_byte)) { x->a->log("another number than the file's"); *code = -2; return LC_POLL_FAILED; }
        return LC_POLL_DONE;
    }
    if (percent >= 0 && percent != x->percent) {
        if (percent / 10 != x->percent / 10) x->a->log("%d%%", percent);
        x->percent = percent;
        x->heard = OSGetSystemTime();
    }
    x->a->step(STEP_SEND, percent);
    if (OSTicksToMilliseconds(OSGetSystemTime() - x->heard) > STILL_MS) return LC_POLL_DISCONNECTED;
    return LC_POLL_BUSY;
}

static int32_t op_activate(void *c)
{
    run_ctx *x = c;
    uint32_t result;
    x->a->step(STEP_ACTIVATE, -1);
    const int32_t rc = pad_activate(&result);
    x->a->log("activate: %d result %u", (int)rc, (unsigned)result);
    return rc ? rc : (int32_t)result;
}

static int32_t op_abort(void *c)
{
    run_ctx *x = c;
    x->a->step(STEP_FINISH, -1);
    const int32_t rc = pad_abort(70000);
    /* nn_ccr never changes the state while an answer is still to come */
    const OSTime from = OSGetSystemTime();
    while (pad_busy() && OSTicksToMilliseconds(OSGetSystemTime() - from) < 60000) { x->a->step(STEP_FINISH, -1); op_sleep(c, 200); }
    x->a->log("abort: %d, still waiting for the answer: %d", (int)rc, pad_busy());
    return rc;
}

void glue_run(const run_args *a, run_result *r)
{
    static lc_report rep;
    run_ctx x = {.a = a, .percent = -1};
    static lc_allow_entry allow;
    memcpy(allow.sha256, glue_sha(a->job, a->lang), 32);
    const lc_ops ops = {&x, op_read, op_load, op_state, op_begin, op_poll, op_activate, op_abort, op_now, op_sleep, op_log};
    const lc_request req = {.allow = &allow, .allow_count = 1, .buf = a->scratch, .buf_cap = a->size + 1, .file_version = VERSION,
        .confirmed = true, .dry_run = a->dry_run != 0, .transfer_timeout_ms = TRANSFER_MS, .poll_interval_ms = 200, .restore_timeout_ms = 70000};
    lc_run(&ops, &req, &rep);
    a->log("core: %s, %s, %s, code %08x, normal again %d", lc_outcome_name(rep.outcome), lc_stage_name(rep.stage), lc_reason_name(rep.reason), (unsigned)rep.code, rep.restored_normal);
    memset(r, 0, sizeof *r);
    r->stage = (int)rep.stage;
    r->code = rep.code ? rep.code : (int32_t)rep.reason;
    r->written = rep.activate_called;
    r->normal = !x.update || rep.restored_normal;
    snprintf(r->text, sizeof r->text, "%s", rep.message_ko);
    if (rep.outcome == LC_OUT_DRY_RUN_OK) { r->ok = 1; return; }
    r->unsure = rep.outcome == LC_OUT_UNKNOWN;
    if (rep.outcome != LC_OUT_SUCCESS) return;
    /* Believe it only when the GamePad, back in its normal state, names the other half. It may need a moment to answer again. */
    for (int i = 0; rep.restored_normal && i < 20; i++) {
        pad_info now;
        int32_t rc = 0;
        const int e = pad_read(&now, &rc);
        a->log("after: step %d rc %d language %d version %04x.%02x bank %d", e, (int)rc, now.lang, now.version, (unsigned)now.mark & 0xFF, now.bank);
        if (!e && now.lang == rep.before.lang && now.version == VERSION && now.mark == a->mark_byte && now.bank != (int)rep.before.bank) { r->ok = 1; return; }
        op_sleep(&x, 1000);
    }
    r->unsure = 1;
    snprintf(r->text, sizeof r->text, "데이터는 보냈지만 바뀌었는지 확인하지 못했습니다. 다시 쓰지 말고 기록을 보여 주세요.");
}
