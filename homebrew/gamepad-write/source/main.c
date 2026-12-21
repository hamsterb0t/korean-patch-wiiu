/* GamePad Korean: writes the GamePad's language pictures (never its firmware) in one go, for any console (Japan, America, Europe) and the
 * language it is set to, and puts the console's own pictures back whenever wanted. The Korean file is made here from the console's own
 * lang_NN.bin and a patch on the SD card (core/kodiff.c), and both are checked against known SHA-256 (glue.c, langs.h).
 * Only the last byte of the file's number is new each time (glue_mark): the system sends nothing when the GamePad has the same number
 * already, and the GamePad's number tells afterwards what it has. Built without LIVE it only rehearses: every check, nothing is sent.
 * The order of a run and every reason to stop are in core/langcore.c, the console calls in pad.c. */
#include <errno.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <coreinit/time.h>

#include "../../src/platform_wiiu.h"
#include "../core/kodiff.h"
#include "glue.h"
#include "pad.h"

#define TEMP "usr/tmp/kopatch_lang.bin"
#define SYSTEM "/vol/storage_mlc01/"
#define FILES "fs:/vol/external01/wiiu/kopatch/gamepad/"
#define PATCH_MAX (8u << 20)
#define HOLD_MS 3000

#ifdef LIVE
#define DRY 0
#define NAME "게임패드 한국어"
#else
#define DRY 1
#define NAME "게임패드 한국어 (연습용 - 쓰지 않음)"
#endif

/* the two things this app does, in the order of the screen */
static const int ROW_JOB[2] = {JOB_ALL, JOB_ORIGINAL};
static const char *const JOB_NAME[JOBS] = {"원본으로 되돌리기", "", "한국어로 바꾸기"};
static const char *const LANG_NAME[LANGUAGES] = {"영어(미국)", "프랑스어(캐나다)", "스페인어(중남미)", "포르투갈어(브라질)", "영어(유럽)", "프랑스어", "스페인어", "포르투갈어", "네덜란드어", "이탈리아어", "독일어", "러시아어", "일본어"};

static FILE *s_log;
static uint8_t *s_original, *s_new, *s_scratch, *s_patch;
static size_t s_size;                                         /* of the GamePad language's file */
static ui_screen s_scr;
static pad_info s_pad;
static char s_problem[200], s_why[JOBS][64];
static int s_file_ok[JOBS], s_unfinished;
static int s_locked;                                          /* a run of this start ended unsure: nothing more until the console starts again */
static int s_written;                                         /* something was activated since the start of the app */
static int s_now;                                             /* the job that runs */
static const char *s_job;

static void say(const char *fmt, ...)
{
    va_list a;
    if (!s_log) return;
    fprintf(s_log, "%8llu ", (unsigned long long)OSTicksToMilliseconds(OSGetSystemTime()));
    va_start(a, fmt); vfprintf(s_log, fmt, a); va_end(a);
    fputc('\n', s_log);
    fflush(s_log);
}

/* ---------------------------------------------------------------- screens */

static void page(const char *keys)
{
    scr_clear(&s_scr);
    s_scr.lang = UI_LANG_KO;
    scr_printf(&s_scr, 0, "%s", NAME);
    scr_style(&s_scr, 0, TS_TITLE);
    scr_printf(&s_scr, UI_ROWS - 1, "%s", keys);
    scr_style(&s_scr, UI_ROWS - 1, TS_KEYS);
}
static void row(int r, txt_style st, const char *fmt, ...)
{
    char b[UI_LINE];
    va_list a;
    va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    scr_printf(&s_scr, r, "%s", b);
    scr_style(&s_scr, r, st);
}

/* One frame; 0 = the app has to end. */
static int s_alive = 1;
static uint32_t frame(uint32_t *held)
{
    *held = 0;
    wiiu_present(&s_scr);
    if (!wiiu_running()) { s_alive = 0; return 0; }
    return wiiu_poll(held);
}
static uint32_t wait_key(uint32_t keys)
{
    for (uint32_t held, p; ; ) {
        p = frame(&held);
        if (!s_alive) return 0;
        if (p & keys) return p & keys;
    }
}

/* ---------------------------------------------------------------- files */

