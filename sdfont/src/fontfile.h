#pragma once
// Is this buffer a complete TrueType font? (A damaged file must never reach the Wii U Menu.)
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
static inline uint32_t ff_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static inline bool font_file_ok(const uint8_t *f, uint32_t size) {
    if (size < 12 || ff_be32(f) != 0x00010000u) return false;
    const uint32_t n = (uint32_t)f[4] << 8 | f[5];
    if (!n || n > 64 || size < 12 + 16 * n) return false;
    int need = 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *t = f + 12 + 16 * i;
        const uint32_t sum = ff_be32(t + 4), off = ff_be32(t + 8), len = ff_be32(t + 12);
        if ((off & 3) || off > size || len > size - off) return false;
        for (const char *tag : {"cmap", "glyf", "loca", "head", "hhea", "hmtx", "maxp"}) need += !memcmp(t, tag, 4);
        uint32_t s = 0, k = 0;
        for (; k + 4 <= len; k += 4) s += ff_be32(f + off + k);
        if (k < len) { uint8_t last[4] = {0, 0, 0, 0}; memcpy(last, f + off + k, len - k); s += ff_be32(last); }
        if (memcmp(t, "head", 4) && s != sum) return false;          // (head carries its own correction value)
    }
    return need == 7;
}
