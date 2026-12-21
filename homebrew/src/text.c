#include "text.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char printable(unsigned char c)
{
    return (c >= 0x20 && c < 0x7f) ? (char)c : '?';
}

/* length of the UTF-8 character at p, 0 if it is broken or a control character */
static size_t utf8_len(const unsigned char *p)
{
    size_t n = p[0] < 0x80 ? 1 : p[0] >= 0xc2 && p[0] < 0xe0 ? 2 : (p[0] & 0xf0) == 0xe0 ? 3 : p[0] >= 0xf0 && p[0] < 0xf5 ? 4 : 0, i;
    if (n == 1 && (p[0] < 0x20 || p[0] == 0x7f))
        return 0;
    for (i = 1; i < n; i++)
        if ((p[i] & 0xc0) != 0x80)
            return 0;
    return n;
}

static void put_utf8(char *out, size_t outsz, const char *src)
{
    const unsigned char *p = (const unsigned char *)src;
    size_t i = 0, cols = 0, n, max = UI_COLS;
    for (n = 0; p[n]; n++)
        if (p[n] >= 0x80 && utf8_len(p + n) > 1) { max = UI_WIDE_COLS; break; }
    while (*p) {
        n = *p == '\t' ? 1 : utf8_len(p);
        cols += n > 1 ? 2 : 1;
        if (cols > max || i + (n ? n : 1) + 1 > outsz)
            break;
        if (n == 0) { out[i++] = '?'; p++; continue; }
        memcpy(out + i, p, n);
        i += n;
        p += n;
    }
    out[i] = '\0';
}

void scr_clear(ui_screen *s)
{
    memset(s, 0, sizeof(*s));
}

void scr_printf(ui_screen *s, int row, const char *fmt, ...)
{
    char tmp[UI_LINE + 64];
    va_list ap;
    if (!s || row < 0 || row >= UI_ROWS || !fmt)
        return;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof(tmp), fmt, ap); /* truncates safely; tmp is always terminated */
    va_end(ap);
    put_utf8(s->line[row], sizeof(s->line[row]), tmp);
}

void scr_style(ui_screen *s, int row, txt_style style)
{
    if (row >= 0 && row < UI_ROWS)
        s->style[row] = (unsigned char)style;
}

void scr_bar(ui_screen *s, int row, uint64_t value, uint64_t max)
{
    if (row <= 0 || row >= UI_ROWS)
        return;
    s->bar_row = row;
    s->bar_max = 1000;
    s->bar_value = max == 0 ? 0 : value >= max ? 1000 : (uint32_t)(value * 1000 / max);
}

void scr_tick(ui_screen *s, uint64_t now_ms)
{
    unsigned sec;
    if (s->busy_row <= 0 || s->busy_row >= UI_ROWS)
        return;
    sec = now_ms > s->busy_since ? (unsigned)((now_ms - s->busy_since) / 1000) : 0;
    scr_printf(s, s->busy_row, s->lang == UI_LANG_KO ? "작업 중  %u:%02u" : "Working  %u:%02u", sec / 60, sec % 60);
}

void scr_ascii(const ui_screen *s, int row, char *out, size_t outsz)
{
    size_t n = 0;
    const char *p;
    if (outsz == 0)
        return;
    out[0] = '\0';
    if (row < 0 || row >= UI_ROWS)
        return;
    if (row == s->bar_row && row > 0) {
        txt_bar(out, outsz, s->bar_value, s->bar_max, UI_COLS - 4);
        return;
    }
    if (strchr(s->line[row], '\t')) {
        out[n++] = s->style[row] == TS_SELECTED ? '>' : ' ';
        if (n < outsz) out[n++] = ' ';
    }
    for (p = s->line[row]; *p && n + 1 < outsz && n < UI_COLS; p++) {
        if (*p != '\t') { out[n++] = printable((unsigned char)*p); continue; }
        do out[n++] = ' '; while (n < 12 && n + 1 < outsz);
    }
    out[n < outsz ? n : outsz - 1] = '\0';
}

void txt_sanitize(char *out, size_t outsz, const char *src)
{
    size_t i = 0;
    if (!out || outsz == 0)
        return;
    if (src) {
        for (; src[i] && i + 1 < outsz; i++)
            out[i] = printable((unsigned char)src[i]);
    }
    out[i] = '\0';
}

void txt_path(char *out, size_t outsz, const char *path, size_t maxlen)
{
    static const char prefix[] = "sys/title/";
    char tmp[256];
    const char *content;
    size_t len;

    if (!out || outsz == 0)
        return;
    if (!path)
        path = "";
    if (strncmp(path, prefix, sizeof(prefix) - 1) == 0)
        path += sizeof(prefix) - 1;
    /* "<hi>/<lo>/content/rest" -> "<hi>/<lo>/rest": every system title file sits in content/ */
    content = strstr(path, "/content/");
    if (content && strlen(path) < sizeof(tmp)) {
        size_t head = (size_t)(content - path) + 1; /* keep the '/' */
        memcpy(tmp, path, head);
        strcpy(tmp + head, content + 9); /* fits: the result is 8 bytes shorter than path */
        path = tmp;
    }
    if (maxlen > outsz - 1)
        maxlen = outsz - 1;
    if (maxlen < 4) {
        /* too narrow for "..." + tail: plain truncation */
        txt_sanitize(out, maxlen + 1, path);
        return;
    }
    len = strlen(path);
    if (len <= maxlen) {
        txt_sanitize(out, outsz, path);
        return;
    }
    memcpy(out, "...", 3);
    txt_sanitize(out + 3, outsz - 3, path + (len - (maxlen - 3)));
}

void txt_size(char *out, size_t outsz, uint64_t bytes)
{
    static const char *const unit[] = {"KB", "MB", "GB", "TB"};
    double v;
    int u = -1;
    if (!out || outsz == 0)
        return;
    if (bytes < 1024) {
        snprintf(out, outsz, "%u B", (unsigned)bytes);
        return;
    }
    v = (double)bytes;
    while (v >= 1024.0 && u < 3) {
        v /= 1024.0;
        u++;
    }
    snprintf(out, outsz, v < 10.0 && u >= 2 ? "%.2f %s" : "%.1f %s", v, unit[u]);
}

void txt_bar(char *out, size_t outsz, uint64_t value, uint64_t max, int width)
{
    int fill, i;
    if (!out || outsz == 0)
        return;
    if (width < 1)
        width = 1;
    if ((size_t)width + 3 > outsz)
        width = (int)outsz - 3;
    if (width < 1) {
        out[0] = '\0';
        return;
    }
    if (max == 0 || value == 0)
        fill = 0;
    else if (value >= max)
        fill = width;
    else
        fill = (int)((value * (uint64_t)width) / max);
    out[0] = '[';
    for (i = 0; i < width; i++)
        out[1 + i] = i < fill ? '#' : '.';
    out[1 + width] = ']';
    out[2 + width] = '\0';
}
