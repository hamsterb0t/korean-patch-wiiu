/* Host tests for the installer UI: a fake platform + the fake engine drive ui.c with
 * scripted button presses and check the rendered text. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fake_engine.h"
#include "text.h"
#include "ui.h"

static int g_fail, g_checks;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        g_checks++;                                                                    \
        if (!(cond)) {                                                                 \
            g_fail++;                                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                              \
    } while (0)

/* ------------------------------------------------------------------ fake platform */

typedef struct {
    uint64_t now;
    int busy;
    int busy_on_calls, busy_off_calls;
    int sd_rc, sd_calls;
    int font_rc, font_byte, saved_lang;
    uint64_t sd_bytes;
    int presents;
    /* the SD font plugin: 1 = kopatch-font.wps / kopatch-font.wps.off is there */
    int wps, off, rename_rc, remove_rc, renames, removes, other_paths, busy_at_rename;
    char *log;           /* every presented line, '\n'-separated */
    size_t log_len, log_cap;
} fake_pf;

static fake_pf P;

static void check_screen_invariants(const ui_screen *s)
{
    int r, hangul = 0;
    for (r = 0; r < UI_ROWS; r++) {
        size_t i, cols = 0, n = strlen(s->line[r]), wide = 0;
        char ascii[UI_COLS + 1];
        CHECK(n < UI_LINE);
        for (i = 0; i < n; i++) {
            unsigned char c = (unsigned char)s->line[r][i];
            CHECK((c >= 0x20 && c != 0x7f) || c == '\t');
            if (c >= 0x80) wide = 1;
            cols += c < 0x80 ? 1 : c >= 0xc0 ? 2 : 0;
        }
        CHECK(cols <= (wide ? UI_WIDE_COLS : UI_COLS));
        CHECK(s->lang == UI_LANG_KO || !wide);      /* the English screens can also be drawn with ASCII letters only */
        if (s->lang == UI_LANG_KO && s->line[r][0]) hangul += wide;
        scr_ascii(s, r, ascii, sizeof(ascii));
        for (i = 0; ascii[i]; i++)
            CHECK(ascii[i] >= 0x20 && ascii[i] < 0x7f);
    }
    CHECK(s->lang != UI_LANG_KO || hangul >= 1);
    CHECK(s->bar_row == 0 || (s->bar_value <= s->bar_max && !s->line[s->bar_row][0]));
}

static void log_append(const char *t)
{
    size_t n = strlen(t);
    if (P.log_len + n + 2 > P.log_cap) {
        size_t cap = (P.log_cap ? P.log_cap * 2 : 4096) + n;
        char *nl = (char *)realloc(P.log, cap);
        if (!nl)
            abort();
        P.log = nl;
        P.log_cap = cap;
    }
    memcpy(P.log + P.log_len, t, n);
    P.log_len += n;
    P.log[P.log_len++] = '\n';
    P.log[P.log_len] = '\0';
}

static void pf_present(void *ctx, const ui_screen *s)
{
    int r;
    (void)ctx;
    P.presents++;
    check_screen_invariants(s);
    for (r = 0; r < UI_ROWS; r++)
        log_append(s->line[r]);
}

static void pf_set_busy(void *ctx, int busy)
{
    (void)ctx;
    if (busy)
        P.busy_on_calls++;
    else
        P.busy_off_calls++;
    P.busy = busy;
}

static int pf_sd_free(void *ctx, uint64_t *out)
{
    (void)ctx;
    P.sd_calls++;
    if (P.sd_rc < 0)
        return P.sd_rc;
    *out = P.sd_bytes;
    return 0;
}

static int pf_mlc_free(void *ctx, uint64_t *out)
{
    (void)ctx;
    *out = 77;
    return 0;
}

static uint64_t pf_now(void *ctx)
{
    (void)ctx;
    return P.now;
}

static int pf_font(void *ctx, uint8_t sha1[20])
{
    (void)ctx;
    memset(sha1, P.font_byte, 20);
    return P.font_rc;
}

static void pf_save_lang(void *ctx, ui_lang lang)
{
    (void)ctx;
    P.saved_lang = (int)lang;
}

#define WPS "fs:/vol/external01/wiiu/environments/aroma/plugins/kopatch-font.wps"
#define WPS_OFF WPS ".off"

static int *plug_file(const char *path)
{
    if (path && strcmp(path, WPS) == 0)
        return &P.wps;
    if (path && strcmp(path, WPS_OFF) == 0)
        return &P.off;
    P.other_paths++; /* the UI must never ask about anything else */
    return NULL;
}

static int pf_exists(void *ctx, const char *path)
{
    int *f = plug_file(path);
    (void)ctx;
    return f && *f;
}

static int pf_rename(void *ctx, const char *from, const char *to)
{
    int *a = plug_file(from), *b = plug_file(to);
    (void)ctx;
    P.renames++;
    P.busy_at_rename = P.busy;
    if (P.rename_rc || !a || !b || !*a || *b) /* like FAT: no rename over an existing file */
        return -1;
    *a = 0;
    *b = 1;
    return 0;
}

static int pf_remove(void *ctx, const char *path)
{
    int *f = plug_file(path);
    (void)ctx;
    P.removes++;
    if (P.remove_rc || !f || !*f)
        return -1;
    *f = 0;
    return 0;
}

static const ui_platform PF = {NULL, pf_present, pf_set_busy, pf_sd_free, pf_now, pf_mlc_free, NULL, pf_font, pf_save_lang,
                               pf_exists, pf_rename, pf_remove, NULL};

static int s_downloads;
static int pf_fetch(void *ctx, const char *rel, const uint8_t (*accept)[20], size_t count, kp_buf *out, char *why, size_t n)
{
    (void)ctx; (void)rel; (void)accept; (void)count; (void)out; (void)why; (void)n;
    s_downloads++;
    return KP_OK;
}

/* the same console, but it can download originals */
static const ui_platform PF_NET = {NULL, pf_present, pf_set_busy, pf_sd_free, pf_now, pf_mlc_free, NULL, pf_font,
                                   pf_save_lang, pf_exists, pf_rename, pf_remove, pf_fetch};

static void pf_reset(void)
{
    free(P.log);
    memset(&P, 0, sizeof(P));
    P.now = 1000;
    P.sd_bytes = 1024ull * 1024ull * 1024ull;
    P.font_rc = -1;
    P.saved_lang = -1;
    g_fake.busy_flag = &P.busy;
}

static void log_clear(void)
{
    P.log_len = 0;
    if (P.log)
        P.log[0] = '\0';
}

static int log_has(const char *needle)
{
    return P.log && strstr(P.log, needle) != NULL;
}

/* ------------------------------------------------------------------ helpers */

static ui_config default_cfg(void)
{
    ui_config c;
    memset(&c, 0, sizeof(c));
    c.mlc_root = "storage_mlc:";
    c.pkg_dir = "fs:/vol/external01/wiiu/kopatch";
    c.backup_root = "fs:/vol/external01/wiiu/kopatch/backup";
    c.log_file = "fs:/vol/external01/wiiu/kopatch/log.txt";
    c.log_display = "SD:/wiiu/kopatch/log.txt";
    c.region = "USA";
    c.lang = UI_LANG_EN;
    c.sysver = "5.5.6U";
    c.font_plugin = WPS;
    return c;
}

