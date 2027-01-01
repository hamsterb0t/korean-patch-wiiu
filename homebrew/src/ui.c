#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KO (app->lang == UI_LANG_KO) /* every text on screen exists in Korean and English */
#define LIST_FIRST_ROW 6
#define DETAIL_ROW (LIST_FIRST_ROW + UI_LIST_ROWS)

/* ------------------------------------------------------------------ helpers */

static const char *nz(const char *s, const char *dflt)
{
    return (s && s[0]) ? s : dflt;
}

const char *ui_state_tag(kp_state st)
{
    switch (st) {
    case KP_ST_MISSING: return "absent";
    case KP_ST_ORIGINAL: return "original";
    case KP_ST_PATCHED: return "patched";
    case KP_ST_OLD_PATCH: return "old-patch";
    case KP_ST_UNKNOWN: return "UNKNOWN";
    }
    return "?";
}

const char *ui_result_tag(kp_event_kind k)
{
    switch (k) {
    case KP_EV_APPLIED: return "applied";
    case KP_EV_UPDATED: return "updated";
    case KP_EV_ALREADY: return "already";
    case KP_EV_RESTORED: return "restored";
    case KP_EV_ALREADY_ORIGINAL: return "orig-ok";
    case KP_EV_MISSING: return "absent";
    case KP_EV_SKIP_MISMATCH: return "SKIP-diff";
    case KP_EV_SKIP_BACKUP: return "SKIP-bkup";
    case KP_EV_SKIP_KEY: return "SKIP-key";
    case KP_EV_RECOVERED: return "recovered";
    case KP_EV_FAILED: return "FAILED";
    case KP_EV_STATUS: return "status";
    case KP_EV_BEGIN: return "begin";
    case KP_EV_CHECK: return "ready";
    case KP_EV_FETCH: return "download";
    case KP_EV_FOREIGN: return "copied";
    }
    return "?";
}

/* ------------------------------------------------------------------ Korean texts */

static const char *state_tag(const ui_app *app, kp_state st)
{
    if (!KO)
        return ui_state_tag(st);
    switch (st) {
    case KP_ST_MISSING: return "없음";
    case KP_ST_ORIGINAL: return "설치 전";
    case KP_ST_PATCHED: return "설치됨";
    case KP_ST_OLD_PATCH: return "이전 패치";
    case KP_ST_UNKNOWN: return "알 수 없음";
    }
    return "?";
}

static const char *result_tag(const ui_app *app, kp_event_kind k)
{
    if (!KO)
        return ui_result_tag(k);
    switch (k) {
    case KP_EV_APPLIED: return "설치함";
    case KP_EV_UPDATED: return "새로 바꿈";
    case KP_EV_ALREADY: return "이미 설치됨";
    case KP_EV_RESTORED: return "되돌림";
    case KP_EV_ALREADY_ORIGINAL: return "이미 원본";
    case KP_EV_MISSING: return "없음";
    case KP_EV_SKIP_MISMATCH: return "건너뜀: 다름";
    case KP_EV_SKIP_BACKUP: return "건너뜀: 백업";
    case KP_EV_SKIP_KEY: return "건너뜀: 키";
    case KP_EV_RECOVERED: return "복구함";
    case KP_EV_FAILED: return "실패";
    case KP_EV_STATUS: return "상태";
    case KP_EV_BEGIN: return "시작";
    case KP_EV_CHECK: return "준비됨";
    case KP_EV_FETCH: return "받는 중";
    case KP_EV_FOREIGN: return "사본 남김";
    }
    return "?";
}

static const char *error_text(const ui_app *app, int code)
{
    if (!KO)
        return kp_strerror(code);
    switch (code) {
    case KP_E_IO: return "읽기/쓰기 오류";
    case KP_E_FORMAT: return "형식이 잘못됨";
    case KP_E_NOMEM: return "메모리 부족";
    case KP_E_HASH: return "내용이 맞지 않음";
    case KP_E_RANGE: return "범위를 벗어남";
    case KP_E_ARG: return "잘못된 설정";
    case KP_E_NOTREADY: return "준비되지 않음";
    case KP_E_FONT: return "글꼴";
    }
    return kp_strerror(code);
}

/* the title a file belongs to; the third digit from the right is the region */
static const char *title_name(const char *path)
{
    static const struct { unsigned hi, lo; const char *name; } T[] = {
        {0x00050010, 0x10040000, "Wii U 메뉴"},         {0x00050010, 0x10045000, "본체 업데이트"},
        {0x00050010, 0x10047000, "본체 설정"},          {0x00050010, 0x10048000, "청소년 보호 기능"},
        {0x00050010, 0x10049000, "유저 설정"},          {0x00050010, 0x1004a000, "Mii 스튜디오"},
        {0x00050010, 0x1004b000, "어카운트 설정"},      {0x00050010, 0x1004c000, "일일 기록"},
        {0x00050010, 0x1004d000, "알림 목록"},          {0x00050010, 0x1004e000, "안전을 위한 주의사항"},
        {0x00050010, 0x1005a000, "Wii U Chat"},         {0x00050010, 0x10062000, "소프트웨어와 데이터 이사"},
        {0x0005001b, 0x10042400, "시스템 글꼴"},        {0x00050030, 0x1001000a, "HOME 버튼 메뉴"},
        {0x00050030, 0x1001200a, "인터넷 브라우저"},    {0x00050030, 0x1001300a, "Nintendo TVii"},
        {0x00050030, 0x1001400a, "닌텐도 e숍"},         {0x00050030, 0x1001500a, "친구 목록"},
        {0x00050030, 0x1001600a, "Miiverse"},           {0x00050030, 0x1001700a, "설명서"},
        {0x00050030, 0x1001800a, "다운로드 관리"},      {0x00050030, 0x1001900a, "Miiverse 게시 앱"},
        {0x00050030, 0x1001a00a, "추가 콘텐츠 구입"}};
    unsigned hi, lo;
    size_t i;
    if (!path || sscanf(path, "sys/title/%8x/%8x/", &hi, &lo) != 2)
        return NULL;
    for (i = 0; i < sizeof(T) / sizeof(T[0]); i++)
        if (T[i].hi == hi && (T[i].lo == lo || T[i].lo == (lo & ~0xF00u)))
            return T[i].name;
    return hi == 0x0005001b ? "시스템 공용 자료" : NULL;
}

/* "친구 목록<sep>AllMessage.szs" in Korean, the shortened path in English */
static void file_label(const ui_app *app, char *out, size_t outsz, const char *path, const char *sep, size_t maxlen)
{
    const char *name = KO ? title_name(path) : NULL, *base;
    if (!name) {
        txt_path(out, outsz, path, maxlen);
        return;
    }
    base = strrchr(path, '/') + 1;
    snprintf(out, outsz, "%s%s%.80s", name, sep, strcmp(base, "meta.xml") == 0 ? "앱 이름" : base);
}

