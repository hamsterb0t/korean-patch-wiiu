#pragma once
// Draws text with the console's own TrueType fonts (OSGetSharedData) into a 32-bit picture: cmap 4 / 12, simple and
// composite glyphs, anti-aliased by exact area. Every read is bounds-checked. No SDK calls: also built by tests/host.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

struct Ttf {
    const uint8_t *d = nullptr;
    uint32_t size = 0, cmap = 0, glyf = 0, loca = 0, hmtx = 0;
    int cmapFormat = 0, nGlyphs = 0, nHm = 0, longLoca = 0;
    float em = 1000;

    uint32_t u8(uint32_t o) const { return o < size ? d[o] : 0; }
    uint32_t u16(uint32_t o) const { return u8(o) << 8 | u8(o + 1); }
    int s16(uint32_t o) const { return (int16_t)u16(o); }
    uint32_t u32(uint32_t o) const { return u16(o) << 16 | u16(o + 2); }
    uint32_t table(const char *tag) const {
        for (uint32_t i = 0, n = u16(4); i < n; i++)
            if (12 + i * 16 + 16 <= size && !memcmp(d + 12 + i * 16, tag, 4)) return u32(12 + i * 16 + 8);
        return 0;
    }
    bool open(const void *data, uint32_t bytes) {
        d = (const uint8_t *)data; size = bytes;
        uint32_t head = table("head"), hhea = table("hhea"), maxp = table("maxp"), cm = table("cmap");
        glyf = table("glyf"); loca = table("loca"); hmtx = table("hmtx");
        if (!d || !head || !hhea || !maxp || !cm || !glyf || !loca || !hmtx) { d = nullptr; return false; }
        em = (float)u16(head + 18); longLoca = u16(head + 50); nGlyphs = u16(maxp + 4); nHm = u16(hhea + 34);
        for (uint32_t i = 0, n = u16(cm + 2); i < n; i++) {
            uint32_t pid = u16(cm + 4 + i * 8), enc = u16(cm + 6 + i * 8), t = cm + u32(cm + 8 + i * 8);
            int f = (int)u16(t);
            if (!(pid == 0 || (pid == 3 && (enc == 1 || enc == 10))) || (f != 4 && f != 12) || f <= cmapFormat) continue;
            cmap = t; cmapFormat = f;
        }
        if (!cmapFormat || em < 16) d = nullptr;
        return d != nullptr;
    }
    int glyph(uint32_t c) const {
        if (!d) return 0;
        if (cmapFormat == 12) {
            uint32_t lo = 0, hi = u32(cmap + 12);
            while (lo < hi) {
                uint32_t m = (lo + hi) / 2, g = cmap + 16 + m * 12;
                if (c < u32(g)) hi = m; else if (c > u32(g + 4)) lo = m + 1; else return (int)(u32(g + 8) + c - u32(g));
            }
            return 0;
        }
        if (c > 0xffff) return 0;
        uint32_t n = u16(cmap + 6) / 2, ends = cmap + 14, starts = ends + n * 2 + 2, lo = 0, hi = n;
        while (lo < hi) { uint32_t m = (lo + hi) / 2; if (u16(ends + m * 2) < c) lo = m + 1; else hi = m; }
        if (lo >= n || u16(starts + lo * 2) > c) return 0;
        uint32_t delta = u16(starts + n * 2 + lo * 2), ro = starts + n * 4 + lo * 2, r = u16(ro);
        if (!r) return (int)((c + delta) & 0xffff);
        uint32_t g = u16(ro + r + (c - u16(starts + lo * 2)) * 2);
        return g ? (int)((g + delta) & 0xffff) : 0;
    }
    float advance(int g) const { return nHm ? (float)u16(hmtx + (uint32_t)(g < nHm ? g : nHm - 1) * 4) : em; }
};

struct Canvas {
    uint32_t *px = nullptr;    // 0xRRGGBBAA
    int w = 0, h = 0, pitch = 0;
    float k = 1;               // real pixels per layout unit: the same layout for the GamePad (854x480) and the TV
    std::vector<float> acc;    // coverage changes of one glyph