static ui_screen render(const ui_app *app)
{
    ui_screen s;
    ui_render(app, &s);
    check_screen_invariants(&s);
    return s;
}

static int screen_has(const ui_screen *s, const char *needle)
{
    int r;
    for (r = 0; r < UI_ROWS; r++)
        if (strstr(s->line[r], needle))
            return 1;
    return 0;
}

static int screen_has_app(const ui_app *app, const char *needle)
{
    ui_screen s = render(app);
    return screen_has(&s, needle);
}

static void dump(const ui_app *app)
{
    ui_screen s = render(app);
    int r;
    for (r = 0; r < UI_ROWS; r++)
        fprintf(stderr, "  |%-66s|\n", s.line[r]);
}

/* one frame: press = newly pressed, held = held buttons, dt = ms since last frame */
static void frame(ui_app *app, uint32_t press, uint32_t held, uint64_t dt)
{
    P.now += dt;
    ui_input(app, press, held | press);
}

static void press(ui_app *app, uint32_t b)
{
    frame(app, b, 0, 16);
    frame(app, 0, 0, 16); /* release */
}

/* hold A for ms milliseconds in 16 ms frames (first frame is the press) */
static void hold_a(ui_app *app, uint64_t ms)
{
    uint64_t t;
    frame(app, UI_BTN_A, UI_BTN_A, 16);
    for (t = 16; t < ms && app->state == UI_ST_CONFIRM; t += 16)
        frame(app, 0, UI_BTN_A, 16);
}

static const char *P15[] = {
    "sys/title/00050010/10047000/content/Common/Message/AllMessage.szs",
    "sys/title/00050010/10047100/content/Common/Message/AllMessage.szs",
    "sys/title/00050010/10047200/content/Common/Message/AllMessage.szs",
    "sys/title/0005001b/10042400/content/CafeStd.ttf",
    "sys/title/00050010/10040100/content/Common/Package/Men.pack",
    "sys/title/00050010/10040100/content/Common/Package/Men2.pack",
    "sys/title/00050010/10040200/content/Common/Package/Men.pack",
    "sys/title/00050010/10040000/content/Common/Package/Men.pack",
    "sys/title/00050010/1004b100/content/Common/Message/AllMessage.szs",
    "sys/title/00050010/1004c100/content/Common/Message/AllMessage.szs",
    "sys/title/00050010/1004d100/content/Common/Message/AllMessage.szs",
    "sys/title/00050010/1004e100/content/Common/Message/AllMessage.szs",
    "sys/title/00050010/10046100/content/Common/Message/AllMessage.szs",
    "sys/title/00050010/1005a100/content/Common/Message/AllMessage.szs",
    "sys/title/00050010/1001a100/content/Common/Message/AllMessage.szs",
};

/* 15 files: 4 absent (other regions), 6 original, 2 patched, 2 old patch, 1 unknown */
static void setup_15(void)
{
    static const kp_state st[15] = {KP_ST_MISSING,   KP_ST_ORIGINAL, KP_ST_MISSING,  KP_ST_ORIGINAL, KP_ST_ORIGINAL,
                                    KP_ST_PATCHED,   KP_ST_ORIGINAL, KP_ST_OLD_PATCH, KP_ST_UNKNOWN, KP_ST_MISSING,
                                    KP_ST_ORIGINAL,  KP_ST_PATCHED,  KP_ST_OLD_PATCH, KP_ST_MISSING,  KP_ST_ORIGINAL};
    size_t i;
    g_fake.file_count = 15;
    for (i = 0; i < 15; i++) {
        g_fake.paths[i] = P15[i];
        g_fake.state[i] = st[i];
        g_fake.orig_size[i] = 1024u * 1024u; /* 1 MB each */
    }
}

/* ------------------------------------------------------------------ tests */

static void test_text(void)
{
    char b[80];
    ui_screen s;

    txt_path(b, sizeof(b), "sys/title/0005001b/10042400/content/CafeStd.ttf", 60);
    CHECK(strcmp(b, "0005001b/10042400/CafeStd.ttf") == 0);
    txt_path(b, sizeof(b), "sys/title/00050010/10047000/content/Common/Message/AllMessage.szs", 20);
    CHECK(strlen(b) == 20);
    CHECK(strncmp(b, "...", 3) == 0);
    CHECK(strcmp(b + strlen(b) - 14, "AllMessage.szs") == 0);
    txt_path(b, 8, "sys/title/abcdefghijklmnop", 60); /* maxlen clamped to the buffer */
    CHECK(strlen(b) == 7 && strncmp(b, "...", 3) == 0);
    txt_path(b, sizeof(b), "abcdef", 3); /* too narrow for "...": plain cut */
    CHECK(strcmp(b, "abc") == 0);
    txt_path(b, sizeof(b), "sys/title/0005001b/10042400/content/content/x", 60);
    CHECK(strcmp(b, "0005001b/10042400/content/x") == 0); /* only the first content/ */
    txt_path(b, sizeof(b), "no/content", 60);
    CHECK(strcmp(b, "no/content") == 0);
    txt_path(b, sizeof(b), NULL, 10);
    CHECK(b[0] == '\0');

    txt_size(b, sizeof(b), 512);
    CHECK(strcmp(b, "512 B") == 0);
    txt_size(b, sizeof(b), 1536);
    CHECK(strcmp(b, "1.5 KB") == 0);
    txt_size(b, sizeof(b), 4u * 1024u * 1024u);
    CHECK(strcmp(b, "4.0 MB") == 0);
    txt_size(b, sizeof(b), 1024ull * 1024u * 1024u);
    CHECK(strcmp(b, "1.00 GB") == 0);
    txt_size(b, sizeof(b), 32ull * 1024u * 1024u * 1024u);
    CHECK(strcmp(b, "32.0 GB") == 0);

    txt_bar(b, sizeof(b), 5, 10, 10);
    CHECK(strcmp(b, "[#####.....]") == 0);
    txt_bar(b, sizeof(b), 20, 10, 4);
    CHECK(strcmp(b, "[####]") == 0);
    txt_bar(b, sizeof(b), 3, 0, 4);
    CHECK(strcmp(b, "[....]") == 0);
    txt_bar(b, 6, 1, 1, 50); /* width clamped to the buffer */
    CHECK(strcmp(b, "[###]") == 0);
    txt_bar(b, 3, 1, 1, 50);
    CHECK(b[0] == '\0');

    scr_clear(&s);
    scr_printf(&s, 0, "%s", "\xed\x95\x9c\xea\xb8\x80 ok\n\xed\x95!\xff"); /* Hangul stays, broken bytes and controls -> '?' */
    CHECK(strcmp(s.line[0], "\xed\x95\x9c\xea\xb8\x80 ok??\?!?") == 0);
    scr_ascii(&s, 0, b, sizeof(b));
    CHECK(strcmp(b, "?????? ok??\?!?") == 0);
    scr_printf(&s, 0, "patched\tx/y");
    scr_style(&s, 0, TS_SELECTED);
    scr_ascii(&s, 0, b, sizeof(b));
    CHECK(strcmp(b, "> patched   x/y") == 0);
    scr_bar(&s, 5, 1, 2);
    CHECK(s.bar_value == 500);
    scr_ascii(&s, 5, b, sizeof(b));
    CHECK(strlen(b) == UI_COLS - 2 && b[1] == '#' && b[40] == '.');
    s.bar_row = 0;
    s.busy_row = 3;
    s.busy_since = 1000;
    s.lang = UI_LANG_EN;
    scr_tick(&s, 1000 + 75 * 1000);
    CHECK(strcmp(s.line[3], "Working  1:15") == 0);
    s.busy_row = 0;
    {   /* 60 Korean letters: cut between two of them */
        char k[200];
        int i;
        for (i = 0; i < 60; i++) memcpy(k + 3 * i, "\xed\x95\x9c", 3);
        k[180] = 0;
        scr_printf(&s, 2, "%s", k);
        CHECK(strlen(s.line[2]) == UI_WIDE_COLS / 2 * 3);
        s.lang = UI_LANG_KO;
    }
    memset(b, 'x', sizeof(b) - 1);
    b[sizeof(b) - 1] = '\0';
    scr_printf(&s, 1, "%s%s%s", b, b, b);
    CHECK(strlen(s.line[1]) == UI_COLS);
    scr_printf(&s, -1, "nope");
    scr_printf(&s, UI_ROWS, "nope");
    check_screen_invariants(&s);
}