static int load(const char *path, uint8_t *to, size_t size)   /* 0 = exactly size bytes */
{
    FILE *f = fopen(path, "rb");
    if (!f) return errno ? errno : -1;
    setvbuf(f, NULL, _IONBF, 0);
    const size_t n = fread(to, 1, size + 1, f);
    const int bad = ferror(f);
    fclose(f);
    return bad ? EIO : n != size ? -2 : 0;
}

static void title_path(char *out, size_t n, int lang)         /* the console's own file of this language */
{
    snprintf(out, n, WIIU_MLC_ROOT "/sys/title/00050010/1004%s/content/lang_%02d.bin", lang == 12 ? "4000" : lang < 4 ? "4100" : "4200", lang);
}

/* s_new = the Korean file: the console's original with the patch from the SD card. 0 = made and checked. */
static int make_korean(char *why, size_t n)
{
    char path[128];
    snprintf(path, sizeof path, FILES "ko_%02d.kpd", s_pad.lang);
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(why, n, "파일 없음 (ko_%02d.kpd)", s_pad.lang); return -1; }
    setvbuf(f, NULL, _IONBF, 0);
    const size_t got = fread(s_patch, 1, PATCH_MAX, f);
    const int bad = ferror(f) || got == PATCH_MAX;
    fclose(f);
    if (bad) { snprintf(why, n, "파일을 읽지 못함"); return -2; }
    memset(s_new, 0, MAX_SIZE);                               /* nothing of an earlier look stays in it when the patch does not fit */
    const kd_err e = kd_apply(s_patch, got, s_original, s_size, s_new, MAX_SIZE, glue_sha(JOB_ORIGINAL, s_pad.lang), glue_sha(JOB_ALL, s_pad.lang));
    if (e != KD_OK) { snprintf(why, n, "파일이 맞지 않음 (%s)", kd_err_name(e)); return -3; }
    if (glue_file(JOB_ALL, s_pad.lang, s_new, s_size, s_original, s_size, why, n)) return -4;
    return 0;
}

static int stage(void)                                        /* s_new -> the system storage's folder for temporary files */
{
    FILE *f = fopen(WIIU_MLC_ROOT "/" TEMP, "wb");
    if (!f) return errno ? errno : -1;
    setvbuf(f, NULL, _IONBF, 0);
    int rc = fwrite(s_new, 1, s_size, f) == s_size ? 0 : EIO;
    if (fclose(f) && !rc) rc = EIO;
    return rc;                                                /* the core reads the file again and compares its SHA-256 */
}

/* progress.txt only tells what happened: "begin" right before the first change to the GamePad, then "done" or "nothing". The GamePad
 * itself (its number and half) is what decides what may be done next. */
static void read_progress(void)
{
    char line[64];
    int j;
    s_unfinished = 0;
    FILE *f = fopen(FILES "progress.txt", "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "begin %d", &j) == 1) s_unfinished = 1;
        if (sscanf(line, "done %d", &j) == 1 || sscanf(line, "nothing %d", &j) == 1) s_unfinished = 0;
    }
    fclose(f);
}
static int add_progress(const char *what, int job)            /* 0 = it is on the SD card */
{
    FILE *f = fopen(FILES "progress.txt", "a");
    if (!f) return -1;
    const int bad = fprintf(f, "%s %d\n", what, job) < 0;
    return fclose(f) || bad;
}
/* Written before the first change: without it nothing starts. */
static int mark_begin(void) { return add_progress("begin", s_now); }

/* ---------------------------------------------------------------- checks */