/* the engine's short English reasons */
static const char *reason(const ui_app *app, const char *msg)
{
    static const char *const M[][2] = {
        {"out of memory", "메모리가 부족합니다"},
        {"no backup", "백업이 없습니다"},
        {"cannot read backup", "백업을 읽지 못했습니다"},
        {"cannot write backup", "SD에 백업을 쓰지 못했습니다"},
        {"cannot create backup folder", "SD에 백업 폴더를 만들지 못했습니다"},
        {"existing backup differs", "SD의 백업이 본체 원본과 달라서 그대로 두었습니다"},
        {"backup ", "백업이 올바르지 않습니다"},
        {"older patch found but", "이전 패치가 있는데 원본 백업이 없습니다"},
        {"not enough space on the SD", "SD 카드의 빈 공간이 부족합니다"},
        {"not enough space on the system", "본체 저장 공간이 부족합니다"},
        {"cannot read diff", "SD의 패치 파일을 읽지 못했습니다"},
        {"diff ", "SD의 패치 파일이 손상되었습니다"},
        {"reference ", "필요한 본체 파일이 예상과 다릅니다"},
        {"the system font is not there", "본체에서 시스템 글꼴을 찾지 못했습니다"},
        {"cannot keep the file permissions", "파일 권한을 맞추지 못해 그대로 두었습니다"},
        {"cannot write temp file", "본체에 쓰지 못했습니다 (원래 파일은 그대로)"},
        {"temp file read-back mismatch", "쓴 내용이 달라 취소했습니다 (원래 파일은 그대로)"},
        {"cannot rename", "파일을 바꾸지 못했습니다 (원래 파일은 그대로)"},
        {"rename failed", "바꾸다 멈췄습니다. 전원을 끄지 말고 다시 실행하세요"},
        {"leftover", "중단된 설치의 흔적이 있습니다"},
        {"interrupted replace undone", "중단된 설치를 되돌렸습니다"},
        {"removed ", "중단된 설치의 흔적을 지웠습니다"},
        {"file is not a known", "모르는 파일이라 그대로 두었습니다"},
        {"file differs", "모르는 파일이라 그대로 두었습니다"},
        {"no variant matches", "모르는 파일이라 그대로 둡니다"},
        {"original downloaded", "닌텐도 서버에서 원본을 받아 썼습니다"},
        {"no original: cannot reach", "닌텐도 서버에 연결 못 함 (인터넷 연결과 차단 설정 확인)"},
        {"no original: the download server", "닌텐도 서버에 연결 못 함 (인터넷 연결과 차단 설정 확인)"},
        {"no original: the connection", "받는 중에 연결이 끊겼습니다. 다시 해 주세요"},
        {"no original: the server's file is not", "서버의 파일이 패키지의 원본과 다릅니다 (본체 버전 확인)"},
        {"no original", "원본을 받지 못했습니다 (log.txt 확인)"},
        {"cannot keep a copy", "지금 파일의 사본을 SD에 남기지 못해 그대로 두었습니다"},
        {"cannot move the other backup", "SD의 다른 백업을 옮기지 못했습니다"}};
    size_t i;
    if (KO)
        for (i = 0; i < sizeof(M) / sizeof(M[0]); i++)
            if (strncmp(msg, M[i][0], strlen(M[i][0])) == 0)
                return M[i][1];
    return msg;
}

static void present(ui_app *app)
{
    ui_screen s;
    if (!app->pf || !app->pf->present)
        return;
    ui_render(app, &s);
    app->pf->present(app->pf->ctx, &s);
}

static uint64_t now_ms(const ui_app *app)
{
    return (app->pf && app->pf->now_ms) ? app->pf->now_ms(app->pf->ctx) : 0;
}

static void set_fatal(ui_app *app, ui_fatal what, const char *detail)
{
    app->state = UI_ST_FATAL;
    app->fatal = what;
    txt_sanitize(app->fatal_detail, sizeof(app->fatal_detail), detail ? detail : "");
}

/* An entry shows up in lists unless the file is simply not on this console. */
static int entry_visible(const ui_entry *e)
{
    if (e->has_result)
        return e->result != KP_EV_MISSING;
    return e->state != KP_ST_MISSING || e->attention;
}

static size_t visible_count(const ui_app *app)
{
    size_t i, n = 0;
    for (i = 0; i < app->entry_count; i++)
        n += entry_visible(&app->entries[i]) ? 1 : 0;
    return n;
}

/* index into entries of the n-th visible entry, or entry_count if none */
static size_t visible_nth(const ui_app *app, size_t n)
{
    size_t i;
    for (i = 0; i < app->entry_count; i++) {
        if (!entry_visible(&app->entries[i]))
            continue;
        if (n == 0)
            return i;
        n--;
    }
    return app->entry_count;
}

static size_t count_state(const ui_app *app, kp_state st)
{
    size_t i, n = 0;
    for (i = 0; i < app->entry_count; i++)
        n += app->entries[i].state == st ? 1 : 0;
    return n;
}

/* Rough space the backup needs: every file still in its original state gets copied once
 * (the largest variant size is used because we do not know which variant matched). */
static uint64_t backup_need(const ui_app *app)
{
    uint64_t need = 0;
    size_t i, v;
    if (!app->manifest)
        return 0;
    for (i = 0; i < app->entry_count && i < app->manifest->file_count; i++) {
        const kp_file *f = &app->manifest->files[i];
        uint64_t biggest = 0;
        if (app->entries[i].state != KP_ST_ORIGINAL &&
            !(app->entries[i].state == KP_ST_UNKNOWN && app->pf && app->pf->fetch_original))
            continue;
        for (v = 0; v < f->variant_count; v++)
            if (f->variants[v].orig_size > biggest)
                biggest = f->variants[v].orig_size;
        /* an unknown file: a copy of what is there now, and the downloaded original */
        need += app->entries[i].state == KP_ST_UNKNOWN ? 2 * biggest : biggest;
    }
    return need;
}

static void reset_list(ui_app *app)
{
    app->sel = 0;
    app->scroll = 0;
}

static void list_nav(ui_app *app, uint32_t pressed)
{
    size_t n = visible_count(app);
    if (n == 0) {
        reset_list(app);
        return;
    }
    if (app->sel >= n)
        app->sel = n - 1;
    if ((pressed & UI_BTN_UP) && app->sel > 0)
        app->sel--;
    if ((pressed & UI_BTN_DOWN) && app->sel + 1 < n)
        app->sel++;
    if (pressed & (UI_BTN_L | UI_BTN_LEFT))
        app->sel = app->sel > UI_LIST_ROWS ? app->sel - UI_LIST_ROWS : 0;
    if (pressed & (UI_BTN_R | UI_BTN_RIGHT))
        app->sel = app->sel + UI_LIST_ROWS < n ? app->sel + UI_LIST_ROWS : n - 1;
    if (app->sel < app->scroll)
        app->scroll = app->sel;
    if (app->sel >= app->scroll + UI_LIST_ROWS)
        app->scroll = app->sel - UI_LIST_ROWS + 1;
}

/* ------------------------------------------------------------------ engine glue */