static void test_init_error(void)
{
    ui_app app;
    ui_config c = default_cfg();
    fake_reset();
    pf_reset();
    c.init_error = "Mocha_InitLibrary failed: MOCHA_RESULT_UNSUPPORTED_COMMAND";
    ui_init(&app, &PF, &c);
    ui_start(&app);
    CHECK(g_fake.load_calls == 0);
    CHECK(app.state == UI_ST_FATAL);
    CHECK(screen_has_app(&app, "Mocha/Aroma not available"));
    CHECK(screen_has_app(&app, "UNSUPPORTED_COMMAND"));
    CHECK(screen_has_app(&app, "Nothing on the console was changed."));
    press(&app, UI_BTN_A | UI_BTN_X | UI_BTN_Y);
    CHECK(!ui_wants_exit(&app));
    press(&app, UI_BTN_B);
    CHECK(ui_wants_exit(&app));
    ui_free(&app);
}

static void test_manifest_error(void)
{
    ui_app app;
    ui_config c = default_cfg();
    fake_reset();
    pf_reset();
    g_fake.load_rc = KP_E_FORMAT;
    g_fake.load_err = "manifest.txt line 7: orig-sha1 must be 40 hex digits, got 'zz' (a long explanation "
                      "that certainly does not fit on one 66 column row of the GamePad screen at all)";
    ui_init(&app, &PF, &c);
    ui_start(&app);
    CHECK(g_fake.load_calls == 1);
    CHECK(app.state == UI_ST_FATAL);
    CHECK(screen_has_app(&app, "Cannot load the patch package (bad format)."));
    CHECK(screen_has_app(&app, "manifest.txt line 7"));
    CHECK(screen_has_app(&app, "certainly does not fit")); /* wrapped onto the next row */
    CHECK(log_has("Loading package"));
    press(&app, UI_BTN_B);
    CHECK(ui_wants_exit(&app));
    ui_free(&app);
    CHECK(g_fake.live_manifests == 0);
}

static void test_empty_package(void)
{
    ui_app app;
    ui_config c = default_cfg();
    fake_reset();
    pf_reset();
    g_fake.file_count = 0;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    CHECK(app.state == UI_ST_FATAL);
    CHECK(screen_has_app(&app, "lists no files"));
    ui_free(&app);
    CHECK(g_fake.live_manifests == 0);
}