static void look(void)
{
    char path[128];
    int32_t rc = 0;
    page("");
    row(4, TS_NORMAL, "게임패드와 파일을 확인하고 있습니다.");
    s_scr.busy_row = 6;
    s_scr.busy_since = wiiu_ui_platform()->now_ms(NULL);
    wiiu_present(&s_scr);
    s_problem[0] = 0;
    memset(s_file_ok, 0, sizeof s_file_ok);
    memset(s_why, 0, sizeof s_why);
    read_progress();
    const int r = pad_read(&s_pad, &rc);
    say("pad: step %d rc %d language %d version %04x.%02x bank %d firmware %08x battery %d", r, (int)rc, s_pad.lang, s_pad.version, (unsigned)s_pad.mark & 0xFF, s_pad.bank,
        (unsigned)s_pad.firmware, pad_battery());
    if (r) { snprintf(s_problem, sizeof s_problem, "게임패드 정보를 읽지 못했습니다. (%d, %d)", r, (int)rc); return; }
    s_size = glue_size(s_pad.lang);
    if (!s_size || s_pad.version != 0x1702) {
        snprintf(s_problem, sizeof s_problem, "이 앱이 모르는 게임패드 데이터입니다. (언어 %d, 버전 %04x)", s_pad.lang, s_pad.version);
        return;
    }
    title_path(path, sizeof path, s_pad.lang);
    int e = load(path, s_original, s_size);
    if (e) { snprintf(s_problem, sizeof s_problem, "본체의 원본 파일을 읽지 못했습니다. (lang_%02d.bin, %d)", s_pad.lang, e); say("original: %d", e); return; }
    if (glue_file(JOB_ORIGINAL, s_pad.lang, s_original, s_size, s_original, s_size, s_why[JOB_ORIGINAL], sizeof s_why[JOB_ORIGINAL])) {
        snprintf(s_problem, sizeof s_problem, "본체의 원본 파일이 예상과 다릅니다. (lang_%02d.bin, %s)", s_pad.lang, s_why[JOB_ORIGINAL]);
        say("original: %s", s_why[JOB_ORIGINAL]);
        return;
    }
    s_file_ok[JOB_ORIGINAL] = 1;
    e = make_korean(s_why[JOB_ALL], sizeof s_why[JOB_ALL]);
    s_file_ok[JOB_ALL] = !e;
    say("korean for language %d: %s (%d)", s_pad.lang, e ? s_why[JOB_ALL] : "ok", e);
}

/* The same value for about a second: 1 = the charger is in (PAD_CHARGING), 4..6 = it is out and there is enough. Nothing else counts, so a
 * level that changes by itself is never taken for the charger. -1 = not shown, the app ends, B or the time is over. */
static int battery_value(int charging)
{
    int last = -1, same = 0;
    for (int frames = 0; frames < 60 * 90; frames++) {
        uint32_t held;
        const uint32_t p = frame(&held);
        if (!s_alive || (p & UI_BTN_B)) return -1;
        const int v = wiiu_battery();                          /* (of the input frame() read: there is no newer one yet) */
        if (v < 0) continue;
        if (v != last) say("battery value %d", v);
        same = v == last ? same + 1 : 0;
        last = v;
        if (same <= 45) continue;
        if (charging ? v == PAD_CHARGING : v >= 4 && v <= 6) return v;
        if (!charging && v != PAD_CHARGING) break;             /* too low, or a value that was never seen */
        row(9, TS_WARN, charging ? "아직 충전기가 꽂히지 않았습니다. (값 %d)" : "아직 충전기가 꽂혀 있습니다. 뽑아 주세요. (값 %d)", v);
    }
    say("battery: no usable value (last %d, charging %d)", last, charging);
    page("A 처음으로");
    if (last < 0) row(3, TS_WARN, "게임패드의 배터리 값을 읽지 못했습니다.");
    else if (charging) row(3, TS_WARN, "충전기를 확인하지 못했습니다. (값 %d)", last);
    else if (last == PAD_CHARGING) row(3, TS_WARN, "충전기를 뽑은 것을 확인하지 못했습니다.");
    else row(3, TS_WARN, "배터리가 부족하거나 모르는 값입니다. 충전한 뒤 다시 하세요. (값 %d)", last);
    row(5, TS_NORMAL, "이번에는 게임패드에 아무것도 쓰지 않았습니다.");
    row(7, TS_DIM, "기록: SD:/wiiu/kopatch/gamepad/log.txt");
    wait_key(UI_BTN_A);
    return -1;
}

static int charger_check(int *without)
{
    page("B 취소");
    row(3, TS_NORMAL, "충전기 확인 1/2");
    row(5, TS_WARN, "게임패드의 충전기를 뽑고 A를 누르세요.");
    row(7, TS_DIM, "배터리가 충분한지 확인하기 위한 것입니다.");
    if (wait_key(UI_BTN_A | UI_BTN_B) != UI_BTN_A) return 0;
    row(9, TS_NORMAL, "확인하고 있습니다.");
    for (int i = 0; i < 120; i++) { uint32_t h; frame(&h); if (!s_alive) return 0; }   /* the value follows the plug after a moment */
    *without = battery_value(0);
    say("battery without the charger: %d", *without);
    if (*without < 0) return 0;
    page("B 취소");
    row(3, TS_NORMAL, "충전기 확인 2/2");
    row(5, TS_WARN, "충전기를 다시 꽂고 기다리세요. 끝날 때까지 뽑지 마세요.");
    row(7, TS_DIM, "꽂힌 것이 확인되면 자동으로 넘어갑니다. (뽑았을 때 값 %d)", *without);
    const int with = battery_value(1);
    say("battery with the charger: %d", with);
    return with >= 0;
}