static void on_event(void *ctx, const kp_event *ev)
{
    ui_app *app = (ui_app *)ctx;
    ui_entry *e;
    const char *msg;

    if (!app || !ev)
        return;
    msg = ev->message ? ev->message : "";
    e = ev->index < app->entry_count ? &app->entries[ev->index] : NULL;
    app->space = 0;
    app->prog_total = ev->total;
    app->fetching = ev->kind == KP_EV_FETCH;
    if (ev->kind == KP_EV_FETCH || ev->kind == KP_EV_FOREIGN) { /* not a result of the file */
        present(app);
        return;
    }

    if (ev->kind == KP_EV_BEGIN) { /* the check is over: the bar starts again and counts the files done */
        if (!app->writing)
            app->begun = 0;
        app->writing = 1;
        app->checking = 0;
        app->prog_done = app->begun++;
        app->prog_path = ev->path;
        present(app);
        return;
    }
    if (e) {
        if (app->running == UI_OP_STATUS) {
            if (ev->kind == KP_EV_STATUS)
                e->state = ev->state;
            e->attention = msg[0] != '\0';
        } else if (ev->kind == KP_EV_RECOVERED) {
            e->recovered = 1;
        } else if (ev->kind != KP_EV_STATUS && ev->kind != KP_EV_CHECK) {
            e->has_result = 1;
            e->result = ev->kind;
        }
        if (msg[0])
            txt_sanitize(e->msg, sizeof(e->msg), msg);
    }
    if (app->writing)
        app->prog_done = app->begun;
    else if (ev->kind != KP_EV_RECOVERED)
        app->prog_done = ev->index + 1 > app->prog_done ? ev->index + 1 : app->prog_done;
    if (!app->writing)
        app->prog_path = ev->path;
    app->last_path = ev->path;
    app->last_kind = ev->kind;
    app->last_state = ev->state;
    present(app);
}

/* Counting the free clusters of a big SD card can take many seconds: say so, and ask only once per run. */
static int free_space(void *ctx, int mlc, uint64_t *out)
{
    ui_app *app = (ui_app *)ctx;
    const ui_platform *pf = app->pf;
    int (*fn)(void *, uint64_t *) = !pf ? NULL : mlc ? pf->mlc_free : pf->sd_free;
    int rc;
    if (!mlc && app->sd_free_asked) {
        *out = app->sd_free;
        return app->sd_free_known ? 0 : -1;
    }
    if (!fn)
        return -1;
    app->space = mlc ? 2 : 1;
    present(app);
    rc = fn(pf->ctx, out);
    app->space = 0;
    present(app);
    return rc;
}

static int keep_owner(void *ctx, const char *from, const char *to, char *note, size_t note_size)
{
    const ui_platform *pf = ((ui_app *)ctx)->pf;
    return pf && pf->keep_owner ? pf->keep_owner(pf->ctx, from, to, note, note_size) : 0;
}

static int fetch_original(void *ctx, const char *rel, const uint8_t (*accept)[20], size_t count, kp_buf *out, char *why,
                          size_t why_size)
{
    const ui_platform *pf = ((ui_app *)ctx)->pf;
    return pf->fetch_original(pf->ctx, rel, accept, count, out, why, why_size);
}

static void fill_options(const ui_app *app, kp_options *o, int writes)
{
    memset(o, 0, sizeof(*o));
    o->mlc_root = app->cfg.mlc_root;
    o->pkg_dir = app->cfg.pkg_dir;
    o->backup_root = app->cfg.backup_root;
    o->bfttf_key_file = NULL; /* engine default: <pkg_dir>/bfttf_key.txt */
    o->log_file = writes ? app->cfg.log_file : NULL;
    o->dry_run = 0;
    o->on_event = on_event;
    o->free_space = free_space;
    o->keep_owner = keep_owner;
    o->foreign_root = writes ? app->cfg.foreign_root : NULL;
    o->fetch_original = writes && app->fetch_offer && app->fetch_on ? fetch_original : NULL;
    o->ctx = (void *)app;
}

static void begin_run(ui_app *app, ui_op op)
{
    app->running = op;
    app->state = UI_ST_WORKING;
    app->prog_total = app->entry_count;
    app->prog_done = 0;
    app->checking = op == UI_OP_INSTALL;
    app->writing = 0;
    app->begun = 0;
    app->space = 0;
    app->fetching = 0;
    app->prog_path = NULL;
    app->last_path = NULL;
    app->busy_since = now_ms(app);
    present(app);
}

/* Which system font does the console use right now (it is loaded once, at power-on)? */
static ui_font font_state(const ui_app *app)
{
    static const char NAME[] = "/CafeStd.ttf";
    uint8_t now[20];
    size_t i, v;
    if (!app->manifest || !app->pf || !app->pf->font_now || app->pf->font_now(app->pf->ctx, now) != 0)
        return UI_FONT_UNKNOWN;
    for (i = 0; i < app->manifest->file_count && i < app->entry_count; i++) {
        const kp_file *f = &app->manifest->files[i];
        size_t n = strlen(f->path);
        if (n < sizeof(NAME) - 1 || strcmp(f->path + n - (sizeof(NAME) - 1), NAME) != 0)
            continue;
        for (v = 0; v < f->variant_count; v++)
            if (memcmp(now, f->variants[v].result_sha1, 20) == 0)
                return UI_FONT_NEW;
        return app->entries[i].state == KP_ST_PATCHED ? UI_FONT_RESTART : UI_FONT_OLD;
    }
    return UI_FONT_UNKNOWN;
}

static void run_status(ui_app *app)
{
    kp_options o;
    size_t i;
    for (i = 0; i < app->entry_count; i++) {
        /* until the engine reports otherwise, a file counts as unknown (never as safe) */
        app->entries[i].state = KP_ST_UNKNOWN;
        app->entries[i].has_result = 0;
        app->entries[i].recovered = 0;
        app->entries[i].attention = 0;
        app->entries[i].msg[0] = '\0';
    }
    memset(&app->status_report, 0, sizeof(app->status_report));
    fill_options(app, &o, 0);
    o.dry_run = 1;
    begin_run(app, UI_OP_STATUS);
    app->status_rc = kp_status(&o, app->manifest, &app->status_report);
    app->running = UI_OP_NONE;
    app->backup_need = backup_need(app);
    app->font = font_state(app);
    app->state = UI_ST_MAIN;
    reset_list(app);
}

/* ------------------------------------------------------------------ SD font plugin */

#define PLUG_PATH 300

/* path of the turned-off plugin: font_plugin + ".off"; 0 = ok */
static int plug_off_path(const ui_app *app, char *out, size_t size)
{
    size_t n = app->cfg.font_plugin ? strlen(app->cfg.font_plugin) : 0;
    if (n == 0 || n + 5 > size)
        return -1;
    memcpy(out, app->cfg.font_plugin, n);
    memcpy(out + n, ".off", 5);
    return 0;
}

static int plug_exists(const ui_app *app, const char *path)
{
    return app->pf->file_exists(app->pf->ctx, path) == 1;
}

/* Restore: the plugin is on (.wps). Install: it is off (.wps.off) and no .wps is there. */
static int plug_offer(const ui_app *app, ui_op op)
{
    char off[PLUG_PATH];
    const ui_platform *pf = app->pf;
    if (!pf || !pf->file_exists || !pf->file_rename || !pf->file_remove || plug_off_path(app, off, sizeof(off)) != 0)
        return 0;
    if (op == UI_OP_RESTORE)
        return plug_exists(app, app->cfg.font_plugin);
    if (op == UI_OP_INSTALL)
        return !plug_exists(app, app->cfg.font_plugin) && plug_exists(app, off);
    return 0;
}

/* off=1: .wps -> .wps.off (an old .wps.off is removed first, only once the .wps is known to be there).
 * off=0: .wps.off -> .wps, never over an existing .wps. 0 = ok. */
