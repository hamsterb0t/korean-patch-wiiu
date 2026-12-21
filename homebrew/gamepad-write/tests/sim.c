/* The whole app on a PC: source/ + core/ against a made-up GamePad, with a made-up user who reads the screen and presses buttons.
 *   sim <folder> <language> [part parts]   every run ends with the rules at the end of one()
 * <folder>: mlc/ (the console's lang_NN.bin), sd/wiiu/kopatch/gamepad/ko_NN.kpd, ref/ko_NN.bin (the Korean file the patch must make).
 * The GamePad keeps its data in two halves and a selector, like the real one. Every call of the console's functions can be made to fail. */
#include "stub/fake.h"
#include <errno.h>
#include <setjmp.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../../src/platform_wiiu.h"
#ifdef PICTURES
#include "../../src/gfx.h"
#endif

int app_main(int argc, char **argv);

static size_t SIZE;
static int LANG;
#ifdef WAY_BACK
enum { J = 0 };                                               /* every failure on the way back */
#else
enum { J = 2 };                                               /* every failure on the way to Korean */
#endif
static const char *g_dir;
static uint8_t *g_file[3];                                    /* what the two jobs may write (1 is unused) */

/* ---------------------------------------------------------------- the GamePad */
static struct {
    int half[2];                                              /* file number in each half; -1 = unfinished */
    int id, incoming_id;                                      /* the number: what the GamePad has, what the file said */
    int bank, state, attached, reattach, charger, lcd, quick_dropped;
    int running, ready, incoming; double progress; IOSAsyncCallbackFn cb; void *ctx; uint32_t *version;
    int activations, updates;
} pad;
static OSTime g_now;
static int g_calls, g_fail_at, g_fail_for, g_kind, g_lost_at, g_frames, g_job, g_pressed_a, g_runs, g_errors, g_quit_asked, g_swap;
static int g_unsure_seen;
static int g_looks, g_had, g_number = -1, g_half, g_twice, g_stale_bank, g_tried, g_wrote, g_lang_now = -1, g_version = 0x1702;
/* g_kind: 0 all is well; 1 transfer fails; 2 and 14 a wrong number comes back; 3 gone after the transfer; 4 the other half is not named afterwards; 5 activation says 2; 6 charger out at the
 * last moment; 7 never plugged in, the level drifts; 8 A pressed with the charger still in; 9 weak battery; 10 abort answers before the
 * transfer does; 11 the same, but its answer never comes; 12 no answer for a while after the normal state; 13 cut off from the SD card */
static OSTime g_late, g_quiet;
static char g_why[256];
static jmp_buf g_end;
static ui_screen g_last;

static void wrong(const char *s) { if (!g_why[0]) snprintf(g_why, sizeof g_why, "%s", s); }

static int32_t call(void)                                     /* 0 = this call works */
{
    g_calls++;
    if (g_kind == 15 && pad.activations && !pad.state) return -0x8FFFC;      /* 15: never answers again after the activation */
    if (g_fail_at && g_calls >= g_fail_at && g_calls < g_fail_at + g_fail_for) return -0x8FFFF;
    if (g_quiet > g_now) return -0x8FFFD;
    if (pad.state == 2 && g_lost_at && pad.progress >= g_lost_at) pad.attached = 0;
    return pad.attached ? 0 : -0x8FFFE;
}

static void pass(OSTime t)
{
    g_now += t;
    if (g_late && g_now > g_late) { g_late = 0; pad.running = 0; pad.half[!pad.bank] = -1; pad.cb((IOSError)0xFFE31388, pad.ctx); }
    if (pad.running) {
        if (!pad.attached) {}                                  /* stands still */
        else if (g_kind >= 10 && g_kind <= 11 && pad.progress > 40) {}
        else pad.progress += (double)t / 62156 / 900;          /* one and a half minutes */
        if (pad.attached && g_lost_at && pad.progress >= g_lost_at) pad.attached = 0;
        if (pad.attached && pad.progress >= 100) {
            pad.running = 0;
            pad.half[!pad.bank] = pad.incoming; pad.ready = 1;
            if (g_kind != 14) *pad.version = (uint32_t)pad.incoming_id + (g_kind == 2);      /* 2: another number than the file's; 14: none */
            pad.cb(g_kind == 1 ? -5 : 0, pad.ctx);
            if (g_kind == 3) pad.attached = 0;
            if (g_kind == 4) g_stale_bank = 1;
        }
    }
}
OSTime OSGetSystemTime(void) { return g_now += 10; }
void OSSleepTicks(OSTime t) { pass(t); }
int sim_usleep(unsigned us) { pass((OSTime)us * 62); return 0; }