    static uint32_t mix(uint32_t a, uint32_t b, float t) {
        if (t <= 0) return a;
        if (t >= 1) return b;
        uint32_t r = 0xff;
        for (int s = 8; s < 32; s += 8) { float x = (float)(a >> s & 255), y = (float)(b >> s & 255); r |= (uint32_t)(x + (y - x) * t + 0.5f) << s; }
        return r;
    }
    // filled box with round corners, layout units
    void box(float x, float y, float bw, float bh, uint32_t col, float r = 0) {
        x *= k; y *= k; bw *= k; bh *= k; r *= k;
        if (r > bh / 2) r = bh / 2;
        if (r > bw / 2) r = bw / 2;
        int x0 = (int)floorf(x), y0 = (int)floorf(y), x1 = (int)ceilf(x + bw), y1 = (int)ceilf(y + bh);
        for (int j = y0 < 0 ? 0 : y0; j < y1 && j < h; j++)
            for (int i = x0 < 0 ? 0 : x0; i < x1 && i < w; i++) {
                float cx = i + 0.5f, cy = j + 0.5f;
                float dx = fabsf(cx - x - bw / 2) - (bw / 2 - r), dy = fabsf(cy - y - bh / 2) - (bh / 2 - r);
                float dist = (dx > 0 && dy > 0 ? sqrtf(dx * dx + dy * dy) : dx > dy ? dx : dy) - r;
                uint32_t &p = px[j * pitch + i];
                p = mix(p, col, 0.5f - dist);
            }
    }
};

class Text {
public:
    std::vector<const Ttf *> fonts;       // the first font that has the character draws it

    // one line, y = top of a line box as high as s; returns its width. max > 0: smaller letters when it would be wider
    float draw(Canvas *c, float x, float y, float s, uint32_t col, const char *str, float max = 0) {
        if (max > 0) { float wide = draw(nullptr, 0, 0, s, 0, str); if (wide > max) { y += s * (1 - max / wide) / 2; s *= max / wide; } }
        float at = x;
        while (*str) {
            uint32_t u = next(str);
            const Ttf *f = nullptr;
            int g = 0;
            for (const Ttf *t : fonts) if ((g = t->glyph(u)) != 0) { f = t; break; }
            if (!f) { at += s * 0.5f; missing++; continue; }
            float u2p = s * 0.75f / f->em;   // by the em square: ascent / descent differ wildly between the fonts
            if (c) glyph(*c, *f, g, at * c->k, (y + s * 0.8f) * c->k, u2p * c->k, col);
            at += f->advance(g) * u2p;
        }
        return at - x;
    }
    float width(float s, const char *str) { return draw(nullptr, 0, 0, s, 0, str); }
    void mid(Canvas *c, float x, float y, float s, uint32_t col, const char *str, float max = 0) {
        float wide = width(s, str);
        if (max > 0 && wide > max) wide = max;
        draw(c, x - wide / 2, y, s, col, str, max);
    }
    int missing = 0;                      // characters no font had (tests)