static int plug_switch(const ui_app *app, int off)
{
    char offp[PLUG_PATH];
    const ui_platform *pf = app->pf;
    const char *from, *to;
    if (plug_off_path(app, offp, sizeof(offp)) != 0)
        return -1;
    from = off ? app->cfg.font_plugin : offp;
    to = off ? offp : app->cfg.font_plugin;
    if (!plug_exists(app, from))
        return -1;
    if (plug_exists(app, to)) {
        if (!off || pf->file_remove(pf->ctx, to) != 0 || plug_exists(app, to))
            return -1;
    }
    return pf->file_rename(pf->ctx, from, to) == 0 && plug_exists(app, to) && !plug_exists(app, from) ? 0 : -1;
}

/* The report says "finished successfully": no error, nothing failed or skipped (files absent on this console are fine).
 * Only then does the report screen say how to start the console again and let B leave the app. */
static int report_good(const ui_app *app)
{
    return app->op_rc >= 0 && app->op_report.failed == 0 && app->op_report.skipped == 0;
}

static void run_op(ui_app *app, ui_op op)
{
    kp_options o;
    size_t i;
    for (i = 0; i < app->entry_count; i++) {
        app->entries[i].has_result = 0;
        app->entries[i].recovered = 0;
        app->entries[i].msg[0] = '\0';
    }
    memset(&app->op_report, 0, sizeof(app->op_report));
    fill_options(app, &o, 1);
    app->op = op;
    begin_run(app, op);
    if (app->pf && app->pf->set_busy)
        app->pf->set_busy(app->pf->ctx, 1);
    if (op == UI_OP_INSTALL)
        app->op_rc = kp_apply(&o, app->manifest, &app->op_report);
    else
        app->op_rc = kp_restore(&o, app->manifest, &app->op_report);
    app->plug_result = UI_PLUG_NONE;
    if (app->plug_offer && app->plug_on) {
        /* only after a run without failures; otherwise the plugin stays as it is */
        if (app->op_rc < 0 || app->op_report.failed > 0)
            app->plug_result = UI_PLUG_KEPT;
        else
            app->plug_result = plug_switch(app, op == UI_OP_RESTORE) == 0 ? UI_PLUG_DONE : UI_PLUG_ERROR;
    }
    if (app->pf && app->pf->set_busy)
        app->pf->set_busy(app->pf->ctx, 0);
    app->running = UI_OP_NONE;
    app->state = UI_ST_REPORT;
    reset_list(app);
}

static void enter_confirm(ui_app *app, ui_op op)
{
    app->op = op;
    app->hold_start = 0;
    app->hold_ms = 0;
    app->hold_armed = 0; /* A has to be released once first */
    app->note = UI_NOTE_NONE;
    app->sd_free_known = 0;
    app->sd_free_asked = 0;
    app->plug_offer = plug_offer(app, op);
    app->plug_on = 1;
    app->fetch_offer = app->pf && app->pf->fetch_original &&
                       (op == UI_OP_RESTORE || count_state(app, KP_ST_UNKNOWN) + count_state(app, KP_ST_OLD_PATCH) > 0);
    /* replacing another patch's files is the user's decision; everything else only needs the originals back */
    app->fetch_on = !(op == UI_OP_INSTALL && count_state(app, KP_ST_UNKNOWN) > 0);
    if (op == UI_OP_INSTALL) {
        uint64_t freeb = 0;
        begin_run(app, UI_OP_SPACE);
        app->sd_free_known = free_space(app, 0, &freeb) == 0;
        app->sd_free = freeb;
        app->sd_free_asked = 1;
        app->running = UI_OP_NONE;
    }
    app->state = UI_ST_CONFIRM;
}

/* ------------------------------------------------------------------ public */

void ui_init(ui_app *app, const ui_platform *pf, const ui_config *cfg)
{
    memset(app, 0, sizeof(*app));
    app->pf = pf;
    if (cfg)
        app->cfg = *cfg;
    app->cfg.region = nz(app->cfg.region, "?");
    app->cfg.sysver = nz(app->cfg.sysver, "?");
    app->cfg.log_display = nz(app->cfg.log_display, nz(app->cfg.log_file, "-"));
    app->lang = app->cfg.lang;
    app->state = UI_ST_MAIN;
    if (app->cfg.init_error)
        set_fatal(app, UI_FATAL_MOCHA, app->cfg.init_error);
}

void ui_start(ui_app *app)
{
    char err[192];
    int rc;
    if (app->state == UI_ST_FATAL || app->manifest)
        return;
    if (!app->cfg.mlc_root || !app->cfg.pkg_dir || !app->cfg.backup_root) {
        set_fatal(app, UI_FATAL_INTERNAL, "");
        return;
    }
    begin_run(app, UI_OP_NONE); /* "Loading package..." */
    err[0] = '\0';
    rc = kp_manifest_load(app->cfg.pkg_dir, &app->manifest, err, sizeof(err));
    if (rc < 0 || !app->manifest) {
        /* on error the engine hands out no manifest (kopatch.h); never free what it did not return */
        app->manifest = NULL;
        app->fatal_code = rc < 0 ? rc : KP_E_FORMAT;
        set_fatal(app, UI_FATAL_PACKAGE, err[0] ? err : "manifest.txt missing or unreadable");
        return;
    }
    if (app->manifest->file_count == 0) {
        set_fatal(app, UI_FATAL_EMPTY, "Check SD:/wiiu/kopatch/manifest.txt");
        return;
    }
    app->entries = (ui_entry *)calloc(app->manifest->file_count, sizeof(ui_entry));
    if (!app->entries) {
        set_fatal(app, UI_FATAL_MEMORY, "");
        return;
    }
    app->entry_count = app->manifest->file_count;
    run_status(app);
}