/* During the transfer the GamePad shows nothing: make sure the TV can be read. The answer is only on the TV. */
static int tv_check(void)
{
    static const struct { uint32_t key; const char *name; } K[] = {{UI_BTN_UP, "위"}, {UI_BTN_DOWN, "아래"}, {UI_BTN_LEFT, "왼쪽"}, {UI_BTN_RIGHT, "오른쪽"}, {UI_BTN_X, "X"}, {UI_BTN_Y, "Y"}};
    page("B 취소");
    row(3, TS_NORMAL, "TV 확인");
    row(5, TS_WARN, "곧 게임패드 화면이 꺼집니다. TV에 나오는 버튼을 차례로 누르세요.");
    row(7, TS_DIM, "쓰는 동안 안내가 TV에만 나오기 때문입니다. A를 누르면 시작합니다.");
    if (wait_key(UI_BTN_A | UI_BTN_B) != UI_BTN_A) return 0;
    pad_screen(0);
    uint32_t t = (uint32_t)OSGetSystemTime() >> 4;
    int ok = 0, missed = 0;
    while (s_alive && ok < 3 && missed < 3) {
        t = t * 1103515245u + 12345u;
        const int k = (int)((t >> 16) % (sizeof K / sizeof *K));
        page("B 취소");
        row(5, TS_TITLE, "%d/3   [ %s ] 버튼을 누르세요.", ok + 1, K[k].name);
        const uint32_t all = UI_BTN_UP | UI_BTN_DOWN | UI_BTN_LEFT | UI_BTN_RIGHT | UI_BTN_X | UI_BTN_Y | UI_BTN_A | UI_BTN_B;
        const uint32_t p = wait_key(all);
        if (p & UI_BTN_B) break;
        if (p == K[k].key) ok++; else { ok = 0; missed++; }
    }
    pad_screen(1);
    say("tv check: %d right, %d wrong", ok, missed);
    return s_alive && ok == 3;
}

static int hold_a(int job)
{
    page("A 3초 동안 누르기: 시작    B 취소");
    row(3, TS_TITLE, "%s", JOB_NAME[job]);
    row(5, TS_NORMAL, DRY ? "연습용이라 게임패드에는 아무것도 쓰지 않습니다." : "게임패드의 화면 그림 데이터를 씁니다. 펌웨어는 건드리지 않습니다.");
    row(7, TS_WARN, "끝날 때까지 전원을 끄거나 충전기를 뽑지 마세요.");
    row(8, TS_WARN, "게임패드를 본체 가까이에 두세요.");
    row(10, TS_DIM, "게임패드 화면이 잠시 꺼지거나 끊긴 것처럼 보이는 것은 정상입니다. 안내는 TV에 나옵니다.");
    uint64_t from = 0;
    int armed = 0;
    for (;;) {
        uint32_t held;
        const uint32_t p = frame(&held);
        if (!s_alive || (p & UI_BTN_B)) return 0;
        const uint64_t now = wiiu_ui_platform()->now_ms(NULL);
        if (!(held & UI_BTN_A)) { armed = 1; from = 0; }
        else if (armed && !from) from = now;
        scr_bar(&s_scr, 13, from ? now - from : 0, HOLD_MS);
        if (from && now - from >= HOLD_MS) return 1;
    }
}

