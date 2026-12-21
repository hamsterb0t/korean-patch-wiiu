#pragma once
// Application names from a text file, put into what the Wii U Menu reads. One line per application:
//   0005001010040000 = long name | short name          (UTF-8; "|" and the short name are optional, "\n" is a line break)
// Two places hold the names: the ACPMetaXml structure (from the installed meta.xml) and the records of the menu's own
// BaristaIconDataBase.dat, which keeps the first name it saw until the application's version changes. The Daily Log reads the
// same file and asks Nintendo's icon server (nn_idbe, same record layout) for the rest.
#include <cstdint>
#include <cstring>

struct AppName { uint64_t id; char longname[128], shortname[64]; };
struct AppNames { AppName e[256]; int n; };

static constexpr uint32_t META_SIZE = 0x3440, META_LONG_JA = 0x38C, META_SHORT_JA = 0x1B8C;      // ACPMetaXml: 512 and 256 bytes, UTF-8
static constexpr uint32_t ICON_REC_SIZE = 0x12060, ICON_REC_SHORT_JA = 0x30, ICON_REC_LONG_JA = 0xB0;   // 64 and 128 UTF-16 units

static inline uint64_t nm_be64(const uint8_t *p) { uint64_t v = 0; for (int i = 0; i < 8; i++) v = v << 8 | p[i]; return v; }

// one character; 0 = end of text or not valid UTF-8 (names never need more than the basic plane)
static inline uint32_t nm_utf8(const char *&s) {
    const uint8_t *p = (const uint8_t *)s;
    if (!p[0]) return 0;
    if (p[0] < 0x80) { s += 1; return p[0]; }
    if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { s += 2; return (p[0] & 0x1Fu) << 6 | (p[1] & 0x3Fu); }
    if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        s += 3; return (p[0] & 0x0Fu) << 12 | (p[1] & 0x3Fu) << 6 | (p[2] & 0x3Fu);
    }
    return 0;
}
static inline bool nm_valid(const char *s) { if (!*s) return false; while (*s) if (!nm_utf8(s)) return false; return true; }

static inline bool nm_copy(char *out, size_t cap, const char *b, const char *e) {        // trimmed, "\n" -> line break
    while (b < e && (*b == ' ' || *b == '\t')) b++;
    while (e > b && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) e--;
    size_t n = 0;
    for (; b < e; b++) {
        char c = *b;
        if (c == '\\' && b + 1 < e && b[1] == 'n') { c = '\n'; b++; }
        if (n + 1 >= cap) return false;
        out[n++] = c;
    }
    out[n] = 0;
    return nm_valid(out);
}

static inline int names_parse(AppNames &t, const char *s, size_t size) {       // -> number of names; bad lines are skipped
    const char *end = s + size;
    t.n = 0;
    if (size >= 3 && !memcmp(s, "\xEF\xBB\xBF", 3)) s += 3;
    while (s < end && t.n < (int)(sizeof t.e / sizeof *t.e)) {
        const char *eol = (const char *)memchr(s, '\n', end - s);
        if (!eol) eol = end;
        AppName &a = t.e[t.n];
        a.id = 0;
        const char *p = s;
        int d = 0;
        for (; p < eol; p++, d++) {
            const char c = *p;
            const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (v < 0) break;
            a.id = a.id << 4 | v;
        }
        while (p < eol && *p == ' ') p++;
        if (d == 16 && p < eol && *p == '=') {
            p++;
            const char *bar = (const char *)memchr(p, '|', eol - p);
            if (nm_copy(a.longname, sizeof a.longname, p, bar ? bar : eol)
                && nm_copy(a.shortname, sizeof a.shortname, bar ? bar + 1 : p, eol)) t.n++;
        }
        s = eol + 1;
    }
    return t.n;
}

static inline const AppName *names_find(const AppNames &t, uint64_t id) {
    if (id) for (int i = 0; i < t.n; i++) if (t.e[i].id == id) return &t.e[i];
    // System applications: the last three digits are the region (Internet Browser 1001200A Japan, 1001210A USA). The Daily Log
    // knows the HOME Menu ones by a number without it (10012000).
    const uint32_t hi = (uint32_t)(id >> 32);
    if (hi == 0x00050010u || hi == 0x00050030u) for (int i = 0; i < t.n; i++) if (t.e[i].id >> 12 == id >> 12) return &t.e[i];
    return nullptr;
}

static inline void nm_put16(uint8_t *out, uint32_t units, const char *s) {     // UTF-16 big endian, rest of the field cleared
    memset(out, 0, units * 2);
    for (uint32_t i = 0; i + 1 < units; i++) {
        const uint32_t c = nm_utf8(s);
        if (!c) break;
        out[2 * i] = c >> 8; out[2 * i + 1] = (uint8_t)c;
    }
}

static inline bool names_meta(const AppNames &t, uint8_t *meta) {              // ACPMetaXml
    const AppName *a = names_find(t, nm_be64(meta));
    if (!a) return false;
    memset(meta + META_LONG_JA, 0, 512);  strcpy((char *)meta + META_LONG_JA, a->longname);
    memset(meta + META_SHORT_JA, 0, 256); strcpy((char *)meta + META_SHORT_JA, a->shortname);
    return true;
}

static inline bool names_icon_record(const AppNames &t, uint8_t *rec) {        // one whole record of BaristaIconDataBase.dat
    const AppName *a = names_find(t, nm_be64(rec));
    if (!a || !(rec[ICON_REC_SHORT_JA] | rec[ICON_REC_SHORT_JA + 1])) return false;      // (a record without a name stays so)
    nm_put16(rec + ICON_REC_SHORT_JA, 64, a->shortname);
    nm_put16(rec + ICON_REC_LONG_JA, 128, a->longname);
    return true;
}

// Names that are not in the list, kept to be written to names_found.txt (ready to be translated and copied into names.txt).
struct FoundNames { struct { uint64_t id; char name[128]; } e[256]; int n; };

static inline bool nm_seen(const FoundNames &f, uint64_t id) { for (int i = 0; i < f.n; i++) if (f.e[i].id == id) return true; return false; }

static inline bool names_found(FoundNames &f, const AppNames &t, const uint8_t *rec) {      // an icon record
    const uint64_t id = nm_be64(rec);
    if ((id >> 32) < 0x00050000u || (id >> 32) > 0x0005FFFFu || names_find(t, id) || nm_seen(f, id)
        || f.n >= (int)(sizeof f.e / sizeof *f.e)) return false;
    const uint8_t *s = rec + ICON_REC_LONG_JA;
    char *o = f.e[f.n].name;
    size_t n = 0;
    for (int i = 0; i < 128 && n + 4 < sizeof f.e[0].name; i++) {
        const uint32_t c = s[2 * i] << 8 | s[2 * i + 1];
        if (!c) break;
        if (c == '\n') { o[n++] = '\\'; o[n++] = 'n'; }
        else if (c < 0x20) continue;
        else if (c < 0x80) o[n++] = (char)c;
        else if (c < 0x800) { o[n++] = (char)(0xC0 | c >> 6); o[n++] = (char)(0x80 | (c & 63)); }
        else { o[n++] = (char)(0xE0 | c >> 12); o[n++] = (char)(0x80 | (c >> 6 & 63)); o[n++] = (char)(0x80 | (c & 63)); }
    }
    if (!n) return false;
    o[n] = 0; f.e[f.n].id = id; f.n++;
    return true;
}