static void test_full_flow(void)
{
    ui_app app;
    ui_config c = default_cfg();
    ui_screen s;

    fake_reset();
    pf_reset();
    setup_15();
    g_fake.recover_index = 3;
    ui_init(&app, &PF, &c);
    ui_start(&app);

    /* status pass */
    CHECK(g_fake.status_calls == 1);
    CHECK(g_fake.last_status_opt.dry_run == 1);
    CHECK(g_fake.last_status_opt.log_file == NULL);
    CHECK(strcmp(g_fake.last_status_opt.mlc_root, "storage_mlc:") == 0);
    CHECK(strcmp(g_fake.last_status_opt.backup_root, "fs:/vol/external01/wiiu/kopatch/backup") == 0);
    CHECK(log_has("Checking files (read only)..."));
    CHECK(log_has("File 15 of 15  (100%)"));
    CHECK(P.busy_on_calls == 0);
    CHECK(app.state == UI_ST_MAIN);

    s = render(&app);
    CHECK(screen_has(&s, "Package korean-patch-wiiu 2.4.0 | Region USA | System 5.5.6U"));
    CHECK(screen_has(&s, "Original 6  Patched 2  Old patch 2  Unknown 1"));
    CHECK(screen_has(&s, "Not on this console: 4"));
    CHECK(screen_has(&s, "UNKNOWN files do not match"));
    CHECK(screen_has(&s, "File (11 files, 1-9)"));
    CHECK(strcmp(s.line[6], "original\t00050010/10047100/Common/Message/AllMessage.szs") == 0 && s.style[6] == TS_SELECTED);
    CHECK(!screen_has(&s, "10047000")); /* absent file not listed */
    CHECK(screen_has(&s, "A: install/update"));

    /* scrolling */
    press(&app, UI_BTN_UP); /* already at the top */
    CHECK(app.sel == 0);
    {
        int i;
        for (i = 0; i < 20; i++)
            press(&app, UI_BTN_DOWN);
    }
    CHECK(app.sel == 10);
    s = render(&app);
    CHECK(screen_has(&s, "File (11 files, 3-11)"));
    CHECK(screen_has(&s, "original\t00050010/1001a100"));
    press(&app, UI_BTN_L);
    CHECK(app.sel == 1);
    press(&app, UI_BTN_R);
    CHECK(app.sel == 10);
    press(&app, UI_BTN_LEFT);
    press(&app, UI_BTN_LEFT);
    CHECK(app.sel == 0 && app.scroll == 0);
    /* the unknown file shows the engine message in the detail row */
    {
        int i;
        for (i = 0; i < 6; i++)
            press(&app, UI_BTN_DOWN);
    }
    s = render(&app);
    CHECK(screen_has(&s, "UNKNOWN\t"));
    CHECK(screen_has(&s, "  no variant matches"));

    /* install confirmation; A still held from the menu press must not count (release first) */
    {
        int i;
        frame(&app, UI_BTN_A, UI_BTN_A, 16);
        CHECK(app.state == UI_ST_CONFIRM);
        for (i = 0; i < 400; i++)
            frame(&app, 0, UI_BTN_A, 16);
    }
    CHECK(g_fake.apply_calls == 0);
    s = render(&app);
    CHECK(screen_has(&s, "INSTALL / UPDATE THE KOREAN PATCH"));
    CHECK(screen_has(&s, "Patch 6 original file(s), update 2 old-patch file(s)."));
    CHECK(screen_has(&s, "SD free: 1.00 GB  Backup needs about: 6.0 MB"));
    CHECK(!screen_has(&s, "WARNING"));
    CHECK(screen_has(&s, "Hold A for 3 seconds"));

    CHECK(app.state == UI_ST_CONFIRM);
    CHECK(g_fake.apply_calls == 0);
    frame(&app, 0, 0, 16); /* release: armed */
    hold_a(&app, 2000);    /* too short */
    CHECK(app.state == UI_ST_CONFIRM);
    CHECK(app.hold_ms >= 1900 && app.hold_ms < UI_CONFIRM_HOLD_MS);
    s = render(&app);
    CHECK(s.bar_row == 15 && s.bar_value > 600 && s.bar_value < 700);
    frame(&app, 0, 0, 16); /* let go: progress resets */
    CHECK(app.hold_ms == 0);
    CHECK(g_fake.apply_calls == 0);

    /* B cancels */
    press(&app, UI_BTN_B);
    CHECK(app.state == UI_ST_MAIN);
    CHECK(g_fake.apply_calls == 0);

    /* now really install */
    press(&app, UI_BTN_A);
    frame(&app, 0, 0, 16);
    log_clear();
    hold_a(&app, 3200);
    CHECK(g_fake.apply_calls == 1);
    CHECK(g_fake.busy_at_apply == 1);
    CHECK(P.busy == 0 && P.busy_on_calls == 1 && P.busy_off_calls == 1);
    CHECK(g_fake.last_apply_opt.dry_run == 0);
    CHECK(g_fake.last_apply_opt.log_file && strcmp(g_fake.last_apply_opt.log_file, c.log_file) == 0);
    CHECK(g_fake.last_apply_opt.bfttf_key_file == NULL);
    CHECK(log_has("INSTALLING - please wait."));
    CHECK(log_has("The HOME button is disabled until this finishes."));
    CHECK(log_has("Step 1 of 2: checking every file"));
    CHECK(log_has("Step 2 of 2: writing to the console"));
    CHECK(log_has("File 0 of 15  (0%)"));
    CHECK(log_has("File 14 of 15"));
    CHECK(log_has("Now:  0005001b/10042400/CafeStd.ttf"));
    CHECK(log_has("about 20 seconds"));
    CHECK(log_has("Last: 00050010/10047100/Common/Message/AllMessage.szs (applied)"));
    CHECK(P.sd_calls == 2); /* once for each visit of the confirm screen, not again by the engine */
    CHECK(app.state == UI_ST_REPORT);
    s = render(&app);
    CHECK(screen_has(&s, "Install finished with problems"));
    CHECK(screen_has(&s, "Applied 6  Updated 2  Already 2  Restored 0"));
    CHECK(screen_has(&s, "Skipped 1  Failed 0  Absent 4  Recovered 1"));
    CHECK(screen_has(&s, "Log: SD:/wiiu/kopatch/log.txt"));
    CHECK(screen_has(&s, "Result"));
    CHECK(screen_has(&s, "applied\t"));
    CHECK(screen_has(&s, "File (11 files, 1-9)"));
    press(&app, UI_BTN_DOWN); /* second listed file = file 3 (file 2 is absent) */
    s = render(&app);
    CHECK(screen_has(&s, "applied\t0005001b/10042400/CafeStd.ttf"));
    CHECK(screen_has(&s, "(recovered) removed leftover .kptmp"));

    /* back: re-check, nothing left to install */
    press(&app, UI_BTN_A);
    CHECK(g_fake.status_calls == 2);
    CHECK(app.state == UI_ST_MAIN);
    s = render(&app);
    CHECK(screen_has(&s, "Original 0  Patched 10  Old patch 0  Unknown 1"));
    press(&app, UI_BTN_A);
    CHECK(app.state == UI_ST_MAIN);
    CHECK(screen_has_app(&app, "Nothing to install"));
    press(&app, UI_BTN_Y);
    CHECK(g_fake.status_calls == 3);
    CHECK(!screen_has_app(&app, "Nothing to install"));

    /* restore: X, cancel, X, hold */
    press(&app, UI_BTN_X);
    CHECK(app.state == UI_ST_CONFIRM);
    CHECK(screen_has_app(&app, "RESTORE ORIGINAL FILES FROM THE BACKUP"));
    press(&app, UI_BTN_B);
    CHECK(app.state == UI_ST_MAIN);
    press(&app, UI_BTN_X);
    hold_a(&app, 3200);
    CHECK(g_fake.restore_calls == 1);
    CHECK(g_fake.busy_at_restore == 1);
    CHECK(P.busy == 0);
    CHECK(app.state == UI_ST_REPORT);
    s = render(&app);
    CHECK(screen_has(&s, "Restore finished with problems"));
    CHECK(screen_has(&s, "Restored 10"));
    press(&app, UI_BTN_B);
    CHECK(app.state == UI_ST_MAIN);
    CHECK(screen_has_app(&app, "Original 10  Patched 0"));

    press(&app, UI_BTN_B);
    CHECK(ui_wants_exit(&app));
    ui_free(&app);
    CHECK(g_fake.live_manifests == 0);
    if (g_fail)
        dump(&app);
}

static void test_success_and_warnings(void)
{
    ui_app app;
    ui_config c = default_cfg();
    ui_screen s;
    size_t i;

    fake_reset();
    pf_reset();
    g_fake.file_count = 3;
    for (i = 0; i < 3; i++) {
        g_fake.paths[i] = P15[i];
        g_fake.state[i] = KP_ST_ORIGINAL;
        g_fake.orig_size[i] = 40u * 1024u * 1024u;
    }
    P.sd_bytes = 50u * 1024u * 1024u; /* less than the 120 MB backup */
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_A);
    s = render(&app);
    CHECK(screen_has(&s, "Backup needs about: 120.0 MB"));
    CHECK(screen_has(&s, "WARNING: the SD card looks too full"));
    press(&app, UI_BTN_B);
    P.sd_rc = -1;
    press(&app, UI_BTN_A);
    s = render(&app);
    CHECK(screen_has(&s, "SD free: unknown"));
    frame(&app, 0, 0, 16);
    hold_a(&app, 3100);
    s = render(&app);
    CHECK(screen_has(&s, "Install finished successfully."));
    CHECK(screen_has(&s, "B exits. Then power off"));
    ui_free(&app);
}

/* n files in state st; install (op = A) or restore (op = X) held through */
static void run_simple(ui_app *app, const ui_platform *pf, const ui_config *c, size_t n, kp_state st, uint32_t op)
{
    size_t i;
    fake_reset();
    pf_reset();
    g_fake.file_count = n;
    for (i = 0; i < n; i++) {
        g_fake.paths[i] = P15[i];
        g_fake.state[i] = st;
        g_fake.orig_size[i] = 1024u;
    }
    ui_init(app, pf, c);
    ui_start(app);
    press(app, op);
    frame(app, 0, 0, 16);
    hold_a(app, 3100);
}