void ui_input(ui_app *app, uint32_t pressed, uint32_t held)
{
    if ((pressed & UI_BTN_LANG) && !app->cfg.lang_fixed && app->state != UI_ST_WORKING && app->state != UI_ST_EXIT) {
        app->lang = app->lang == UI_LANG_KO ? UI_LANG_EN : UI_LANG_KO;
        if (app->pf && app->pf->save_lang)
            app->pf->save_lang(app->pf->ctx, app->lang);
    }
    switch (app->state) {
    case UI_ST_FATAL:
        if (pressed & UI_BTN_B)
            app->state = UI_ST_EXIT;
        else if ((pressed & UI_BTN_PLUS) && app->cfg.gamepad && !app->cfg.init_error)
            app->state = UI_ST_GAMEPAD; /* no package for the system: the GamePad does not need one */
        break;

    case UI_ST_MAIN:
        if (pressed & UI_BTN_B) {
            app->state = UI_ST_EXIT;
            break;
        }
        if (pressed & UI_BTN_A) {
            /* leftovers: the engine repairs an interrupted run first, also when nothing else is to do */
            if (count_state(app, KP_ST_ORIGINAL) + count_state(app, KP_ST_OLD_PATCH) + app->status_report.leftovers +
                    (app->pf && app->pf->fetch_original ? count_state(app, KP_ST_UNKNOWN) : 0) > 0)
                enter_confirm(app, UI_OP_INSTALL);
            else
                app->note = UI_NOTE_NO_INSTALL;
            break;
        }
        if (pressed & UI_BTN_X) {
            if (visible_count(app) > 0)
                enter_confirm(app, UI_OP_RESTORE);
            else
                app->note = UI_NOTE_NO_RESTORE;
            break;
        }
        if (pressed & UI_BTN_Y) {
            app->note = UI_NOTE_NONE;
            run_status(app);
            break;
        }
        if ((pressed & UI_BTN_PLUS) && app->cfg.gamepad) {
            app->note = UI_NOTE_NONE;
            app->state = UI_ST_GAMEPAD;
            break;
        }
        list_nav(app, pressed);
        break;

    case UI_ST_CONFIRM:
        if (pressed & UI_BTN_B) {
            app->state = UI_ST_MAIN;
            app->hold_start = 0;
            app->hold_ms = 0;
            break;
        }
        if ((pressed & UI_BTN_Y) && app->plug_offer)
            app->plug_on = !app->plug_on;
        if ((pressed & UI_BTN_X) && app->fetch_offer) {
            app->fetch_on = !app->fetch_on;
            app->hold_armed = 0; /* the choice changed: A has to be let go and held again */
            app->hold_start = 0;
            app->hold_ms = 0;
            break;
        }
        if (!(held & UI_BTN_A)) {
            app->hold_armed = 1;
            app->hold_start = 0;
            app->hold_ms = 0;
            break;
        }
        if (!app->hold_armed)
            break;
        {
            uint64_t t = now_ms(app);
            if (app->hold_start == 0) {
                app->hold_start = t ? t : 1; /* 0 means "not holding" */
                app->hold_ms = 0;
                break;
            }
            app->hold_ms = t > app->hold_start ? t - app->hold_start : 0;
            if (app->hold_ms >= UI_CONFIRM_HOLD_MS) {
                app->hold_start = 0;
                app->hold_ms = 0;
                run_op(app, app->op);
            }
        }
        break;

    case UI_ST_REPORT:
        if ((pressed & UI_BTN_B) && report_good(app)) {
            /* leave to the Wii U Menu; the changes show only after a power-off with the cord unplugged for a while */
            app->unplug_hint = 1;
            app->state = UI_ST_EXIT;
            break;
        }
        if (pressed & (UI_BTN_A | UI_BTN_B)) {
            app->note = UI_NOTE_NONE;
            run_status(app);
            break;
        }
        list_nav(app, pressed);
        break;

    case UI_ST_WORKING:
    case UI_ST_GAMEPAD:
    case UI_ST_EXIT:
        break;
    }
}

int ui_wants_gamepad(const ui_app *app)
{
    return app->state == UI_ST_GAMEPAD;
}

void ui_gamepad_done(ui_app *app)
{
    if (app->state != UI_ST_GAMEPAD)
        return;
    app->state = app->manifest && app->entries ? UI_ST_MAIN : UI_ST_FATAL;
}

int ui_wants_exit(const ui_app *app)
{
    return app->state == UI_ST_EXIT;
}

void ui_free(ui_app *app)
{
    if (app->manifest)
        kp_manifest_free(app->manifest);
    free(app->entries);
    app->manifest = NULL;
    app->entries = NULL;
    app->entry_count = 0;
}

/* ------------------------------------------------------------------ rendering */

static void row(ui_screen *s, int r, txt_style style) { scr_style(s, r, style); }

static void render_header(const ui_app *app, ui_screen *s)
{
    scr_printf(s, 0, "%s", KO ? "Wii U 한국어 패치" : "Wii U Korean Patch Installer");
    row(s, 0, TS_TITLE);
    if (app->manifest)
        scr_printf(s, 1, KO ? "패키지 %s %s  |  지역 %s  |  본체 버전 %s" : "Package %s %s | Region %s | System %s",
                   nz(app->manifest->package, "?"), nz(app->manifest->version, "?"), app->cfg.region, app->cfg.sysver);
    else
        scr_printf(s, 1, KO ? "지역 %s  |  본체 버전 %s" : "Region %s | System %s", app->cfg.region, app->cfg.sysver);
    row(s, 1, TS_DIM);
}

/* the - button changes the language on every screen that waits for the user */
static const char *lang_key(const ui_app *app)
{
    return app->cfg.lang_fixed ? "" : KO ? "   -: English" : "  -: Korean";
}

static void render_list(const ui_app *app, ui_screen *s, int results)
{
    size_t n = visible_count(app), i, idx;
    char label[160];

    if (n == 0) {
        scr_printf(s, LIST_FIRST_ROW, "%s", KO ? "이 본체에는 패키지의 파일이 없습니다." : "  (no package file is on this console)");
        return;
    }
    scr_printf(s, LIST_FIRST_ROW - 1, KO ? "%s\t파일 (%u개 중 %u-%u)" : "%s\tFile (%u files, %u-%u)",
               results ? (KO ? "결과" : "Result") : (KO ? "상태" : "State"), (unsigned)n, (unsigned)(app->scroll + 1),
               (unsigned)(app->scroll + UI_LIST_ROWS < n ? app->scroll + UI_LIST_ROWS : n));
    row(s, LIST_FIRST_ROW - 1, TS_DIM);
    for (i = 0; i < UI_LIST_ROWS && app->scroll + i < n; i++) {
        const ui_entry *e;
        const char *tag;
        int bad, r = LIST_FIRST_ROW + (int)i;
        idx = visible_nth(app, app->scroll + i);
        if (idx >= app->entry_count)
            break;
        e = &app->entries[idx];
        if (results)
            tag = e->has_result ? result_tag(app, e->result) : "-";
        else
            tag = state_tag(app, e->state);
        bad = results ? e->has_result && (e->result == KP_EV_FAILED || e->result == KP_EV_SKIP_MISMATCH ||
                                          e->result == KP_EV_SKIP_BACKUP || e->result == KP_EV_SKIP_KEY)
                      : e->state == KP_ST_UNKNOWN;
        file_label(app, label, sizeof(label), app->manifest ? app->manifest->files[idx].path : "", "\t", UI_COLS - 12);
        scr_printf(s, r, "%s\t%s", tag, label);
        row(s, r, app->scroll + i == app->sel ? TS_SELECTED : bad ? TS_BAD : TS_NORMAL);
    }
    idx = visible_nth(app, app->sel);
    if (idx < app->entry_count) {
        const ui_entry *e = &app->entries[idx];
        if (e->msg[0] && strncmp(e->msg, "owner ", 6) != 0) { /* (the owner note is for the log) */
            scr_printf(s, DETAIL_ROW, "  %s%s", e->recovered ? (KO ? "(복구함) " : "(recovered) ") : "", reason(app, e->msg));
        } else {
            txt_path(label, UI_COLS + 1, app->manifest ? app->manifest->files[idx].path : "", UI_COLS - 2);
            scr_printf(s, DETAIL_ROW, "  %s", label);
        }
        row(s, DETAIL_ROW, TS_DIM);
    }
}