static uint16_t crc16(const uint8_t *p, size_t n)
{
    uint16_t c = 0xFFFF;
    while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = c & 1 ? (c >> 1) ^ 0x8408 : c >> 1; }
    return c;
}
static void seal(uint8_t *f, size_t n) { const uint16_t c = crc16(f, n); f[n] = (uint8_t)c; f[n + 1] = (uint8_t)(c >> 8); }

static void asked(void) { if (pad.state == 2 && (pad.running || pad.ready || pad.activations)) wrong("asks the GamePad something nn_ccr does not"); }
int32_t CCRCDCSoftwareGetExtId(int d, int e, uint32_t *id) { (void)d; (void)e; asked(); const int32_t r = call(); if (!r) *id = (uint32_t)pad.id; return r; }
int32_t CCRCDCSoftwareGetVersion(int d, CCRCDCSoftwareVersion *v) { (void)d; asked(); const int32_t r = call(); if (!r) v->runningVersion = v->activeVersion = 0x190C0117; return r; }
int32_t CCRCDCPerGetUicEeprom(int d, CCRCDCEepromData *e);
int32_t CCRCDCPerGetUicEeprom(int d, CCRCDCEepromData *e)
{
    (void)d; asked();
    const int32_t r = call();
    if (r) return r;
    memset(e, 0, sizeof *e);
    e->data[0x200] = (uint8_t)(g_lang_now >= 0 ? g_lang_now : LANG); seal(e->data + 0x200, 1);
    e->data[0x256] = (uint8_t)(g_stale_bank ? !pad.bank : pad.bank); e->data[0x257] = (uint8_t)pad.id; e->data[0x258] = (uint8_t)g_version; e->data[0x259] = (uint8_t)(g_version >> 8); seal(e->data + 0x256, 4);
    return 0;
}
int32_t CCRCDCSysGetDrcState(int d, CCRCDCDrcState *s) { (void)d; const int32_t r = call(); if (!r) s->state = (uint8_t)pad.state; if (!r && g_kind == 12 && pad.activations && !pad.state && !g_quiet) g_quiet = g_now + OSMillisecondsToTicks(6000); return r; }
int32_t CCRCDCSysSetDrcState(int d, CCRCDCDrcState *s)
{
    (void)d;
    if (!pad.reattach) wrong("state changed without __CCRSysInitReattach");
    if (pad.running) wrong("state changed while a transfer is running");
    const int32_t r = call();
    if (!r) pad.state = s->state;
    return r;
}
int32_t CCRCDCSoftwareAbort(int d)
{
    (void)d;
    const int32_t r = call();
    if (r) return r;
    if (pad.running && g_kind == 10) { g_late = g_now + OSMillisecondsToTicks(20000); pad.ready = 0; return 0; }
    if (pad.running && g_kind == 11) { pad.ready = 0; return 0; }
    if (pad.running) { pad.running = 0; pad.half[!pad.bank] = -1; pad.cb((IOSError)0xFFE31388, pad.ctx); }
    pad.ready = 0;
    return 0;
}
int32_t CCRCDCGetFWInfo(int d, CCRCDCFWInfo *i) { (void)d; i->updateProgress = (uint32_t)(pad.progress > 100 ? 100 : pad.progress); return 0; }   /* only copies memory: never fails */