static void test_exit_offer(void)
{
    ui_app app;
    ui_config c = default_cfg();
    ui_screen s;

    /* install without problems: B leaves the app (once) and the power-off + unplug step is a must */
    run_simple(&app, &PF, &c, 3, KP_ST_ORIGINAL, UI_BTN_A);
    CHECK(app.state == UI_ST_REPORT && g_fake.apply_calls == 1);
    s = render(&app);
    CHECK(screen_has(&s, "Install finished successfully."));
    CHECK(screen_has(&s, "B: exit  A: back  Log: SD:/wiiu/kopatch/log.txt"));
    CHECK(screen_has(&s, "B exits. Then power off, unplug it 10 s, plug in, turn on.") && s.style[16] == TS_WARN);
    press(&app, UI_BTN_LEFT); /* other keys do nothing */
    CHECK(app.state == UI_ST_REPORT);
    press(&app, UI_BTN_B);
    CHECK(app.state == UI_ST_EXIT && ui_wants_exit(&app) && app.unplug_hint);
    CHECK(screen_has_app(&app, "Exiting...") && screen_has_app(&app, "Now power off, unplug it 10 s, plug it in and turn it on."));
    press(&app, UI_BTN_B);
    press(&app, UI_BTN_A);
    CHECK(app.state == UI_ST_EXIT);
    CHECK(g_fake.status_calls == 1); /* no re-check before leaving */
    ui_free(&app);

    /* A still goes back to the menu (and re-checks); B there leaves without the hint */
    run_simple(&app, &PF, &c, 3, KP_ST_ORIGINAL, UI_BTN_A);
    press(&app, UI_BTN_A);
    CHECK(app.state == UI_ST_MAIN && g_fake.status_calls == 2);
    press(&app, UI_BTN_B);
    CHECK(ui_wants_exit(&app) && !app.unplug_hint && !screen_has_app(&app, "unplug"));
    ui_free(&app);

    /* restore without problems: the same, in Korean too */
    c.lang = UI_LANG_KO;
    run_simple(&app, &PF, &c, 3, KP_ST_PATCHED, UI_BTN_X);
    CHECK(app.state == UI_ST_REPORT && g_fake.restore_calls == 1);
    s = render(&app);
    CHECK(screen_has(&s, "되돌리기가 끝났습니다. 모두 정상입니다."));
    CHECK(screen_has(&s, "B: 끝내기   A: 처음으로   기록: SD:/wiiu/kopatch/log.txt"));
    CHECK(screen_has(&s, "B로 끝낸 뒤 전원 버튼으로 본체를 끄고, 전원 코드를 뽑고 10초 뒤 다시 꽂은 다음 켜세요."));
    press(&app, UI_BTN_B);
    CHECK(ui_wants_exit(&app) && app.unplug_hint);
    CHECK(screen_has_app(&app, "나가는 중") && screen_has_app(&app, "전원 버튼으로 본체를 끄고, 전원 코드를 뽑고 10초 뒤 다시 꽂은 다음 켜세요."));
    ui_free(&app);
    c.lang = UI_LANG_EN;

    /* a file failed: no hint, A/B go back as before */
    fake_reset();
    pf_reset();
    setup_15();
    g_fake.fail_index = 1;
    g_fake.fail_msg = "write failed";
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_A);
    frame(&app, 0, 0, 16);
    hold_a(&app, 3100);
    CHECK(app.state == UI_ST_REPORT && app.op_report.failed > 0);
    s = render(&app);
    CHECK(screen_has(&s, "A/B: menu  Log:") && !screen_has(&s, "B: exit") && !screen_has(&s, "unplug"));
    press(&app, UI_BTN_B);
    CHECK(app.state == UI_ST_MAIN && !ui_wants_exit(&app));
    ui_free(&app);

    /* restore with skipped files: partial, no hint */
    fake_reset();
    pf_reset();
    setup_15(); /* the unknown file is skipped */
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_X);
    hold_a(&app, 3100);
    CHECK(app.state == UI_ST_REPORT && app.op_report.skipped > 0 && app.op_report.failed == 0);
    CHECK(screen_has_app(&app, "finished with problems") && !screen_has_app(&app, "B: exit"));
    press(&app, UI_BTN_B);
    CHECK(app.state == UI_ST_MAIN);
    ui_free(&app);

    /* the engine stopped with an error: no hint */
    fake_reset();
    pf_reset();
    setup_15();
    g_fake.restore_rc = KP_E_IO;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_X);
    hold_a(&app, 3100);
    CHECK(app.state == UI_ST_REPORT && app.op_rc < 0);
    CHECK(!screen_has_app(&app, "B: exit") && !screen_has_app(&app, "unplug"));
    press(&app, UI_BTN_B);
    CHECK(app.state == UI_ST_MAIN);
    ui_free(&app);
    CHECK(g_fake.live_manifests == 0);
}

static void test_engine_error_and_long_message(void)
{
    ui_app app;
    ui_config c = default_cfg();
    ui_screen s;
    char longmsg[400];

    fake_reset();
    pf_reset();
    setup_15();
    memset(longmsg, 'm', sizeof(longmsg) - 1);
    memcpy(longmsg, "write \xed\x95\x9c failed:", 17);
    longmsg[sizeof(longmsg) - 1] = '\0';
    g_fake.fail_index = 1;
    g_fake.fail_msg = longmsg;
    g_fake.apply_rc = KP_E_IO;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_A);
    frame(&app, 0, 0, 16);
    hold_a(&app, 3100);
    CHECK(app.state == UI_ST_REPORT);
    s = render(&app);
    CHECK(screen_has(&s, "Install stopped with an error: I/O error"));
    CHECK(screen_has(&s, "FAILED\t"));
    CHECK(screen_has(&s, "  write ??? failed:mmmm"));
    CHECK(strlen(app.entries[1].msg) == UI_MSG_LEN - 1);
    ui_free(&app);
}

static void test_not_ready(void)
{
    ui_app app;
    ui_config c = default_cfg();
    ui_screen s;

    fake_reset();
    pf_reset();
    setup_15();
    g_fake.fail_index = 1;
    g_fake.fail_msg = "cannot read diff diffs/x.kdf";
    g_fake.not_ready = 1;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_A);
    s = render(&app);
    CHECK(screen_has(&s, "If any file is not ready, nothing is installed."));
    frame(&app, 0, 0, 16);
    hold_a(&app, 3100);
    CHECK(app.state == UI_ST_REPORT);
    CHECK(g_fake.last_apply_opt.partial == 0);
    CHECK(g_fake.space_rc[0] == 0 && g_fake.space[0] == P.sd_bytes);
    CHECK(g_fake.space_rc[1] == 0 && g_fake.space[1] == 77);
    s = render(&app);
    CHECK(screen_has(&s, "NOTHING WAS INSTALLED: some files are not ready (FAILED/SKIP)."));
    CHECK(screen_has(&s, "cannot read diff"));
    CHECK(!app.entries[0].has_result && app.entries[1].has_result); /* a passed check is no result */
    ui_free(&app);
    /* the font could not be installed */
    g_fake.not_ready = 0;
    g_fake.apply_rc = KP_E_FONT;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_A);
    frame(&app, 0, 0, 16);
    hold_a(&app, 3100);
    s = render(&app);
    CHECK(screen_has(&s, "STOPPED: the Korean font could not be installed."));
    ui_free(&app);
}

static void test_nothing_on_console(void)
{
    ui_app app;
    ui_config c = default_cfg();
    ui_screen s;
    size_t i;

    fake_reset();
    pf_reset();
    g_fake.file_count = 4;
    for (i = 0; i < 4; i++) {
        g_fake.paths[i] = P15[i];
        g_fake.state[i] = KP_ST_MISSING;
    }
    ui_init(&app, &PF, &c);
    ui_start(&app);
    s = render(&app);
    CHECK(screen_has(&s, "Not on this console: 4"));
    CHECK(screen_has(&s, "(no package file is on this console)"));
    press(&app, UI_BTN_DOWN);
    press(&app, UI_BTN_R);
    CHECK(app.sel == 0);
    press(&app, UI_BTN_X);
    CHECK(app.state == UI_ST_MAIN);
    CHECK(screen_has_app(&app, "Nothing to restore"));
    press(&app, UI_BTN_A);
    CHECK(screen_has_app(&app, "Nothing to install"));
    CHECK(g_fake.apply_calls == 0 && g_fake.restore_calls == 0);
    ui_free(&app);
}