static void render_fatal(const ui_app *app, ui_screen *s)
{
    size_t len = strlen(app->fatal_detail), off;
    int r = 4;
    switch (app->fatal) {
    case UI_FATAL_MOCHA:
        scr_printf(s, 3, "%s", KO ? "본체에 접근할 수 없습니다. 바뀐 것은 없습니다." : "Mocha/Aroma not available. Nothing was changed.");
        break;
    case UI_FATAL_INTERNAL:
        scr_printf(s, 3, "%s", KO ? "내부 오류: 경로가 없습니다." : "Internal error: paths not configured.");
        break;
    case UI_FATAL_PACKAGE:
        scr_printf(s, 3, KO ? "패치 파일을 불러오지 못했습니다 (%s)." : "Cannot load the patch package (%s).", error_text(app, app->fatal_code));
        break;
    case UI_FATAL_EMPTY: scr_printf(s, 3, "%s", KO ? "패치 패키지에 파일이 없습니다." : "The patch package lists no files."); break;
    case UI_FATAL_MEMORY: scr_printf(s, 3, "%s", KO ? "메모리가 부족합니다." : "Out of memory."); break;
    }
    row(s, 3, TS_BAD);
    for (off = 0; off < len && r < 7; off += UI_COLS, r++) {
        scr_printf(s, r, "%.*s", UI_COLS, app->fatal_detail + off);
        row(s, r, TS_DIM);
    }
    if (app->cfg.init_error) {
        scr_printf(s, 8, "%s", KO ? "Aroma 환경과 MochaPayload가 필요합니다." : "This app needs the Aroma environment with the Mocha payload");
        scr_printf(s, 9, "%s", KO ? "Aroma로 켠 Wii U 메뉴에서 실행해 주세요." : "(MochaPayload). Start it from the Aroma Wii U Menu.");
    } else {
        scr_printf(s, 8, "%s", KO ? "패키지 파일을 SD:/wiiu/kopatch/에 넣고 다시 실행해 주세요."
                                  : "Put the package files into SD:/wiiu/kopatch/ and start again.");
    }
    scr_printf(s, 10, "%s", KO ? "본체에서 바뀐 것은 없습니다." : "Nothing on the console was changed.");
    scr_printf(s, 17, "%s%s%s", KO ? "B: 나가기" : "B: exit", app->cfg.gamepad && !app->cfg.init_error ? (KO ? "   +: 게임패드 한국어" : "  +: GamePad Korean") : "",
               lang_key(app));
    row(s, 17, TS_KEYS);
}

static void render_main(const ui_app *app, ui_screen *s)
{
    unsigned missing = (unsigned)count_state(app, KP_ST_MISSING), unknown = (unsigned)count_state(app, KP_ST_UNKNOWN);
    scr_printf(s, 2, KO ? "설치 전 %u   설치됨 %u   이전 패치 %u   알 수 없음 %u" : "Original %u  Patched %u  Old patch %u  Unknown %u",
               (unsigned)count_state(app, KP_ST_ORIGINAL), (unsigned)count_state(app, KP_ST_PATCHED),
               (unsigned)count_state(app, KP_ST_OLD_PATCH), unknown);
    switch (app->font) {
    case UI_FONT_UNKNOWN:
        scr_printf(s, 3, KO ? "이 본체에 없는 파일 %u개 (다른 지역용이거나 설치되지 않은 앱)"
                            : "Not on this console: %u (other region or title not installed)", missing);
        row(s, 3, TS_DIM);
        break;
    case UI_FONT_NEW:
        scr_printf(s, 3, "%s", KO ? "시스템 글꼴: 새 글꼴을 쓰는 중" : "System font in use: the new Korean font");
        row(s, 3, TS_GOOD);
        break;
    case UI_FONT_RESTART:
        scr_printf(s, 3, "%s", KO ? "새 글꼴은 설치됐지만 본체는 아직 예전 글꼴을 쓰는 중 (전원을 완전히 껐다 켜기)"
                                  : "Font installed, but the console still uses the OLD one: power off");
        row(s, 3, TS_WARN);
        break;
    case UI_FONT_OLD:
        scr_printf(s, 3, "%s", KO ? "시스템 글꼴: 새 글꼴 설치 전" : "System font in use: not the new one");
        row(s, 3, TS_DIM);
        break;
    }
    row(s, 4, TS_WARN);
    if (app->note == UI_NOTE_NO_INSTALL) {
        scr_printf(s, 4, "%s", KO ? "새로 설치할 것이 없습니다. 이미 모두 설치되어 있습니다." : "Nothing to install: no original or old-patch files found.");
        if (unknown || (unsigned)app->entry_count == missing)
            scr_printf(s, 4, "%s", KO ? "설치할 수 있는 파일이 없습니다." : "Nothing to install: no original or old-patch files found.");
    } else if (app->note == UI_NOTE_NO_RESTORE)
        scr_printf(s, 4, "%s", KO ? "되돌릴 파일이 없습니다." : "Nothing to restore: no package file is on this console.");
    else if (app->status_rc < 0)
        scr_printf(s, 4, KO ? "상태 확인 오류: %s" : "Status check error: %s", error_text(app, app->status_rc));
    else if (app->status_report.leftovers > 0)
        scr_printf(s, 4, "%s", KO ? "중단된 설치가 있습니다! 전원을 끄기 전에 A나 X를 눌러 주세요."
                                  : "INTERRUPTED RUN: press A or X before turning the power off!");
    else if (unknown > 0)
        scr_printf(s, 4, "%s", !(app->pf && app->pf->fetch_original)
                                   ? (KO ? "알 수 없는 파일은 건드리지 않습니다." : "UNKNOWN files do not match: they will be left untouched.")
                                   : KO ? "알 수 없는 파일(다른 패치 등)은 A에서 원본으로 바꿀지 고를 수 있습니다."
                                        : "UNKNOWN files (another patch?): press A to choose what to do.");
    else if (app->cfg.gamepad) {
        scr_printf(s, 4, "%s", KO ? "게임패드 자체 화면(연결·설정 그림)도 한국어로 바꾸려면 + 를 누르세요."
                                  : "Press + to put the GamePad's own screens in Korean.");
        row(s, 4, TS_DIM);
    }
    render_list(app, s, 0);
    scr_printf(s, 16, "%s", KO ? "A: 설치 / 업데이트   X: 원본으로 되돌리기   Y: 다시 확인" : "A: install/update  X: restore backup  Y: check again");
    scr_printf(s, 17, "%s%s%s", KO ? "B: 나가기   ↑↓: 고르기   L/R: 넘기기" : "B: exit  Up/Down: select  L/R: page",
               app->cfg.gamepad ? (KO ? "   +: 게임패드" : "  +: GamePad") : "", lang_key(app));
    row(s, 16, TS_KEYS);
    row(s, 17, TS_KEYS);
}

