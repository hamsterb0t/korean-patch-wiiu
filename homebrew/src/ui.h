/* Installer UI state machine. Pure C99: talks to the console only through ui_platform
 * and to the engine only through engine/include/kopatch.h, so the host tests can drive
 * it with a fake platform and a fake engine.
 */
#ifndef KOPATCH_UI_H
#define KOPATCH_UI_H

#include <stddef.h>
#include <stdint.h>

#include "kopatch.h"
#include "text.h"

/* Abstract buttons (the platform maps the GamePad onto these). */
enum {
    UI_BTN_A = 1u << 0,
    UI_BTN_B = 1u << 1,
    UI_BTN_X = 1u << 2,
    UI_BTN_Y = 1u << 3,
    UI_BTN_UP = 1u << 4,
    UI_BTN_DOWN = 1u << 5,
    UI_BTN_LEFT = 1u << 6,
    UI_BTN_RIGHT = 1u << 7,
    UI_BTN_L = 1u << 8,
    UI_BTN_R = 1u << 9,
    UI_BTN_LANG = 1u << 10, /* the - button: Korean / English */
    UI_BTN_PLUS = 1u << 11  /* the + button: the GamePad's own pictures (ui_config.gamepad) */
};

/* How long A must be held on a confirmation screen before anything is written. */
#define UI_CONFIRM_HOLD_MS 3000u
/* Rows of the scrollable file list. */
#define UI_LIST_ROWS 9

typedef struct {
    void *ctx;
    /* Draw this screen now. Used while the engine runs (the main loop is blocked then). */
    void (*present)(void *ctx, const ui_screen *s);
    /* busy=1 before writing files (block HOME menu, auto power-down), busy=0 afterwards. */
    void (*set_busy)(void *ctx, int busy);
    /* Free bytes on the SD card; return 0 on success, <0 if unknown. May be NULL. */
    int (*sd_free)(void *ctx, uint64_t *out_bytes);
    /* Monotonic milliseconds. */
    uint64_t (*now_ms)(void *ctx);
    /* Free bytes of the system storage; like sd_free. May be NULL. */
    int (*mlc_free)(void *ctx, uint64_t *out_bytes);
    /* kp_options.keep_owner. May be NULL. */
    int (*keep_owner)(void *ctx, const char *from, const char *to, char *note, size_t note_size);
    /* SHA-1 of the system font the console has in memory (not what a plugin hands out); 0 = ok. May be NULL. */
    int (*font_now)(void *ctx, uint8_t sha1[20]);
    /* Remember the language for the next start. May be NULL. */
    void (*save_lang)(void *ctx, ui_lang lang);
    /* Only for ui_config.font_plugin and the same path + ".off" (the SD font plugin). May be NULL:
     * then the plugin is never offered. file_exists: 1 = a file is there. rename/remove: 0 = ok. */
    int (*file_exists)(void *ctx, const char *path);
    int (*file_rename)(void *ctx, const char *from, const char *to);
    int (*file_remove)(void *ctx, const char *path);
    /* kp_options.fetch_original: originals from Nintendo's server. May be NULL: then it is never offered. */
    int (*fetch_original)(void *ctx, const char *rel, const uint8_t (*accept)[20], size_t count, kp_buf *out, char *why,
                          size_t why_size);
} ui_platform;

typedef struct {
    const char *mlc_root;    /* "storage_mlc:" on the console */
    const char *pkg_dir;     /* folder with manifest.txt */
    const char *backup_root; /* <pkg_dir>/backup */
    const char *foreign_root;/* <pkg_dir>/backup-other: copies of another patch's files; NULL = none */
    const char *log_file;    /* <pkg_dir>/log.txt */
    const char *log_display; /* how to tell the user where the log is, e.g. "SD:/wiiu/kopatch/log.txt" */
    const char *region;      /* e.g. "USA", "?" if unknown */
    const char *sysver;      /* e.g. "5.5.6U", "?" if unknown */
    const char *init_error;  /* non-NULL: Mocha/mount failed; show it and only allow exit */
    ui_lang lang;            /* language at the start */
    int lang_fixed;          /* 1: Korean cannot be drawn, so English stays */
    int gamepad;             /* 1: + opens the GamePad screen (gamepad-write), which the main loop runs */
    /* SD font plugin, e.g. "fs:/vol/external01/wiiu/environments/aroma/plugins/kopatch-font.wps"; NULL = none.
     * Restore offers to turn it off (rename to .wps.off), install offers to turn a .wps.off back on. */
    const char *font_plugin;
} ui_config;

typedef enum {
    UI_ST_FATAL = 0,   /* init or manifest error: B exits */
    UI_ST_MAIN,        /* status overview + menu */
    UI_ST_CONFIRM,     /* hold A to start install/restore */
    UI_ST_WORKING,     /* engine running (only visible through present()) */
    UI_ST_REPORT,      /* result of install/restore; after a run without problems B leaves the app */
    UI_ST_GAMEPAD,     /* the main loop runs the GamePad screen, then calls ui_gamepad_done */
    UI_ST_EXIT         /* main loop should leave */
} ui_state;