/* power was cut between the two renames of the last file: it looks "absent", everything else is patched.
 * The user must see it and A must run the engine (which puts the file back). */
static void test_interrupted_run(void)
{
    ui_app app;
    ui_config c = default_cfg();
    ui_screen s;

    fake_reset();
    pf_reset();
    g_fake.file_count = 2;
    g_fake.paths[0] = P15[0];
    g_fake.paths[1] = P15[1];
    g_fake.state[0] = KP_ST_PATCHED;
    g_fake.state[1] = KP_ST_MISSING;
    g_fake.leftover[1] = 1;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    s = render(&app);
    CHECK(screen_has(&s, "INTERRUPTED"));
    CHECK(screen_has(&s, "(2 files, 1-2)"));
    press(&app, UI_BTN_A);
    CHECK(app.state == UI_ST_CONFIRM);
    press(&app, UI_BTN_B);
    CHECK(app.state == UI_ST_MAIN);
    ui_free(&app);
}

/* the same runs in Korean; the - button changes the language */
static void test_korean(void)
{
    ui_app app;
    ui_config c = default_cfg();
    int pass;

    for (pass = 0; pass < 4; pass++) { /* 0: all goes well; 1: failure; 2: not ready; 3: no package */
        fake_reset();
        pf_reset();
        setup_15();
        if (pass == 0) g_fake.state[8] = KP_ST_PATCHED;
        if (pass >= 1) { g_fake.fail_index = 1; g_fake.fail_msg = "cannot write temp file (file unchanged)"; }
        g_fake.not_ready = pass == 2;
        if (pass == 3) { g_fake.load_rc = KP_E_FORMAT; g_fake.load_err = "manifest.txt line 7"; }
        P.font_rc = 0;
        P.font_byte = 0x11;
        c.lang = UI_LANG_KO;
        ui_init(&app, &PF, &c);
        ui_start(&app);
        if (pass == 3) {
            CHECK(app.state == UI_ST_FATAL && screen_has_app(&app, "패치 파일을 불러오지 못했습니다"));
            ui_free(&app);
            continue;
        }
        CHECK(log_has("본체 파일을 확인하는 중"));
        CHECK(screen_has_app(&app, "설치 전\t본체 설정\tAllMessage.szs"));
        CHECK(screen_has_app(&app, "설치 전\t시스템 글꼴\tCafeStd.ttf"));
        CHECK(screen_has_app(&app, "시스템 글꼴: 새 글꼴 설치 전"));
        press(&app, UI_BTN_LANG);
        CHECK(P.saved_lang == UI_LANG_EN && screen_has_app(&app, "A: install/update") && screen_has_app(&app, "Korean"));
        press(&app, UI_BTN_LANG);
        CHECK(P.saved_lang == UI_LANG_KO && screen_has_app(&app, "A: 설치"));
        log_clear();
        press(&app, UI_BTN_A);
        CHECK(log_has("빈 공간을 확인하는 중")); /* shown before the slow question */
        CHECK(screen_has_app(&app, "한국어 패치를 설치할까요?"));
        hold_a(&app, 3100);
        CHECK(app.state == UI_ST_REPORT);
        CHECK(log_has("1/2 단계: 본체의 빈 공간 확인") && log_has("1/2 단계: 파일 점검"));
        if (pass == 0) {
            CHECK(log_has("지금: 시스템 글꼴  CafeStd.ttf") && log_has("20초쯤"));
            CHECK(screen_has_app(&app, "설치가 끝났습니다. 모두 정상입니다."));
            CHECK(screen_has_app(&app, "B로 끝낸 뒤 전원 버튼으로 본체를 끄고"));
            press(&app, UI_BTN_A);
            CHECK(app.font == UI_FONT_RESTART && screen_has_app(&app, "아직 예전 글꼴을 쓰는 중"));
            press(&app, UI_BTN_A);
            CHECK(screen_has_app(&app, "새로 설치할 것이 없습니다"));
            P.font_byte = 0; /* (the fake package's result hash) */
            press(&app, UI_BTN_Y);
            CHECK(app.font == UI_FONT_NEW && screen_has_app(&app, "새 글꼴을 쓰는 중"));
            press(&app, UI_BTN_X);
            CHECK(screen_has_app(&app, "설치 전 파일로 되돌릴까요?"));
            hold_a(&app, 3100);
            CHECK(log_has("원본으로 되돌리는 중") && screen_has_app(&app, "되돌리기가 끝났습니다"));
        } else {
            CHECK(screen_has_app(&app, pass == 2 ? "설치하지 않았습니다" : "문제가 있습니다"));
            CHECK(screen_has_app(&app, "본체에 쓰지 못했습니다 (원래 파일은 그대로)"));
            CHECK(screen_has_app(&app, "사진으로") == (pass == 1));
        }
        ui_free(&app);
    }
    /* Korean cannot be drawn: English stays */
    fake_reset();
    pf_reset();
    setup_15();
    c.lang = UI_LANG_EN;
    c.lang_fixed = 1;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_LANG);
    CHECK(app.lang == UI_LANG_EN && P.saved_lang == -1 && !screen_has_app(&app, "Korean\n"));
    ui_free(&app);
}

static void test_status_error_and_defaults(void)
{
    ui_app app;
    ui_config c;
    fake_reset();
    pf_reset();
    setup_15();
    g_fake.status_rc = KP_E_IO;
    memset(&c, 0, sizeof(c));
    c.lang = UI_LANG_EN;
    c.mlc_root = "storage_mlc:";
    c.pkg_dir = "pkg";
    c.backup_root = "pkg/backup";
    ui_init(&app, &PF, &c); /* no region/sysver/log: defaults */
    ui_start(&app);
    CHECK(screen_has_app(&app, "Region ? | System ?"));
    CHECK(screen_has_app(&app, "Status check error: I/O error"));
    ui_free(&app);

    /* missing paths are refused before touching the engine */
    fake_reset();
    pf_reset();
    memset(&c, 0, sizeof(c));
    ui_init(&app, &PF, &c);
    ui_start(&app);
    CHECK(app.state == UI_ST_FATAL);
    CHECK(g_fake.load_calls == 0);
    ui_free(&app);
}