static void render_confirm(const ui_app *app, ui_screen *s)
{
    char a[24], b[24];
    if (app->op == UI_OP_INSTALL) {
        scr_printf(s, 3, "%s", KO ? "한국어 패치를 설치할까요?" : "INSTALL / UPDATE THE KOREAN PATCH");
        scr_printf(s, 4, KO ? "새로 설치 %u개, 이전 패치 업데이트 %u개" : "Patch %u original file(s), update %u old-patch file(s).",
                   (unsigned)count_state(app, KP_ST_ORIGINAL), (unsigned)count_state(app, KP_ST_OLD_PATCH));
        scr_printf(s, 5, "%s", KO ? "원본은 먼저 SD:/wiiu/kopatch/backup/에 백업합니다." : "Originals are backed up first to SD:/wiiu/kopatch/backup/.");
        scr_printf(s, 6, "%s", KO ? "하나라도 준비가 안 된 파일이 있으면 아무것도 설치하지 않습니다." : "If any file is not ready, nothing is installed.");
        txt_size(b, sizeof(b), app->backup_need);
        if (app->sd_free_known) {
            txt_size(a, sizeof(a), app->sd_free);
            scr_printf(s, 7, KO ? "SD 빈 공간 %s, 백업에 필요한 공간 약 %s" : "SD free: %s  Backup needs about: %s", a, b);
            if (app->sd_free < app->backup_need + 1024u * 1024u) {
                scr_printf(s, 16, "%s", KO ? "SD 카드에 백업할 공간이 부족해 보입니다!" : "WARNING: the SD card looks too full for the backup!");
                row(s, 16, TS_BAD);
            }
        } else {
            scr_printf(s, 7, KO ? "SD 빈 공간 확인 못 함, 백업에 필요한 공간 약 %s" : "SD free: unknown  Backup needs about: %s", b);
        }
        row(s, 7, TS_DIM);
    } else {
        scr_printf(s, 3, "%s", KO ? "설치 전 파일로 되돌릴까요?" : "RESTORE ORIGINAL FILES FROM THE BACKUP");
        scr_printf(s, 4, "%s", KO ? "SD:/wiiu/kopatch/backup/의 원본을 본체에 다시 씁니다." : "Copies the originals in SD:/wiiu/kopatch/backup/ back to");
        scr_printf(s, 5, "%s", KO ? "확인된 백업만 쓰고, 백업은 지우지 않습니다." : "the system. Only verified backups are used; they are kept.");
        if (!(app->fetch_offer && app->fetch_on))
            scr_printf(s, 6, "%s", KO ? "백업이 없는 파일은 건너뜁니다." : "Files without a valid backup are skipped.");
    }
    if (app->fetch_offer) {
        unsigned unknown = (unsigned)count_state(app, KP_ST_UNKNOWN);
        const char *yes = app->fetch_on ? (KO ? "[예]" : "[yes]") : (KO ? "[아니요]" : "[no]");
        if (app->op == UI_OP_INSTALL && unknown > 0) {
            scr_printf(s, 8, KO ? "X: 알 수 없는 파일 %u개를 닌텐도 원본으로 바꾼 뒤 설치  %s"
                                : "X: put Nintendo's originals over %u unknown file(s)  %s", unknown, yes);
            scr_printf(s, 13, "%s", app->fetch_on
                           ? (KO ? "지금 파일은 backup-other/에 남깁니다. 인터넷 연결이 필요합니다."
                                 : "Current files are kept in backup-other/. Needs the Internet.")
                           : (KO ? "아니요: 설치하지 않고, 지금 파일의 사본만 backup-other/에 남깁니다."
                                 : "No: nothing is installed; copies go to backup-other/."));
        } else {
            scr_printf(s, 8, KO ? "X: 백업이 없으면 닌텐도 서버에서 원본 받기  %s" : "X: download originals that have no backup  %s", yes);
            scr_printf(s, 13, "%s", app->fetch_on ? (KO ? "받을 때는 인터넷 연결이 필요합니다." : "Downloading needs the Internet.") : "");
        }
        row(s, 8, app->fetch_on ? TS_GOOD : TS_WARN);
        row(s, 13, TS_DIM);
    }
    if (app->plug_offer) {
        const char *yes = app->plug_on ? (KO ? "[예]" : "[yes]") : (KO ? "[아니요]" : "[no]");
        if (app->op == UI_OP_RESTORE) {
            scr_printf(s, 9, KO ? "Y: SD 글꼴 플러그인도 끄기  %s" : "Y: also turn off the SD font plugin  %s", yes);
            scr_printf(s, 10, "%s", KO ? "kopatch-font.wps 이름을 kopatch-font.wps.off로 바꿉니다. 다시 시작하면 적용됩니다."
                                       : "Renames kopatch-font.wps to .wps.off; applies after a restart.");
        } else {
            scr_printf(s, 9, KO ? "Y: SD 글꼴 플러그인 다시 켜기  %s" : "Y: turn the SD font plugin back on  %s", yes);
            scr_printf(s, 10, "%s", KO ? "kopatch-font.wps.off 이름을 kopatch-font.wps로 되돌립니다. 다시 시작하면 적용됩니다."
                                       : "Renames kopatch-font.wps.off to .wps; applies after a restart.");
        }
        row(s, 9, app->plug_on ? TS_GOOD : TS_NORMAL);
        row(s, 10, TS_DIM);
    }
    row(s, 3, TS_TITLE);
    scr_printf(s, 11, "%s", KO ? "설치하는 동안 전원을 끄거나 SD 카드를 빼지 마세요." : "Do NOT turn off the console or remove the SD card while");
    scr_printf(s, 12, "%s", KO ? "그동안 HOME 버튼은 눌러도 반응하지 않습니다." : "files are written. The HOME button is disabled meanwhile.");
    row(s, 11, TS_WARN);
    row(s, 12, TS_WARN);
    scr_printf(s, 14, KO ? "A를 %u초 동안 누르고 있으면 시작합니다." : "Hold A for %u seconds to start:", UI_CONFIRM_HOLD_MS / 1000u);
    scr_bar(s, 15, app->hold_ms, UI_CONFIRM_HOLD_MS);
    scr_printf(s, 17, "%s%s", KO ? "B: 취소" : "B: cancel", lang_key(app));
    row(s, 17, TS_KEYS);
}

static void render_working(const ui_app *app, ui_screen *s)
{
    char label[160];
    const char *tag;
    int pct;
    s->busy_row = 13;
    s->busy_since = app->busy_since;
    scr_tick(s, now_ms(app));
    row(s, 3, TS_TITLE);
    if (app->running == UI_OP_NONE) {
        scr_printf(s, 3, "%s", KO ? "패치 파일을 불러오는 중" : "Loading package from SD:/wiiu/kopatch/ ...");
        return;
    }
    if (app->running == UI_OP_SPACE) {
        scr_printf(s, 3, "%s", KO ? "SD 카드의 빈 공간을 확인하는 중" : "Checking the free space of the SD card...");
        scr_printf(s, 5, "%s", KO ? "SD 카드가 크면 조금 걸립니다. 아직 아무것도 쓰지 않았습니다." : "Large cards take a while. Nothing is written yet.");
        return;
    }
    if (app->running == UI_OP_STATUS) {
        scr_printf(s, 3, "%s", KO ? "본체 파일을 확인하는 중 (읽기만 합니다)" : "Checking files (read only)...");
    } else {
        int inst = app->running == UI_OP_INSTALL;
        scr_printf(s, 3, "%s", inst ? (KO ? "한국어 패치를 설치하는 중" : "INSTALLING - please wait.") : (KO ? "원본으로 되돌리는 중" : "RESTORING - please wait."));
        scr_printf(s, 4, "%s", KO ? "전원을 끄거나 SD 카드를 빼지 마세요." : "Do NOT turn off the console or remove the SD card.");
        scr_printf(s, 5, "%s", KO ? "끝날 때까지 HOME 버튼은 반응하지 않습니다." : "The HOME button is disabled until this finishes.");
        row(s, 4, TS_WARN);
        row(s, 5, TS_DIM);
        if (app->space)
            scr_printf(s, 7, "%s", app->space == 2 ? (KO ? "1/2 단계: 본체의 빈 공간 확인" : "Step 1 of 2: checking the free space of the system storage")
                                                   : (KO ? "1/2 단계: SD 카드의 빈 공간 확인" : "Step 1 of 2: checking the free space of the SD card"));
        else if (app->checking)
            scr_printf(s, 7, "%s", KO ? "1/2 단계: 파일 점검 (아직 아무것도 쓰지 않았습니다)" : "Step 1 of 2: checking every file; nothing is written yet.");
        else if (inst)
            scr_printf(s, 7, "%s", KO ? "2/2 단계: 본체에 쓰는 중" : "Step 2 of 2: writing to the console");
    }
    if (app->fetching) {
        scr_printf(s, 6, "%s", KO ? "닌텐도 서버에서 원본을 받는 중 (파일에 따라 몇 분)" : "Downloading an original from Nintendo's server...");
        row(s, 6, TS_GOOD);
    }
    pct = app->prog_total ? (int)(app->prog_done * 100 / app->prog_total) : 0;
    scr_printf(s, 8, KO ? "%u / %u개  (%d%%)" : "File %u of %u  (%d%%)", (unsigned)app->prog_done, (unsigned)app->prog_total, pct);
    scr_bar(s, 9, app->prog_done, app->prog_total);
    if (app->prog_path) {
        file_label(app, label, sizeof(label), app->prog_path, "  ", UI_COLS - 10);
        scr_printf(s, 10, app->writing ? (KO ? "지금: %s" : "Now:  %s") : "%s", label);
        if (app->writing && strstr(app->prog_path, "/CafeStd.ttf")) {
            scr_printf(s, 11, "%s", KO ? "글꼴은 파일이 커서 20초쯤 걸립니다." : "The font is a big file: this takes about 20 seconds.");
            row(s, 11, TS_DIM);
        }
    }
    if (app->last_path && !s->line[11][0] && !app->checking && app->running != UI_OP_STATUS) {
        tag = result_tag(app, app->last_kind);
        file_label(app, label, sizeof(label), app->last_path, "  ", UI_COLS - 16);
        scr_printf(s, 11, KO ? "방금: %s (%s)" : "Last: %s (%s)", label, tag);
        row(s, 11, TS_DIM);
    }
}