    static uint32_t next(const char *&p) {                // UTF-8
        uint32_t a = (uint8_t)*p++;
        int n = a >= 0xf0 ? 3 : a >= 0xe0 ? 2 : a >= 0xc0 ? 1 : 0;
        if (n) a &= 0x3f >> n;
        while (n-- && ((uint8_t)*p & 0xc0) == 0x80) a = a << 6 | ((uint8_t)*p++ & 0x3f);
        return a;
    }

private:
    struct Mat { float a, b, c, d, e, f; };
    struct Pt { float x, y; bool on; };
    std::vector<float> lines;             // x0 y0 x1 y1 ...
    void line(float x0, float y0, float x1, float y1) { lines.insert(lines.end(), {x0, y0, x1, y1}); }
    void curve(Pt a, Pt c, Pt b) {
        float far = fabsf(a.x - 2 * c.x + b.x) + fabsf(a.y - 2 * c.y + b.y);
        int n = 1 + (int)sqrtf(far);
        float px = a.x, py = a.y;
        for (int i = 1; i <= n; i++) {
            float t = (float)i / n, u = 1 - t, x = u * u * a.x + 2 * u * t * c.x + t * t * b.x, y = u * u * a.y + 2 * u * t * c.y + t * t * b.y;
            line(px, py, x, y); px = x; py = y;
        }
    }
    void outline(const Ttf &f, int g, const Mat &m, int depth) {
        if (g < 0 || g >= f.nGlyphs || depth > 4) return;
        uint32_t o = f.longLoca ? f.u32(f.loca + g * 4) : f.u16(f.loca + g * 2) * 2, e = f.longLoca ? f.u32(f.loca + g * 4 + 4) : f.u16(f.loca + g * 2 + 2) * 2;
        if (e <= o) return;
        uint32_t p = f.glyf + o;
        int nc = f.s16(p);
        p += 10;
        if (nc < 0) {
            for (uint32_t flags = 0x20; flags & 0x20;) {
                if (p + 4 > f.size) return;
                flags = f.u16(p); int sub = (int)f.u16(p + 2); p += 4;
                float dx, dy, a = 1, b = 0, c = 0, d = 1;
                if (flags & 1) { dx = (float)f.s16(p); dy = (float)f.s16(p + 2); p += 4; } else { dx = (int8_t)f.u8(p); dy = (int8_t)f.u8(p + 1); p += 2; }
                if (!(flags & 2)) dx = dy = 0;
                if (flags & 8) { a = d = f.s16(p) / 16384.0f; p += 2; }
                else if (flags & 0x40) { a = f.s16(p) / 16384.0f; d = f.s16(p + 2) / 16384.0f; p += 4; }
                else if (flags & 0x80) { a = f.s16(p) / 16384.0f; b = f.s16(p + 2) / 16384.0f; c = f.s16(p + 4) / 16384.0f; d = f.s16(p + 6) / 16384.0f; p += 8; }
                Mat n = {m.a * a + m.c * b, m.b * a + m.d * b, m.a * c + m.c * d, m.b * c + m.d * d, m.a * dx + m.c * dy + m.e, m.b * dx + m.d * dy + m.f};
                outline(f, sub, n, depth + 1);
            }
            return;
        }
        uint32_t ends = p;
        int np = nc ? (int)f.u16(ends + (nc - 1) * 2) + 1 : 0;
        p += nc * 2;
        p += 2 + f.u16(p);
        if (np <= 0 || np > 4096 || p >= f.size) return;
        std::vector<uint8_t> fl(np);
        for (int i = 0; i < np;) { uint8_t v = (uint8_t)f.u8(p++); int rep = v & 8 ? (int)f.u8(p++) : 0; do fl[i++] = v; while (rep-- && i < np); }
        std::vector<Pt> pt(np);
        for (int axis = 0; axis < 2; axis++) {
            int v = 0, sh = axis ? 4 : 2, same = axis ? 0x20 : 0x10;
            for (int i = 0; i < np; i++) {
                if (fl[i] & sh) { int b = (int)f.u8(p++); v += fl[i] & same ? b : -b; } else if (!(fl[i] & same)) { v += f.s16(p); p += 2; }
                (axis ? pt[i].y : pt[i].x) = (float)v;
            }
        }
        for (int i = 0; i < np; i++) { float x = pt[i].x, y = pt[i].y; pt[i] = {m.a * x + m.c * y + m.e, m.b * x + m.d * y + m.f, (fl[i] & 1) != 0}; }
        for (int c = 0, first = 0; c < nc; c++) {
            int last = (int)f.u16(ends + c * 2), n = last - first + 1;
            if (last >= np) return;
            if (n >= 2) {
                auto half = [](Pt a, Pt b) { return Pt{(a.x + b.x) / 2, (a.y + b.y) / 2, true}; };
                Pt start = pt[first].on ? pt[first] : pt[last].on ? pt[last] : half(pt[first], pt[last]), cur = start, ctl{};
                bool have = false;
                for (int i = 0; i < n; i++) {
                    Pt q = pt[first + i];
                    if (q.on) { if (have) curve(cur, ctl, q); else line(cur.x, cur.y, q.x, q.y); cur = q; have = false; }
                    else { if (have) { Pt h = half(ctl, q); curve(cur, ctl, h); cur = h; } ctl = q; have = true; }
                }
                if (have) curve(cur, ctl, start); else line(cur.x, cur.y, start.x, start.y);
            }
            first = last + 1;
        }
    }
    // signed area of every edge per pixel, summed along the row (the way font-rs does it)
    void glyph(Canvas &cv, const Ttf &f, int g, float x, float y, float s, uint32_t col) {
        lines.clear();
        outline(f, g, Mat{s, 0, 0, -s, x, y}, 0);
        if (lines.empty()) return;
        float lx = 1e9f, ly = 1e9f, hx = -1e9f, hy = -1e9f;
        for (size_t i = 0; i < lines.size(); i += 2) { lx = fminf(lx, lines[i]); hx = fmaxf(hx, lines[i]); ly = fminf(ly, lines[i + 1]); hy = fmaxf(hy, lines[i + 1]); }
        int x0 = (int)floorf(lx), y0 = (int)floorf(ly), w = (int)ceilf(hx) - x0 + 2, h = (int)ceilf(hy) - y0 + 1;
        if (w <= 0 || h <= 0 || w > 400 || h > 400) return;
        cv.acc.assign((size_t)w * h, 0);
        for (size_t i = 0; i < lines.size(); i += 4) edge(cv.acc.data(), w, h, lines[i] - x0, lines[i + 1] - y0, lines[i + 2] - x0, lines[i + 3] - y0);
        for (int j = 0; j < h; j++) {
            float a = 0;
            for (int i = 0; i < w; i++) {
                a += cv.acc[(size_t)j * w + i];
                int px = x0 + i, py = y0 + j;
                if (px < 0 || py < 0 || px >= cv.w || py >= cv.h) continue;
                uint32_t &p = cv.px[py * cv.pitch + px];
                p = Canvas::mix(p, col, fabsf(a) < 0.004f ? 0 : fabsf(a));
            }
        }
    }
    static void edge(float *acc, int w, int h, float x0, float y0, float x1, float y1) {
        if (y0 == y1) return;
        float dir = 1;
        if (y0 > y1) { float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dir = -1; }
        float dxdy = (x1 - x0) / (y1 - y0), x = x0;
        for (int j = (int)y0; j < h && j < y1; j++) {
            float dy = fminf((float)j + 1, y1) - fmaxf((float)j, y0), xn = x + dxdy * dy, d = dy * dir;
            float a = x < xn ? x : xn, b = x < xn ? xn : x;
            int ai = (int)a, bi = (int)ceilf(b);
            if (ai < 0) ai = 0;
            if (bi > w - 1) bi = w - 1;
            float *row = acc + (size_t)j * w;
            if (bi <= ai + 1) {
                float m = 0.5f * (x + xn) - ai;
                row[ai] += d - d * m;
                if (ai + 1 < w) row[ai + 1] += d * m;
            } else {
                float s = 1 / (b - a), af = a - ai, a0 = 0.5f * s * (1 - af) * (1 - af), bf = b - bi + 1, am = 0.5f * s * bf * bf;
                row[ai] += d * a0;
                if (bi == ai + 2) row[ai + 1] += d * (1 - a0 - am);
                else {
                    float a1 = s * (1.5f - af);
                    row[ai + 1] += d * (a1 - a0);
                    for (int i = ai + 2; i < bi - 1; i++) row[i] += d * s;
                    float a2 = a1 + (bi - ai - 3) * s;
                    row[bi - 1] += d * (1 - a2 - am);
                }
                row[bi] += d * am;
            }
            x = xn;
        }
    }
};