/* restore turns the SD font plugin off (Y: no), install turns it back on; only after a run without failures */
static void test_font_plugin(void)
{
    ui_app app;
    ui_config c = default_cfg();
    ui_screen s;

    /* no plugin on the SD card: nothing offered, nothing touched */
    fake_reset();
    pf_reset();
    setup_15();
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_X);
    CHECK(app.state == UI_ST_CONFIRM && !app.plug_offer);
    CHECK(!screen_has_app(&app, "font plugin"));
    press(&app, UI_BTN_Y); /* Y does nothing here */
    CHECK(app.state == UI_ST_CONFIRM);
    hold_a(&app, 3100);
    CHECK(app.state == UI_ST_REPORT && app.plug_result == UI_PLUG_NONE);
    CHECK(P.renames == 0 && P.removes == 0);
    CHECK(!screen_has_app(&app, "Plugin"));
    ui_free(&app);

    /* the plugin is there: offered, on by default; restore without failures turns it off */
    fake_reset();
    pf_reset();
    setup_15();
    P.wps = 1;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    CHECK(P.renames == 0);
    press(&app, UI_BTN_X);
    CHECK(app.plug_offer && app.plug_on);
    s = render(&app);
    CHECK(screen_has(&s, "Y: also turn off the SD font plugin  [yes]"));
    CHECK(screen_has(&s, "Renames kopatch-font.wps to .wps.off; applies after a restart."));
    press(&app, UI_BTN_Y);
    CHECK(!app.plug_on && screen_has_app(&app, "Y: also turn off the SD font plugin  [no]"));
    press(&app, UI_BTN_Y);
    CHECK(app.plug_on);
    hold_a(&app, 3100);
    CHECK(app.state == UI_ST_REPORT && g_fake.restore_calls == 1);
    CHECK(app.plug_result == UI_PLUG_DONE && !P.wps && P.off && P.renames == 1 && P.removes == 0);
    CHECK(P.busy_at_rename == 1); /* still inside the busy part (HOME blocked) */
    CHECK(screen_has_app(&app, "Restore finished"));
    CHECK(screen_has_app(&app, "Recovered 0  Plugin: off"));
    press(&app, UI_BTN_B);
    CHECK(app.state == UI_ST_MAIN);
    /* again: nothing to turn off now, so nothing offered */
    press(&app, UI_BTN_X);
    CHECK(app.state == UI_ST_CONFIRM && !app.plug_offer);
    press(&app, UI_BTN_B);

    /* install offers to turn it back on and does so after a good run */
    press(&app, UI_BTN_A);
    CHECK(app.state == UI_ST_CONFIRM && app.plug_offer && app.plug_on);
    s = render(&app);
    CHECK(screen_has(&s, "Y: turn the SD font plugin back on  [yes]"));
    CHECK(screen_has(&s, "Renames kopatch-font.wps.off to .wps; applies after a restart."));
    CHECK(screen_has(&s, "SD free:")); /* the free space line is still there */
    frame(&app, 0, 0, 16);
    hold_a(&app, 3100);
    CHECK(app.state == UI_ST_REPORT && g_fake.apply_calls == 1);
    CHECK(app.plug_result == UI_PLUG_DONE && P.wps && !P.off && P.renames == 2);
    CHECK(screen_has_app(&app, "Plugin: on"));
    CHECK(P.other_paths == 0);
    ui_free(&app);

    /* Y: no -> the plugin stays */
    fake_reset();
    pf_reset();
    setup_15();
    P.wps = 1;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_X);
    press(&app, UI_BTN_Y);
    hold_a(&app, 3100);
    CHECK(app.state == UI_ST_REPORT && app.plug_result == UI_PLUG_NONE && P.wps && !P.off && P.renames == 0);
    ui_free(&app);

    /* a restore with a failure leaves the plugin alone and says so */
    fake_reset();
    pf_reset();
    setup_15();
    P.wps = 1;
    g_fake.restore_rc = KP_E_IO;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_X);
    hold_a(&app, 3100);
    CHECK(app.state == UI_ST_REPORT && app.plug_result == UI_PLUG_KEPT && P.wps && !P.off && P.renames == 0 && P.removes == 0);
    s = render(&app);
    CHECK(screen_has(&s, "Plugin: kept") && s.style[4] == TS_WARN);
    ui_free(&app);

    /* an old .wps.off is replaced: removed only because the .wps is there */
    fake_reset();
    pf_reset();
    setup_15();
    P.wps = 1;
    P.off = 1;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_A); /* install: .wps is there, so nothing to turn back on */
    CHECK(app.state == UI_ST_CONFIRM && !app.plug_offer);
    press(&app, UI_BTN_B);
    press(&app, UI_BTN_X);
    CHECK(app.plug_offer);
    hold_a(&app, 3100);
    CHECK(app.plug_result == UI_PLUG_DONE && !P.wps && P.off && P.removes == 1 && P.renames == 1);
    ui_free(&app);

    /* the .wps disappeared before the run: no remove, error shown */
    fake_reset();
    pf_reset();
    setup_15();
    P.wps = 1;
    P.off = 1;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_X);
    P.wps = 0;
    hold_a(&app, 3100);
    CHECK(app.plug_result == UI_PLUG_ERROR && P.off && P.removes == 0 && P.renames == 0);
    ui_free(&app);

    /* the rename fails (Korean screens) */
    fake_reset();
    pf_reset();
    setup_15();
    P.wps = 1;
    P.rename_rc = -1;
    c.lang = UI_LANG_KO;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_X);
    s = render(&app);
    CHECK(screen_has(&s, "Y: SD 글꼴 플러그인도 끄기  [예]"));
    CHECK(screen_has(&s, "kopatch-font.wps 이름을 kopatch-font.wps.off로 바꿉니다. 다시 시작하면 적용됩니다."));
    press(&app, UI_BTN_Y);
    CHECK(screen_has_app(&app, "Y: SD 글꼴 플러그인도 끄기  [아니요]"));
    press(&app, UI_BTN_Y);
    hold_a(&app, 3100);
    CHECK(app.plug_result == UI_PLUG_ERROR && P.wps && !P.off);
    s = render(&app);
    CHECK(screen_has(&s, "SD 글꼴 플러그인 이름 바꾸기 실패") && s.style[4] == TS_WARN);
    ui_free(&app);

    /* Korean texts of the other results */
    fake_reset();
    pf_reset();
    setup_15();
    P.wps = 1;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_X);
    hold_a(&app, 3100);
    CHECK(screen_has_app(&app, "SD 글꼴 플러그인 끔 (재시작 후 적용)"));
    press(&app, UI_BTN_B);
    press(&app, UI_BTN_A);
    CHECK(screen_has_app(&app, "Y: SD 글꼴 플러그인 다시 켜기  [예]"));
    CHECK(screen_has_app(&app, "kopatch-font.wps.off 이름을 kopatch-font.wps로 되돌립니다."));
    g_fake.not_ready = 1; /* nothing installed: the plugin stays off */
    g_fake.fail_index = 1;
    frame(&app, 0, 0, 16);
    hold_a(&app, 3100);
    CHECK(app.plug_result == UI_PLUG_KEPT && !P.wps && P.off);
    CHECK(screen_has_app(&app, "SD 글꼴 플러그인 그대로 둠 (문제가 있어서)"));
    ui_free(&app);

    /* no hooks or no path: never offered */
    fake_reset();
    pf_reset();
    setup_15();
    P.wps = 1;
    c = default_cfg();
    c.font_plugin = NULL;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_X);
    CHECK(!app.plug_offer);
    ui_free(&app);
}