static void real_path(const char *p, char *out, size_t n)
{
    const char *a = strstr(p, "/vol/storage_mlc01/"), *b = strstr(p, "storage_mlc:/"), *s = strstr(p, "/vol/external01/");
    if (a) snprintf(out, n, "%s/mlc/%s", g_dir, a + 19);
    else if (b) snprintf(out, n, "%s/mlc/%s", g_dir, b + 13);
    else if (s) snprintf(out, n, "%s/sd/%s", g_dir, s + 16);
    else snprintf(out, n, "%s/nowhere", g_dir);
}
static int which(const char *path)                            /* which known file is at this path; -2 = none of them */
{
    static uint8_t *b;
    char p[300];
    if (!b) b = malloc(SIZE + 1);
    real_path(path, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return -2;
    const size_t n = fread(b, 1, SIZE + 1, f);
    fclose(f);
    if (n != SIZE) return -2;
    pad.incoming_id = b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
    b[3] = 0;                                                  /* a known file but for this byte */
    for (int i = 0; i < 3; i += 2) if (!memcmp(b, g_file[i], SIZE)) return i;
    return -2;
}

int32_t CCRCDCSoftwareLangUpdate(int d, const char *path, uint32_t *version, IOSAsyncCallbackFn cb, void *ctx)
{
    (void)d;
    if (pad.state != 2) wrong("transfer started in the normal state");
    if (pad.running) wrong("two transfers at once");
    if (strncmp(path, "/vol/storage_mlc01/", 19)) wrong("the system cannot open this path");
    pad.incoming = which(path);
    if (pad.incoming != g_job) wrong("another file than the chosen one is sent");
    if ((uint32_t)pad.incoming_id >> 8 != ((uint32_t)LANG << 16 | 0x1702)) wrong("another language or version");
    if (pad.incoming_id == pad.id) wrong("the system would refuse this number (FFEE0070)");
    if (!strstr(path, "/usr/tmp/kopatch_lang.bin")) wrong("a system file is sent");
    const int32_t r = call();
    if (r) return r;
    if (++pad.updates > 1) wrong("sent twice in one run");
    pad.half[!pad.bank] = -1;
    pad.running = 1; pad.ready = 0; pad.progress = 0; pad.cb = cb; pad.ctx = ctx; pad.version = version;
    return 0;
}
int32_t CCRCDCSoftwareLangActivate(int d, uint32_t version, uint32_t *result)
{
    (void)d;
    if (!pad.ready) wrong("activated without a finished transfer");
    if (version != (uint32_t)pad.incoming_id || version >> 8 != ((uint32_t)LANG << 16 | 0x1702)) wrong("activated with a wrong version");
    if (++pad.activations > 1) wrong("activated twice");
    if (g_kind == 1 || g_kind == 2 || g_kind == 14 || g_kind == 10 || g_kind == 11) wrong("activated although something was not right");
    const int32_t r = call();
    if (r) return r;
    if (g_kind == 5) { *result = 2; return 0; }
    pad.bank = !pad.bank; pad.id = (int)version; pad.ready = 0;
    *result = 0;
    return 0;
}
int32_t CCRCFGInit(void) { return 0; }
int32_t CCRCFGGetCachedEeprom(uint32_t s, uint32_t o, void *b, uint32_t n) { (void)s; (void)o; const int32_t r = call(); if (!r) memset(b, 0, n); return r; }
void CCRSysInit(void) {}
void CCRSysExit(void) {}
int32_t CCRSysCaffeineSetCaffeineSlot(uint32_t s) { if (s != 0xFF) wrong("quick start slot"); const int32_t r = call(); if (!r) pad.quick_dropped = 1; return r; }
void __CCRSysInitReattach(uint32_t s) { (void)s; pad.reattach = 1; }
int32_t __CCRSysWaitReattach(uint32_t s, BOOL u) { (void)s; (void)u; pass(OSMillisecondsToTicks(1500)); pad.reattach = 0; return call(); }
static OSTime g_sampled = -1000000;
static int sample(void) { if (!pad.attached || pad.state == 2 || g_now - g_sampled < 5 * 62156) return 0; g_sampled = g_now; return 1; }   /* each one is read once */
static int g_battery = -1, g_again;
int wiiu_battery(void) { return g_battery; }
static int level(void)                                        /* the raw battery value */
{
    if (pad.charger) return 0;
    if (g_kind == 9) return 3;
    return g_kind == 7 ? 5 + (g_now / OSMillisecondsToTicks(7000)) % 2 : 5;
}
int32_t VPADRead(int c, VPADStatus *st, uint32_t n, VPADReadError *err)
{
    (void)c; (void)n;
    if (!sample()) { *err = VPAD_READ_NO_SAMPLES; return 0; }
    *err = VPAD_READ_SUCCESS;
    st->battery = (uint8_t)level();
    return 1;
}
int32_t VPADSetLcdMode(int c, VPADLcdMode m) { (void)c; pad.lcd = m == VPAD_LCD_ON; return 0; }

/* ---------------------------------------------------------------- files */
FILE *sim_fopen(const char *path, const char *mode)
{
    char p[300];
    if (g_kind == 13 && mode[0] == 'a' && strstr(path, "progress.txt")) return NULL;
    if (strchr(mode, 'w') && strstr(path, "storage_mlc") && !strstr(path, "/usr/tmp/kopatch_lang.bin")) wrong("writes to a place it must not write to");
#ifndef LIVE
    if (mode[0] != 'r' && strstr(path, "storage_mlc")) wrong("the rehearsal writes to the console");
#endif
    if (mode[0] != 'r' && strstr(path, "/sys/")) wrong("writes to a system title");
    real_path(path, p, sizeof p);
    if (g_swap && g_swap != 3 && g_swap < 6 && strstr(path, "kopatch_lang.bin") && mode[0] == 'r') {   /* the temporary file changed behind the app's back */
        FILE *f = fopen(p, "r+b");
        if (f) { fseek(f, g_swap == 2 ? 3 : g_swap == 4 ? 0 : 5000000, SEEK_SET); fputc(g_swap == 4 ? (LANG + 1) % 13 : 0x5A, f); if (g_swap == 1) fputc(0xA5, f); fclose(f); }
    }
    if (g_swap == 3 && strstr(path, "/content/lang_") && g_looks++) snprintf(p, sizeof p, "%s/ref/ko_%02d.bin", g_dir, LANG);   /* another file from the second look on */
    if (g_swap == 5 && strstr(path, ".kpd") && g_looks++) snprintf(p, sizeof p, "%s/nowhere", g_dir);                           /* the patch gone at the second look */
    if (g_swap == 6 && strstr(path, ".kpd")) snprintf(p, sizeof p, "%s/bad.kpd", g_dir);                                            /* a damaged patch */
    if (g_swap == 7 && strstr(path, ".kpd")) snprintf(p, sizeof p, "%s/nowhere", g_dir);                                            /* no patch at all */
    return fopen(p, mode);
}
int sim_unlink(const char *path)
{
    char p[300];
#ifdef LIVE
    if (!strstr(path, "/usr/tmp/kopatch_lang.bin")) wrong("deletes something else");
#else
    if (!strstr(path, "/external01/wiiu/kopatch/gamepad/rehearsal.bin")) wrong("the rehearsal deletes something else");
#endif
    if (pad.running) wrong("deletes the file that is being sent");
    real_path(path, p, sizeof p);
    return unlink(p);
}
int sim_mkdir(const char *path, int mode) { (void)path; (void)mode; return 0; }

/* ---------------------------------------------------------------- the platform and the user */
void wiiu_core_init(void) {}
int wiiu_mocha_init(char *e, size_t n) { (void)e; (void)n; return 0; }
int wiiu_korean(void) { return 1; }
int wiiu_running(void) { return !g_quit_asked; }
void wiiu_request_exit(void) { g_quit_asked = 1; }
void wiiu_shutdown(void) { if (pad.running) wrong("the app ended during a transfer"); }
static uint64_t now_ms(void *c) { (void)c; return (uint64_t)(g_now / 62156); }
static void set_busy(void *c, int b) { (void)c; (void)b; }
static const ui_platform PF = {.now_ms = now_ms, .set_busy = set_busy};
const ui_platform *wiiu_ui_platform(void) { return &PF; }

#ifdef PICTURES
static void shoot(const ui_screen *s)
{
    static uint32_t px[854 * 480];
    static int n;
    char p[300];
    gfx_draw(px, 854, 480, 854, s, NULL, 100);
    snprintf(p, sizeof p, "%s/pic/%02d.ppm", g_dir, n++);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P6 854 480 255\n");
    for (int i = 0; i < 854 * 480; i++) { const uint8_t c[3] = {(uint8_t)(px[i] >> 24), (uint8_t)(px[i] >> 16), (uint8_t)(px[i] >> 8)}; fwrite(c, 1, 3, f); }
    fclose(f);
}
#endif
static int has(const char *t) { for (int r = 0; r < UI_ROWS; r++) if (strstr(g_last.line[r], t)) return 1; return 0; }
void wiiu_present(const ui_screen *s)
{
#ifdef PICTURES
    static char seen[200][UI_LINE]; static int n;
    char key[UI_LINE];
    int k = 0;
    snprintf(key, sizeof key, "%.60s|%.60s|%.60s|%.40s", s->line[3], s->line[5], s->line[6], s->line[7]);
    while (k < n && strcmp(seen[k], key)) k++;
    if (k == n && n < 200) { strcpy(seen[n++], key); shoot(s); }
#endif
    g_last = *s;
    if (pad.activations && has("아무것도 쓰지 않았습니다")) wrong("says nothing was written after the activation");
    if (has("응답이 오지 않았습니다")) { if (has("쓰기 전 화면 그대로") && pad.bank != g_half) wrong("the last screen says nothing changed"); longjmp(g_end, 2); }      /* the user switches the console off */
}
uint32_t wiiu_poll(uint32_t *held)
{
    static const struct { const char *t; uint32_t k; } K[] = {{"[ 위 ]", UI_BTN_UP}, {"[ 아래 ]", UI_BTN_DOWN}, {"[ 왼쪽 ]", UI_BTN_LEFT}, {"[ 오른쪽 ]", UI_BTN_RIGHT}, {"[ X ]", UI_BTN_X}, {"[ Y ]", UI_BTN_Y}};
    static uint32_t prev;
    uint32_t want = 0;
    pass(OSMillisecondsToTicks(16));
    g_battery = sample() ? level() : -1;        /* as platform_wiiu.c: the sample is gone for a VPADRead right after this */
    *held = 0;
    if (++g_frames > 60 * 60 * 20) { wrong("the app never came back"); longjmp(g_end, 1); }
    if (prev) { prev = 0; return 0; }                         /* let go between two presses */
    if (has("충전기 확인")) g_tried = 1;
    if (has("아직 충전기가 꽂혀 있습니다")) { g_again = 1; pad.charger = 0; }
    else if (has("충전기 확인 1/2") && !has("확인하고 있습니다")) { pad.charger = g_kind == 8 && !g_again; want = UI_BTN_A; }
    else if (has("충전기 확인 2/2")) pad.charger = g_kind != 7;
    else if (has("곧 게임패드 화면이")) want = UI_BTN_A;
    else if (has("버튼을 누르세요")) { if (pad.lcd) wrong("the TV answer is also on the GamePad"); for (size_t i = 0; i < 6; i++) if (has(K[i].t)) want = K[i].k; }
    else if (has("A 3초")) { if (g_kind == 6) pad.charger = 0; *held = UI_BTN_A; if (g_frames % 2000 == 0) *held = 0; return 0; }
    else if (has("A 처음으로")) { want = UI_BTN_A; if (has("껐다 켠 뒤")) { g_twice = 1; g_unsure_seen++; } }   /* unsure: tries again at once */
    else if (has("A 고르기")) {
        static int at;
        const int row = g_job == 2 ? 0 : 1;                   /* 1. Korean, 2. the original */
        if (g_runs && g_twice) { g_twice = 0; want = UI_BTN_A; }
        else if (g_runs) want = UI_BTN_B;
        else {
            for (at = 0; at < 2 && g_last.style[5 + 2 * at] != TS_SELECTED; at++) {}
            if (at < row) want = UI_BTN_DOWN; else if (at > row) want = UI_BTN_UP; else { want = UI_BTN_A; g_runs++; }
        }
        if (want == UI_BTN_A) g_pressed_a = 1;
    }
    else if (has("B 나가기")) want = UI_BTN_B;
    prev = want;
    return want;
}

/* ---------------------------------------------------------------- the rules */
static const char *g_start;                                   /* progress.txt before the run; NULL = as needed */
static int one(int job, int kind, int fail_at, int fail_for, int lost_at, int swap)
{
    char p[300];
    memset(&pad, 0, sizeof pad);
    /* Korean goes on a GamePad with the console's pictures, the original goes back on one with Korean. */
    const int number = g_number >= 0 ? g_number : job ? 0 : 11;   /* 11: Korean of revision 1 */
    g_had = LANG << 24 | g_version << 8 | number;
    pad.bank = g_half = number & 1;
    pad.half[g_half] = (number & 3) == 3 ? 2 : 0;
    pad.half[!g_half] = 0;
    pad.attached = pad.charger = pad.lcd = 1; pad.id = g_had; g_looks = 0;
    g_job = job; g_kind = kind; g_fail_at = fail_at; g_fail_for = fail_for; g_lost_at = lost_at; g_swap = swap;
    g_again = g_wrote = 0; g_late = g_quiet = 0;
    g_calls = g_frames = g_runs = g_pressed_a = g_quit_asked = g_stale_bank = g_tried = 0; g_why[0] = 0;
    memset(&g_last, 0, sizeof g_last);
    snprintf(p, sizeof p, "%s/sd/wiiu/kopatch/gamepad/progress.txt", g_dir);
    FILE *f = fopen(p, "w"); fputs(g_start ? g_start : job ? "" : "begin 2\ndone 2\n", f); fclose(f);
    snprintf(p, sizeof p, "%s/sd/wiiu/kopatch/gamepad/log.txt", g_dir);
    if ((f = fopen(p, "w"))) fclose(f);                       /* what an earlier run said is not this run's */
    static char said[UI_LINE];
    const int end = setjmp(g_end);
    if (!end) app_main(0, NULL);
    /* what the user is left with */
    f = NULL; said[0] = 0;
    snprintf(p, sizeof p, "%s/sd/wiiu/kopatch/gamepad/log.txt", g_dir);
    f = fopen(p, "r");
    int ok = 0, written = 0, unsure = 0;
    char l[600];
    while (f && fgets(l, sizeof l, f)) { char *q = strstr(l, "result: ok "); if (q) { sscanf(q, "result: ok %d written %d unsure %d", &ok, &written, &unsure); snprintf(said, sizeof said, "%.200s", q); } }
    if (f) fclose(f);
    remove(p);
    g_wrote = pad.updates;
    real_path("/vol/storage_mlc01/usr/tmp/kopatch_lang.bin", p, sizeof p);
    if ((f = fopen(p, "rb"))) { fclose(f); remove(p); if (end != 2) wrong("the temporary file is still there"); }
    if (pad.id != g_had && !pad.activations) wrong("the number changed without an activation");
    if (ok && written && (pad.id == g_had || (pad.id & 3) != job + 1 || (job == 2 && (pad.id & 0xFF) >> 3 != 1))) wrong("the number does not tell what was written");
    if ((pad.updates || pad.state) && g_kind == 13) wrong("began without writing it down");
    if (pad.updates && (g_kind == 7 || g_kind == 9)) wrong("wrote without a charger, or with a weak battery");
    if (pad.updates && (!pad.charger && g_kind != 6)) wrong("wrote on battery");
    if (end == 2 && !pad.activations && !fail_at && pad.attached && !pad.running) wrong("gave up for nothing");
    {   /* what the next start sees */
        char q[300], a[200] = ""; snprintf(q, sizeof q, "%s/sd/wiiu/kopatch/gamepad/progress.txt", g_dir);
        FILE *g = fopen(q, "r"); const size_t z = g ? fread(a, 1, sizeof a - 1, g) : 0; a[z] = 0; if (g) fclose(g);
        const char *last = strrchr(a, '\n'); while (last && last > a && last[-1] != '\n') last--;
        if (pad.activations && !(ok && written) && (!last || strncmp(last, "begin", 5))) wrong("unsure, but the next start does not know");
        if (ok && written && (!last || strncmp(last, "done", 4))) wrong("done, but the next start does not know");
    }
    const int now = pad.half[pad.bank];
    if (now < 0) wrong("the GamePad uses unfinished data");
    if (pad.bank != g_half && !pad.activations) wrong("?");
    if (ok && written && (pad.bank == g_half || now != job)) wrong("says done, but the GamePad has something else");
    if (!unsure && !ok && pad.bank != g_half) wrong("says nothing changed, but it did");
    if (ok && pad.state != 0) wrong("says done, but the GamePad is still in the update state");
    if (end == 1 || (has("A 처음으로") && has("되돌리지 못했습니다"))) wrong("the last page is not true");
    if (pad.attached && !fail_at && !pad.running && pad.state != 0) wrong("the GamePad stays in the update state");
#ifndef LIVE
    if (pad.updates || pad.state || pad.activations || pad.quick_dropped) wrong("the rehearsal did something");
#endif
    if (g_why[0]) { g_errors++; printf("job %d kind %d fail %d+%d lost %d swap %d: %s\n   %s\n", job, kind, fail_at, fail_for, lost_at, swap, g_why, said); }
    return ok ? 1 : 0;
}

static uint8_t *slurp(const char *rel, uint32_t *size)
{
    char p[300];
    snprintf(p, sizeof p, "%s/%s", g_dir, rel);
    FILE *f = fopen(p, "rb");
    if (!f) { printf("missing: %s\n", p); exit(1); }
    fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f);
    uint8_t *b = malloc((size_t)n + 1);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) exit(1);
    fclose(f);
    if (size) *size = (uint32_t)n;
    return b;
}

