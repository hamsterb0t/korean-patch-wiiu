/* Text screen model for the kopatch installer UI.
 * Pure C99, no console APIs: the same screen is drawn by gfx.cpp (or with OSScreen when the
 * console fonts cannot be used) and inspected as plain strings by the host tests.
 */
#ifndef KOPATCH_TEXT_H
#define KOPATCH_TEXT_H

#include <stddef.h>
#include <stdint.h>

/* 18 rows x 66 columns fits the GamePad (854x480) OSScreen font grid; the TV shows the same text. */
#define UI_ROWS 18
#define UI_COLS 66
#define UI_WIDE_COLS 88 /* a row with Korean text (drawn by gfx.cpp, which also makes a long row smaller) */
#define UI_LINE 256     /* bytes of a row, UTF-8 */

typedef enum { UI_LANG_KO = 0, UI_LANG_EN } ui_lang;
typedef enum { TS_NORMAL = 0, TS_TITLE, TS_DIM, TS_GOOD, TS_WARN, TS_BAD, TS_KEYS, TS_SELECTED } txt_style;

typedef struct {
    char line[UI_ROWS][UI_LINE]; /* always NUL-terminated UTF-8; '\t' goes to the next column */
    unsigned char style[UI_ROWS]; /* txt_style */
    int lang;                     /* ui_lang */
    int bar_row;                  /* 0 = none: a progress bar in this row */
    uint32_t bar_value, bar_max;
    int busy_row;                 /* 0 = none: moving dots and the time since busy_since (scr_tick) */
    uint64_t busy_since;
} ui_screen;

void scr_clear(ui_screen *s);

/* printf into one row; output is truncated to UI_COLS (UI_WIDE_COLS when there is Korean text in it, a
 * Korean letter counts 2) and control characters and broken UTF-8 are replaced by '?'.
 * Rows outside [0, UI_ROWS) are ignored. */
void scr_printf(ui_screen *s, int row, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 3, 4)))
#endif
    ;

void scr_style(ui_screen *s, int row, txt_style style);
void scr_bar(ui_screen *s, int row, uint64_t value, uint64_t max);

/* Write the running time into busy_row (called again and again while the engine works). */
void scr_tick(ui_screen *s, uint64_t now_ms);

/* One row for the ASCII-only OSScreen font: columns become spaces, the bar "[###...]", a selected row gets '>'. */
void scr_ascii(const ui_screen *s, int row, char *out, size_t outsz);

/* Copy src into out (size outsz, always NUL-terminated), replacing non-ASCII and control bytes by '?'. */
void txt_sanitize(char *out, size_t outsz, const char *src);

/* Shorten an mlc path for display: drops a leading "sys/title/" and the first "content/"
 * directory ("sys/title/0005001b/10042400/content/CafeStd.ttf" -> "0005001b/10042400/CafeStd.ttf");
 * if still longer than
 * maxlen, keeps the tail as "..." + tail. maxlen is clamped to outsz-1 and to >= 4. */
void txt_path(char *out, size_t outsz, const char *path, size_t maxlen);

/* Human readable byte count: "512 B", "12.3 KB", "4.0 MB", "1.25 GB". */
void txt_size(char *out, size_t outsz, uint64_t bytes);

/* A bar of width cells, e.g. "[#####.....]" for value/max (max 0 -> empty). */
void txt_bar(char *out, size_t outsz, uint64_t value, uint64_t max, int width);

#endif