/* the SD font plugin step, behind the counts of the report (English is short: 66 columns) */
static const char *plug_text(const ui_app *app)
{
    int inst = app->op == UI_OP_INSTALL;
    switch (app->plug_result) {
    case UI_PLUG_NONE: return "";
    case UI_PLUG_DONE:
        return inst ? (KO ? "   SD 글꼴 플러그인 켬 (재시작 후 적용)" : "  Plugin: on")
                    : (KO ? "   SD 글꼴 플러그인 끔 (재시작 후 적용)" : "  Plugin: off");
    case UI_PLUG_KEPT: return KO ? "   SD 글꼴 플러그인 그대로 둠 (문제가 있어서)" : "  Plugin: kept";
    case UI_PLUG_ERROR: return KO ? "   SD 글꼴 플러그인 이름 바꾸기 실패" : "  Plugin: ERROR";
    }
    return "";
}

static void render_report(const ui_app *app, ui_screen *s)
{
    const kp_report *r = &app->op_report;
    int inst = app->op == UI_OP_INSTALL, good = 0;
    const char *what = inst ? (KO ? "설치" : "Install") : (KO ? "되돌리기" : "Restore");
    if (app->op_rc == KP_E_NOTREADY)
        scr_printf(s, 2, "%s", KO ? "설치하지 않았습니다: 준비가 안 된 파일이 있습니다 (실패/건너뜀)."
                                  : "NOTHING WAS INSTALLED: some files are not ready (FAILED/SKIP).");
    else if (app->op_rc == KP_E_FONT)
        scr_printf(s, 2, "%s", KO ? "멈췄습니다: 한글 글꼴을 설치하지 못했습니다." : "STOPPED: the Korean font could not be installed.");
    else if (app->op_rc < 0)
        scr_printf(s, 2, KO ? "%s 중 오류로 멈췄습니다: %s" : "%s stopped with an error: %s", what, error_text(app, app->op_rc));
    else if (r->failed || r->skipped)
        scr_printf(s, 2, KO ? "%s는 끝났지만 문제가 있습니다. 아래 실패/건너뜀을 보세요." : "%s finished with problems - see FAILED/SKIP below.", what);
    else {
        good = 1;
        if (r->fetched)
            scr_printf(s, 2, KO ? "%s가 끝났습니다. 모두 정상입니다. (원본 %u개 내려받음)" : "%s finished successfully. Originals downloaded: %u",
                       what, (unsigned)r->fetched);
        else
            scr_printf(s, 2, KO ? "%s가 끝났습니다. 모두 정상입니다." : "%s finished successfully.", what);
    }
    row(s, 2, good ? TS_GOOD : TS_BAD);
    scr_printf(s, 3, KO ? "설치함 %u   새로 바꿈 %u   이미 설치됨 %u   되돌림 %u   이미 원본 %u" : "Applied %u  Updated %u  Already %u  Restored %u  Orig-ok %u",
               (unsigned)r->applied, (unsigned)r->updated, (unsigned)r->already, (unsigned)r->restored, (unsigned)r->already_original);
    scr_printf(s, 4, KO ? "건너뜀 %u   실패 %u   없음 %u   복구함 %u%s" : "Skipped %u  Failed %u  Absent %u  Recovered %u%s",
               (unsigned)r->skipped, (unsigned)r->failed, (unsigned)r->missing, (unsigned)r->recovered, plug_text(app));
    if (app->plug_result == UI_PLUG_KEPT || app->plug_result == UI_PLUG_ERROR)
        row(s, 4, TS_WARN);
    render_list(app, s, 1);
    if (good) {
        /* turning off is not enough: on the tested console the new font came only after unplugging it */
        scr_printf(s, 16, "%s", KO ? "B로 끝낸 뒤 전원 버튼으로 본체를 끄고, 전원 코드를 뽑고 10초 뒤 다시 꽂은 다음 켜세요."
                                   : "B exits. Then power off, unplug it 10 s, plug in, turn on.");
        row(s, 16, TS_WARN);
    } else if (app->op_rc != KP_E_NOTREADY) {
        scr_printf(s, 16, "%s", KO ? "전원을 끄지 말고 이 화면을 사진으로 남겨 주세요." : "Do not turn the console off yet; take a photo of this screen.");
        row(s, 16, TS_WARN);
    }
    if (good)
        scr_printf(s, 17, KO ? "B: 끝내기   A: 처음으로   기록: %s" : "B: exit  A: back  Log: %s", app->cfg.log_display);
    else
        scr_printf(s, 17, KO ? "A/B: 처음으로   기록: %s" : "A/B: menu  Log: %s", app->cfg.log_display);
    row(s, 17, TS_KEYS);
}

void ui_render(const ui_app *app, ui_screen *s)
{
    scr_clear(s);
    s->lang = app->lang;
    render_header(app, s);
    switch (app->state) {
    case UI_ST_FATAL: render_fatal(app, s); break;
    case UI_ST_MAIN: render_main(app, s); break;
    case UI_ST_CONFIRM: render_confirm(app, s); break;
    case UI_ST_WORKING: render_working(app, s); break;
    case UI_ST_REPORT: render_report(app, s); break;
    case UI_ST_GAMEPAD: break; /* the GamePad screen draws itself */
    case UI_ST_EXIT:
        scr_printf(s, 3, "%s", KO ? "나가는 중" : "Exiting...");
        if (app->unplug_hint) {
            scr_printf(s, 5, "%s", KO ? "전원 버튼으로 본체를 끄고, 전원 코드를 뽑고 10초 뒤 다시 꽂은 다음 켜세요." : "Now power off, unplug it 10 s, plug it in and turn it on.");
            row(s, 5, TS_WARN);
        }
        break;
    }
}