static void show_step(int step, int percent)
{
    static const char *const TEXT[] = {"마지막으로 확인하고 있습니다.", "게임패드를 준비하고 있습니다.", "그림 데이터를 보내고 있습니다.", "새 데이터로 바꾸고 있습니다.", "게임패드를 평소 상태로 돌리고 있습니다."};
    static int last = -1;
    if (step != last) { say("step %d", step); last = step; s_scr.busy_since = wiiu_ui_platform()->now_ms(NULL); }
    const uint64_t since = s_scr.busy_since;
    page("전원을 끄거나 충전기를 뽑지 마세요.");
    row(3, TS_TITLE, "%s", s_job);
    row(6, TS_NORMAL, "%d/5  %s", step + 1, TEXT[step]);
    if (step == STEP_SEND && percent >= 0) { scr_bar(&s_scr, 8, (uint64_t)percent, 100); row(9, TS_DIM, "%d%%", percent); }
    s_scr.busy_row = 11;
    s_scr.busy_since = since;
    wiiu_present(&s_scr);
}

/* What the GamePad has now (its number: glue_mark; 0 = what the console sent) is never written again. */
static int has_now(int job) { return glue_has(job, s_pad.mark); }
static int pad_original(void) { return (s_pad.mark & 3) == 0 || has_now(JOB_ORIGINAL); }
/* Korean of a later revision than this app knows: left alone (the way back stays open) */
static int newer(void) { return (s_pad.mark & 3) == 3 && (s_pad.mark >> 3) > KOREAN_REVISION; }
static int may_run(int job) { return !s_locked && s_file_ok[job] && (DRY || (job == JOB_ALL ? !has_now(JOB_ALL) && !newer() : !pad_original())); }

static const char *state_text(void)
{
    switch (s_pad.mark & 3) {
    case 0: return "원본 (본체가 보낸 그림)";
    case 1: return "원본";
    case 2: return "시험용 (그림 1장만 한국어)";
    default: return has_now(JOB_ALL) ? "한국어" : newer() ? "한국어 (이 앱보다 새 판)" : "한국어 (예전 판)";
    }
}