typedef enum { UI_OP_NONE = 0, UI_OP_STATUS, UI_OP_INSTALL, UI_OP_RESTORE, UI_OP_SPACE /* asking for the free space */ } ui_op;
typedef enum { UI_NOTE_NONE = 0, UI_NOTE_NO_INSTALL, UI_NOTE_NO_RESTORE } ui_note;
typedef enum { UI_FATAL_MOCHA = 0, UI_FATAL_INTERNAL, UI_FATAL_PACKAGE, UI_FATAL_EMPTY, UI_FATAL_MEMORY } ui_fatal;
/* SD font plugin step after install/restore: not asked for, done, left alone (the run had problems), rename failed */
typedef enum { UI_PLUG_NONE = 0, UI_PLUG_DONE, UI_PLUG_KEPT, UI_PLUG_ERROR } ui_plug;
/* RESTART: the new font file is installed, but the console still uses the font it loaded at power-on */
typedef enum { UI_FONT_UNKNOWN = 0, UI_FONT_NEW, UI_FONT_RESTART, UI_FONT_OLD } ui_font;

#define UI_MSG_LEN 64

typedef struct {
    kp_state state;            /* from the last kp_status */
    int has_result;            /* an install/restore event arrived for this file */
    kp_event_kind result;
    int recovered;             /* a KP_EV_RECOVERED event arrived */
    int attention;             /* kp_status: "absent", but the engine has something to say (interrupted run) */
    char msg[UI_MSG_LEN];      /* last non-empty engine message (sanitized) */
} ui_entry;

typedef struct {
    const ui_platform *pf;
    ui_config cfg;
    ui_state state;
    ui_lang lang;
    ui_font font;
    ui_op op;                  /* operation being confirmed / run / reported */

    kp_manifest *manifest;
    ui_entry *entries;         /* manifest->file_count entries */
    size_t entry_count;
    kp_report status_report;   /* from the last kp_status */
    int status_rc;
    kp_report op_report;       /* from the last kp_apply / kp_restore */
    int op_rc;

    ui_fatal fatal;
    int fatal_code;
    char fatal_detail[3 * UI_COLS + 1]; /* wrapped over up to 3 rows */
    ui_note note;              /* one-line hint on the main screen */
    size_t sel;                /* selected row of the current list (visible entries only) */
    size_t scroll;             /* first visible row of the current list */
    ui_op running;             /* operation inside the engine right now */

    uint64_t hold_start;       /* 0 = A not held on the confirm screen */
    int hold_armed;            /* A must be released once after entering confirm */
    uint64_t hold_ms;          /* how long A has been held */

    int sd_free_known, sd_free_asked; /* asked: the answer is kept for the run that follows */
    uint64_t sd_free;
    uint64_t backup_need;      /* rough bytes the backup will need */

    /* progress (UI_ST_WORKING) */
    size_t prog_total, prog_done, begun;
    const char *prog_path;     /* file being worked on (string of the manifest) */
    const char *last_path;     /* last finished file; NULL = none */
    kp_event_kind last_kind;
    kp_state last_state;
    uint64_t busy_since;
    int checking;              /* kp_apply is still checking; nothing written yet */
    int writing;               /* KP_EV_BEGIN came: files are being replaced */
    int space;                 /* waiting for the free space of 1 = SD card, 2 = system storage */

    /* SD font plugin (ui_config.font_plugin) */
    int plug_offer;            /* confirm screen: restore can turn it off / install can turn it back on */
    int plug_on;               /* the choice (Y toggles); starts at 1 */
    ui_plug plug_result;       /* report screen */

    /* originals from Nintendo's server (ui_platform.fetch_original) */
    int fetch_offer;           /* confirm screen: X toggles it */
    int fetch_on;              /* the choice: off for an install over unknown files, on otherwise */
    int fetching;              /* a download is running */

    int unplug_hint;           /* UI_ST_EXIT came from a good report: say to power off and unplug for 10 s */
} ui_app;

void ui_init(ui_app *app, const ui_platform *pf, const ui_config *cfg);
/* 1 = the main loop should run the GamePad screen now and call ui_gamepad_done afterwards. */
int ui_wants_gamepad(const ui_app *app);
void ui_gamepad_done(ui_app *app);
/* Load the manifest and run the first status check (blocking; draws through present()). */
void ui_start(ui_app *app);
/* One frame of input: pressed = newly pressed buttons, held = buttons currently down. */
void ui_input(ui_app *app, uint32_t pressed, uint32_t held);
void ui_render(const ui_app *app, ui_screen *s);
int ui_wants_exit(const ui_app *app);
void ui_free(ui_app *app);

/* Short tags used on screen (exposed for tests). */
const char *ui_state_tag(kp_state st);
const char *ui_result_tag(kp_event_kind k);

#endif