#ifdef LIVE
static int quiet_run(void)                                    /* 1 = nothing was done to the GamePad, not even the charger check */
{
    return !(pad.updates || pad.state || pad.activations || pad.quick_dropped || g_tried);
}
#endif

int main(int argc, char **argv)
{
    char rel[128];
    uint32_t n;
    if (argc < 3) return 1;
    g_dir = argv[1];
    LANG = atoi(argv[2]);
    snprintf(rel, sizeof rel, "mlc/sys/title/00050010/1004%s/content/lang_%02d.bin", LANG == 12 ? "4000" : LANG < 4 ? "4100" : "4200", LANG);
    g_file[0] = slurp(rel, &n);
    SIZE = n;
    snprintf(rel, sizeof rel, "ref/ko_%02d.bin", LANG);
    g_file[2] = slurp(rel, &n);
    if (n != SIZE) { printf("sizes differ\n"); return 1; }
#ifdef PICTURES
    uint32_t a, b;
    void *kr = slurp("CafeKr.ttf", &a), *st = slurp("CafeStd.ttf", &b);
    if (!gfx_fonts(kr, a, st, b)) return 1;
    one(2, 0, 0, 0, 0, 0);
    one(0, 0, 0, 0, 0, 0);
    g_swap = 7; one(2, 0, 0, 0, 0, 7);
    printf("missing characters %d\n", gfx_missing());
    return gfx_missing() != 0;
#endif
    int runs = 0, part = argc > 4 ? atoi(argv[3]) : 0, parts = argc > 4 ? atoi(argv[4]) : 1, n_run = 0;
#define MINE (n_run++ % parts == part && ++runs)
    for (int j = 0; j < 3; j += 2) if (MINE) { if (!one(j, 0, 0, 0, 0, 0)) { printf("a good run of job %d did not finish\n", j); g_errors++; } }
    one(J, 0, 0, 0, 0, 0);
    const int calls = g_calls;
    printf("%d console calls in one run\n", calls);
#ifdef LIVE
    for (int k = 1; k <= 15; k++) if (k != 6 && MINE) { const int good = k == 3 || k == 8 || k == 12; if (one(J, k, 0, 0, 0, 0) && !good) { printf("kind %d was reported as done\n", k); g_errors++; } }
    for (int at = 1; at <= 100; at += 11) if (MINE) { g_twice = 1; const int lost_ok = one(J, 0, 0, 0, at, 0); g_twice = 0; if (lost_ok) { printf("lost at %d%% was reported as done\n", at); g_errors++; } }
    for (int s = 1; s <= 4; s++) if (MINE) { const int said_ok = one(J, 0, 0, 0, 0, s); if (said_ok || pad.updates) { printf("a changed file was sent (%d)\n", s); g_errors++; } }
    if (MINE) { if (one(2, 0, 0, 0, 0, 5) || pad.updates) { printf("Korean without the patch at the second look\n"); g_errors++; } }
    for (int s = 6; s <= 7; s++) if (MINE) { one(2, 0, 0, 0, 0, s); if (!quiet_run()) { printf("Korean with a damaged or missing patch (%d)\n", s); g_errors++; } }
    for (int s = 6; s <= 7; s++) if (MINE) { if (!one(0, 0, 0, 0, 0, s)) { printf("the way back needs the patch (%d)\n", s); g_errors++; } }
    static const int NUMBERS[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 15, 19, 251, 255};   /* revision 0 (the trial), 1 (now), others */
    for (int job = 0; job <= 2; job += 2) for (size_t i = 0; i < sizeof NUMBERS / sizeof *NUMBERS; i++) if (MINE) {   /* every number: written, unless that is there already */
        const int m = NUMBERS[i], there = job ? (m & 3) == 3 && m >> 3 >= 1 : (m & 3) <= 1;   /* Korean of revision 1 or later is left alone */
        g_number = m; g_start = "";
        const int good = one(job, 0, 0, 0, 0, 0);
        if (there ? !quiet_run() : !good) { printf("job %d number %d: %s\n", job, m, there ? "written again" : "not written"); g_errors++; }
        g_number = -1; g_start = NULL;
    }
    if (MINE) { g_twice = 1; if (!one(J, 0, 0, 0, 0, 0)) { printf("A after a good run\n"); g_errors++; } g_twice = 0; }      /* and "sent twice" says the rest */
    for (int at = 1; at <= calls; at += at < 40 ? 3 : 37) if (MINE) one(2 - J, 0, at, 4, 0, 0);      /* the other job, with failures */
    for (int k = 8; k <= 12; k += 4) if (MINE && !one(J, k, 0, 0, 0, 0)) { printf("kind %d should have worked\n", k); g_errors++; }
    /* an earlier run that did not finish (the power went): the GamePad's number decides, both ways stay open */
    static const char *const UNFINISHED[] = {"begin 2\n", "begin 0\n", "done 2\nbegin 0\n", "begin 1\n"};
    for (int i = 0; i < 4; i++) for (int job = 0; job <= 2; job += 2) if (MINE) { g_start = UNFINISHED[i]; if (!one(job, 0, 0, 0, 0, 0)) { printf("job %d closed after an unfinished run (%d)\n", job, i); g_errors++; } g_start = NULL; }
    /* data this app does not know */
    if (MINE) { g_version = 0x1701; one(J, 0, 0, 0, 0, 0); g_version = 0x1702; if (!quiet_run()) { printf("wrote with another version\n"); g_errors++; } }
    if (MINE) { g_lang_now = 13; one(J, 0, 0, 0, 0, 0); g_lang_now = -1; if (!quiet_run()) { printf("wrote for language 13\n"); g_errors++; } }
    if (MINE) { g_lang_now = (LANG + 1) % 13; one(J, 0, 0, 0, 0, 0); g_lang_now = -1; if (!quiet_run() && g_wrote) { printf("wrote with another language's files\n"); g_errors++; } }
#endif
    if (MINE && one(J, 6, 0, 0, 0, 0)) { printf("went on without the charger\n"); g_errors++; }
    /* polls look alike: every call near the start and the end, every 23rd in between */
    for (int at = 1; at <= calls; at += at < 40 || at > calls - 40 ? 1 : 23) for (int k = 1; k <= 100000; k = k == 1 ? 4 : k == 4 ? 100000 : 100001) if (MINE) one(J, 0, at, k, 0, 0);
    printf("%d runs, %d wrong, %d ended unsure and were tried again\n", runs, g_errors, g_unsure_seen);
    return g_errors != 0;
}