static void run(int job)
{
    char why[96];
    int without = -1;
    run_result res;
    memset(&res, 0, sizeof res);
    say("job %d (%s), language %d", job, DRY ? "rehearsal" : "LIVE", s_pad.lang);
    if (!charger_check(&without) || !tv_check() || !hold_a(job)) { say("cancelled"); return; }
    s_job = JOB_NAME[job];
    s_now = job;
    wiiu_ui_platform()->set_busy(NULL, 1);
    show_step(STEP_CHECK, -1);
    run_args a = {.job = job, .dry_run = DRY, .original = s_original, .size = s_size, .lang = s_pad.lang, .mark_byte = DRY ? 0 : glue_mark(job, s_pad.mark),
                  .scratch = s_scratch, .battery = without, .mark = DRY ? NULL : mark_begin, .log = say, .step = show_step,
                  .system_path = SYSTEM TEMP, .file_path = WIIU_MLC_ROOT "/" TEMP};
    /* the file again, from the start: what was checked a moment ago is not trusted */
    char path[128];
    int e;
    title_path(path, sizeof path, s_pad.lang);
    strcpy(why, "read");
    if (!(e = load(path, s_original, s_size)) && glue_file(JOB_ORIGINAL, s_pad.lang, s_original, s_size, s_original, s_size, why, sizeof why)) e = -3;
    if (!e && job == JOB_ORIGINAL) memcpy(s_new, s_original, s_size);
    if (!e && job == JOB_ALL && make_korean(why, sizeof why)) e = -4;
    if (!e && glue_file(job, s_pad.lang, s_new, s_size, s_original, s_size, why, sizeof why)) e = -5;
    if (!e && DRY) {                                          /* a rehearsal leaves the console storage alone: the core checks a copy on the SD card */
        snprintf(path, sizeof path, FILES "rehearsal.bin");
        strcpy(why, "SD write");
        FILE *f = fopen(path, "wb");
        e = !f || fwrite(s_new, 1, s_size, f) != s_size;
        if (f && fclose(f)) e = 1;
        a.file_path = path;
    } else if (!e) {
        s_new[3] = (uint8_t)a.mark_byte;
        strcpy(why, "copy");
        e = stage();
        say("temporary file, number %02x: %d", s_new[3], e);
    }
    const int ready = !e;
    if (e) { say("file: %s %d", why, e); snprintf(res.text, sizeof res.text, "파일을 준비하지 못했습니다. 게임패드는 쓰기 전 그대로입니다. (%s, %d)", why, e); }
    res.normal = 1;
    if (ready) glue_run(&a, &res);
    if (!DRY && job == JOB_ORIGINAL && res.ok) snprintf(res.text, sizeof res.text, "원본 그림을 썼습니다. 게임패드 그림이 원래대로 돌아왔습니다.");
    if (!DRY && job == JOB_ALL && res.ok) snprintf(res.text, sizeof res.text, "게임패드 그림을 한국어로 바꿨습니다.");
    say("result: ok %d written %d unsure %d stage %d code %d normal %d busy %d: %s", res.ok, res.written, res.unsure, res.stage, (int)res.code, res.normal, pad_busy(), res.text);
    if (res.written) s_written = 1;
    if (!DRY && res.ok && res.written) add_progress("done", job);
    /* The answer of a transfer is written into this program, and a GamePad in the update state has no buttons: nothing goes on before both
     * are over. Home and the automatic power-off stay off; the power button always works. */
    for (int i = 0; pad_busy() || !res.normal; i++) {
        page("계속 안 되면 본체 전원 버튼을 4초 이상 눌러 끄세요.");
        row(3, TS_TITLE, "%s", s_job);
        row(5, res.unsure || res.written ? TS_BAD : TS_WARN, "%s", res.text);
        row(7, TS_WARN, i < 60 ? "게임패드를 기다리고 있습니다. 3분쯤 더 기다려 주세요." : "게임패드의 응답이 오지 않았습니다. 이 화면을 사진으로 찍어 두세요.");
        row(9, TS_DIM, "기록: SD:/wiiu/kopatch/gamepad/log.txt");
        wiiu_present(&s_scr);
        if (!pad_busy() && i % 2 == 0) {
            const int32_t rc = pad_state(0);
            say("normal state again: %d", (int)rc);
            if (!rc) {
                res.normal = 1;
                if (!res.written && !res.unsure) snprintf(res.text, sizeof res.text, "쓰기를 중단했습니다. 패드는 쓰기 전 화면 그대로이고 평소 상태로 돌아왔습니다.");
            }
        }
        usleep(3000000);
    }
    if (!DRY && ready && !res.written && !res.unsure) add_progress("nothing", job);
    if (!DRY) { const int gone = unlink(WIIU_MLC_ROOT "/" TEMP); say("temporary file removed: %d", gone); }
    else unlink(FILES "rehearsal.bin");
    if (res.unsure) s_locked = 1;
    wiiu_ui_platform()->set_busy(NULL, 0);
    page("A 처음으로");
    row(3, TS_TITLE, "%s", s_job);
    row(5, res.ok ? TS_GOOD : res.unsure ? TS_BAD : TS_WARN, "%s", res.text);
    if (!res.ok) row(7, TS_DIM, "단계 %d, 코드 %d", res.stage, (int)res.code);
    if (res.unsure) row(8, TS_DIM, "본체를 껐다 켠 뒤 이 앱을 다시 열면 게임패드에 무엇이 있는지 보여 줍니다.");
    row(9, TS_DIM, "기록: SD:/wiiu/kopatch/gamepad/log.txt");
    wait_key(UI_BTN_A);
}