static void test_gamepad_key(void)
{
    ui_app app;
    ui_config c = default_cfg();
    int k;

    for (k = 0; k < 2; k++) { /* without and with the GamePad part */
        fake_reset();
        pf_reset();
        setup_15();
        c.gamepad = k;
        ui_init(&app, &PF, &c);
        ui_start(&app);
        CHECK(app.state == UI_ST_MAIN);
        CHECK(screen_has_app(&app, "+: GamePad") == k);
        CHECK(!screen_has_app(&app, "GamePad's own screens")); /* the UNKNOWN warning has that row */
        g_fake.state[8] = KP_ST_PATCHED;
        press(&app, UI_BTN_Y);
        CHECK(screen_has_app(&app, "GamePad's own screens") == k);
        press(&app, UI_BTN_PLUS);
        CHECK(ui_wants_gamepad(&app) == k);
        CHECK(!ui_wants_exit(&app));
        if (k) {
            press(&app, UI_BTN_A | UI_BTN_B | UI_BTN_X); /* nothing happens while the GamePad screen runs */
            CHECK(ui_wants_gamepad(&app));
            CHECK(!ui_wants_exit(&app));
            CHECK(g_fake.apply_calls == 0 && g_fake.restore_calls == 0);
        }
        ui_gamepad_done(&app);
        CHECK(app.state == UI_ST_MAIN);
        ui_gamepad_done(&app); /* twice: no change */
        CHECK(app.state == UI_ST_MAIN);
        press(&app, UI_BTN_B);
        CHECK(ui_wants_exit(&app));
        ui_free(&app);
    }

    /* no package for the system: the GamePad still works, and back again shows the same error */
    fake_reset();
    pf_reset();
    g_fake.file_count = 0;
    c.gamepad = 1;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    CHECK(app.state == UI_ST_FATAL);
    CHECK(screen_has_app(&app, "+: GamePad Korean"));
    press(&app, UI_BTN_PLUS);
    CHECK(ui_wants_gamepad(&app));
    ui_gamepad_done(&app);
    CHECK(app.state == UI_ST_FATAL);
    CHECK(screen_has_app(&app, "lists no files"));
    ui_free(&app);

    /* no Mocha: nothing at all */
    fake_reset();
    pf_reset();
    c.init_error = "Mocha_InitLibrary failed";
    ui_init(&app, &PF, &c);
    ui_start(&app);
    CHECK(!screen_has_app(&app, "+: GamePad"));
    press(&app, UI_BTN_PLUS);
    CHECK(!ui_wants_gamepad(&app));
    ui_free(&app);
    c.init_error = NULL;

    /* the confirm and report screens do not open it */
    fake_reset();
    pf_reset();
    setup_15();
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_A);
    CHECK(app.state == UI_ST_CONFIRM);
    press(&app, UI_BTN_PLUS);
    CHECK(!ui_wants_gamepad(&app));
    ui_free(&app);
}

static void test_originals_from_server(void)
{
    static ui_app app;
    ui_config c = default_cfg();
    int ko;

    c.foreign_root = "fs:/vol/external01/wiiu/kopatch/backup-other";

    /* install over an unknown file: offered, off until X is pressed */
    for (ko = 0; ko < 2; ko++) {
        fake_reset();
        pf_reset();
        setup_15();
        s_downloads = 0;
        c.lang = ko ? UI_LANG_KO : UI_LANG_EN;
        ui_init(&app, &PF_NET, &c);
        ui_start(&app);
        CHECK(screen_has_app(&app, ko ? "원본으로 바꿀지" : "press A to choose"));
        press(&app, UI_BTN_A);
        CHECK(app.state == UI_ST_CONFIRM);
        CHECK(app.fetch_offer && !app.fetch_on);
        CHECK(screen_has_app(&app, ko ? "닌텐도 원본으로 바꾼 뒤 설치  [아니요]" : "unknown file(s)  [no]"));
        CHECK(screen_has_app(&app, ko ? "설치하지 않고" : "nothing is installed"));
        press(&app, UI_BTN_X);
        CHECK(app.fetch_on && app.state == UI_ST_CONFIRM);
        CHECK(screen_has_app(&app, ko ? "[예]" : "[yes]"));
        hold_a(&app, UI_CONFIRM_HOLD_MS + 64);
        CHECK(app.state == UI_ST_REPORT);
        CHECK(g_fake.last_apply_opt.fetch_original != NULL);
        CHECK(g_fake.last_apply_opt.foreign_root != NULL);
        CHECK(g_fake.last_status_opt.fetch_original == NULL && g_fake.last_status_opt.foreign_root == NULL);
        CHECK(s_downloads == 1);
        CHECK(screen_has_app(&app, ko ? "원본 1개 내려받음" : "Originals downloaded: 1"));
        ui_free(&app);
    }

    /* without X: the engine gets no download source, but still keeps copies */
    fake_reset();
    pf_reset();
    setup_15();
    s_downloads = 0;
    c.lang = UI_LANG_EN;
    ui_init(&app, &PF_NET, &c);
    ui_start(&app);
    press(&app, UI_BTN_A);
    hold_a(&app, UI_CONFIRM_HOLD_MS + 64);
    CHECK(g_fake.last_apply_opt.fetch_original == NULL && g_fake.last_apply_opt.foreign_root != NULL);
    CHECK(s_downloads == 0);
    press(&app, UI_BTN_A);

    /* restore: on by default, X turns it off; pressing X while A is held starts over */
    press(&app, UI_BTN_X);
    CHECK(app.state == UI_ST_CONFIRM && app.fetch_offer && app.fetch_on);
    CHECK(screen_has_app(&app, "download originals that have no backup  [yes]"));
    frame(&app, UI_BTN_A, UI_BTN_A, 16);
    frame(&app, 0, UI_BTN_A, 2000);
    frame(&app, UI_BTN_X, UI_BTN_A, 16);
    CHECK(!app.fetch_on);
    frame(&app, 0, UI_BTN_A, UI_CONFIRM_HOLD_MS);
    frame(&app, 0, UI_BTN_A, UI_CONFIRM_HOLD_MS);
    CHECK(app.state == UI_ST_CONFIRM && g_fake.restore_calls == 0);
    CHECK(screen_has_app(&app, "Files without a valid backup are skipped."));
    press(&app, UI_BTN_X);
    hold_a(&app, UI_CONFIRM_HOLD_MS + 64);
    CHECK(g_fake.restore_calls == 1 && g_fake.last_restore_opt.fetch_original != NULL);
    ui_free(&app);

    /* only unknown files, and a platform that cannot download: A has nothing to do, as before */
    fake_reset();
    pf_reset();
    g_fake.file_count = 1;
    g_fake.paths[0] = P15[1];
    g_fake.state[0] = KP_ST_UNKNOWN;
    ui_init(&app, &PF, &c);
    ui_start(&app);
    press(&app, UI_BTN_A);
    CHECK(app.state == UI_ST_MAIN);
    ui_free(&app);
    ui_init(&app, &PF_NET, &c);
    ui_start(&app);
    press(&app, UI_BTN_A);
    CHECK(app.state == UI_ST_CONFIRM);
    ui_free(&app);
}

int main(void)
{
    fake_reset();
    pf_reset();
    test_text();
    test_init_error();
    test_manifest_error();
    test_empty_package();
    test_full_flow();
    test_success_and_warnings();
    test_engine_error_and_long_message();
    test_not_ready();
    test_nothing_on_console();
    test_interrupted_run();
    test_korean();
    test_status_error_and_defaults();
    test_gamepad_key();
    test_originals_from_server();
    test_font_plugin();
    test_exit_offer();
    free(P.log);
    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