#ifdef KOPATCH_COMBINED
/* Inside the system patch installer (homebrew/src/main.c): the console, Mocha and the screen are the installer's, B goes back to it. */
#define BACK "B 돌아가기"
int gamepad_screen(void)
{
    char err[160] = "";
    int sel = 0, exiting = 0;
    s_alive = 1; s_problem[0] = 0; s_written = 0; s_locked = 0;
    const int mocha = 1;
#else
#define BACK "B 나가기"
int main(int argc, char **argv)
{
    char err[160] = "";
    int sel = 0, exiting = 0;
    (void)argc; (void)argv;
    s_alive = 1; s_problem[0] = 0; s_written = 0; s_locked = 0;
    wiiu_core_init();
    const int mocha = wiiu_mocha_init(err, sizeof err) == 0;
#endif
    mkdir(WIIU_SD_BASE, 0777);
    mkdir(WIIU_SD_BASE "/gamepad", 0777);
    s_log = fopen(FILES "log.txt", "a");
    say("---- start, %s", DRY ? "rehearsal build" : "LIVE build");
    s_original = memalign(64, MAX_SIZE + 64); s_new = memalign(64, MAX_SIZE + 64); s_scratch = memalign(64, MAX_SIZE + 64); s_patch = malloc(PATCH_MAX);
    const int usable = mocha && s_log && s_original && s_new && s_scratch && s_patch;
    if (usable && !DRY) unlink(WIIU_MLC_ROOT "/" TEMP);        /* left over when the power went */
    if (usable) { pad_open(); look(); sel = has_now(JOB_ALL) ? 1 : 0; }
    else snprintf(s_problem, sizeof s_problem, "시작할 수 없습니다. %s", !mocha ? err : !s_log ? "SD 카드에 쓸 수 없습니다." : "메모리가 부족합니다.");
    while (s_alive) {
        page(s_problem[0] ? BACK : "A 고르기    " BACK "    Y 다시 확인");
        if (s_problem[0]) { row(4, TS_BAD, "%s", s_problem); row(6, TS_DIM, s_written ? "쓴 기록이 있습니다. SD 카드의 기록(log.txt)을 확인하세요." : "이번에는 게임패드에 아무것도 쓰지 않았습니다."); }
        else {
            row(2, TS_DIM, "게임패드: %s, 지금 그림: %s", LANG_NAME[s_pad.lang], state_text());
            row(3, TS_DIM, "언어 %d, 버전 %04x-%d, 쓰는 쪽 %d, 펌웨어 %08x", s_pad.lang, s_pad.version, s_pad.mark, s_pad.bank + 1, (unsigned)s_pad.firmware);
            for (int i = 0; i < 2; i++) {
                const int j = ROW_JOB[i], open = may_run(j);
                row(5 + 2 * i, i == sel ? TS_SELECTED : open ? TS_NORMAL : TS_DIM, "%d.\t%s\t%s", i + 1, JOB_NAME[j],
                    !s_file_ok[j] ? s_why[j] : open ? "" : s_locked ? "다시 열어야 함" : j == JOB_ALL && newer() ? "더 새 판이 있음" : j == JOB_ALL || has_now(j) ? "지금 게임패드에 있음" : "이미 원본");
            }
            if (s_locked) row(10, TS_BAD, "결과가 확실하지 않습니다. 본체를 껐다 켠 뒤 이 앱을 다시 열어 주세요.");
            else if (s_unfinished && !DRY) row(10, TS_WARN, "지난번 쓰기가 끝까지 기록되지 않았습니다. 위의 \"지금 그림\"이 지금 게임패드에 있는 그림입니다.");
            if (DRY) row(12, TS_DIM, "연습용: 모든 확인을 하지만 게임패드에는 아무것도 보내지 않습니다.");
            else if (has_now(JOB_ALL)) row(12, TS_GOOD, "게임패드 그림이 한국어입니다. 본체 언어를 바꾸면 원본으로 돌아가니 그때 다시 실행하세요.");
            else if ((s_pad.mark & 3) == 3 && s_file_ok[JOB_ALL]) row(12, TS_DIM, "1번: 예전 판 한국어 그림을 새 판으로 바꿉니다(약 3분). 언제든 2번으로 되돌릴 수 있습니다.");
            else if (!s_file_ok[JOB_ALL]) row(12, TS_WARN, "SD:/wiiu/kopatch/gamepad/ 에 ko_%02d.kpd 를 넣어 주세요.", s_pad.lang);
            else row(12, TS_DIM, "1번: 게임패드 화면 그림을 한국어로 바꿉니다(약 3분). 언제든 2번으로 되돌릴 수 있습니다.");
        }
        uint32_t held;
        const uint32_t p = frame(&held);
        if (!s_alive || exiting) continue;
#ifdef KOPATCH_COMBINED
        if (p & UI_BTN_B) break;
#else
        if (p & UI_BTN_B) { exiting = 1; wiiu_request_exit(); continue; }
#endif
        if (s_problem[0]) continue;
        if ((p & UI_BTN_UP) && sel > 0) sel--;
        if ((p & UI_BTN_DOWN) && sel < 1) sel++;
        if (p & UI_BTN_Y) look();
        if ((p & UI_BTN_A) && may_run(ROW_JOB[sel])) { run(ROW_JOB[sel]); if (s_alive) look(); }
    }
    say("end");
    if (usable) pad_close();
    if (s_log) fclose(s_log);
    s_log = NULL;
    free(s_original); free(s_new); free(s_scratch); free(s_patch);
    s_original = s_new = s_scratch = s_patch = NULL;
#ifndef KOPATCH_COMBINED
    wiiu_shutdown();
#endif
    return 0;
}
