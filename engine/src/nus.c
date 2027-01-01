/* One original system file from Nintendo's update server (the Wii U CDN), for files that cannot be put back from
 * the SD card. The title version installed on the console is asked for, only the parts of the contents that
 * hold the file are read, and the result is handed out only when its SHA-1 is one of those the caller accepts.
 * The layouts read here:
 *   tmd:  title id at 0x18C, version at 0x1DC, content count at 0x1DE, 0x30-byte content records from 0xB04
 *   cetk: title key at 0x1BF, encrypted with the console's common key (IV = title id)
 *   content 0 is the file table (FST); a content is plain AES-CBC or hashed (0x10000 blocks, 0x400 of hashes) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kp_internal.h"

#define TMD_MAX ((size_t)1 << 20)
#define CETK_MAX ((size_t)1 << 16)
#define FST_MAX ((size_t)1 << 24)
#define HBLOCK 0x10000u
#define HDATA 0xFC00u
#define HGROUP 16u /* blocks asked for at a time */

struct kp_nus {
    kp_nus_io io;
    int have;          /* tid below is loaded */
    uint64_t tid;
    kp_buf tmd, fst;
    kp_aes aes;        /* title key */
    unsigned contents;
};

int kp_nus_new(const kp_nus_io *io, kp_nus **out)
{
    kp_nus *n;
    *out = NULL;
    if (!io || !io->get) return KP_E_ARG;
    n = (kp_nus *)calloc(1, sizeof *n);
    if (!n) return KP_E_NOMEM;
    n->io = *io;
    *out = n;
    return KP_OK;
}

static void forget(kp_nus *n)
{
    kp_buf_free(&n->tmd);
    kp_buf_free(&n->fst);
    n->have = 0;
}

void kp_nus_free(kp_nus *n)
{
    if (!n) return;
    forget(n);
    free(n);
}

static uint64_t rd64(const uint8_t *p) { return (uint64_t)kp_rd32be(p) << 32 | kp_rd32be(p + 4); }
static unsigned rd16(const uint8_t *p) { return (unsigned)p[0] << 8 | p[1]; }

static int get(kp_nus *n, uint64_t tid, const char *name, uint64_t off, size_t len, kp_buf *out, char *why, size_t why_size)
{
    char path[64];
    int rc;
    snprintf(path, sizeof path, "%08X%08X/%s", (unsigned)(tid >> 32), (unsigned)tid, name);
    kp_buf_init(out);
    {
        int tries = 0;
        do { /* a broken transfer is tried again */
            rc = n->io.get(n->io.ctx, path, off, len, out, why, why_size);
            if (rc != KP_OK) kp_buf_free(out);
        } while (rc == KP_E_IO && ++tries < 3);
    }
    return rc;
}

/* content record i of the TMD */
static const uint8_t *record(const kp_nus *n, unsigned i) { return n->tmd.data + 0xB04 + 0x30u * i; }

/* Read [off, off+len) of the decrypted data of content i. Appends nothing on error. */
static int read_content(kp_nus *n, unsigned i, uint64_t off, size_t len, kp_buf *out, char *why, size_t why_size)
{
    const uint8_t *rec = record(n, i);
    uint32_t id = kp_rd32be(rec);
    unsigned index = rd16(rec + 4), type = rd16(rec + 6);
    uint64_t size = rd64(rec + 8);
    char name[16];
    uint8_t iv[16] = {0};
    kp_buf raw;
    int rc;

    kp_buf_init(out);
    snprintf(name, sizeof name, "%08x", (unsigned)id);
    if (len == 0) return KP_OK;
    if ((rc = kp_buf_reserve(out, len)) != KP_OK) return rc;

    if (!(type & 2)) { /* plain: CBC from any 16-byte boundary, the block before it being the IV */
        uint64_t a = off & ~(uint64_t)15, end = (off + len + 15) & ~(uint64_t)15, from = a ? a - 16 : 0;
        size_t want = (size_t)(end - from), skip = (size_t)(a - from);
        if (end > ((size + 15) & ~(uint64_t)15)) goto range;
        if ((rc = get(n, n->tid, name, from, want, &raw, why, why_size)) != KP_OK) goto fail;
        if (raw.size != want) { kp_buf_free(&raw); goto range; }
        if (a) memcpy(iv, raw.data, 16);
        else { iv[0] = (uint8_t)(index >> 8); iv[1] = (uint8_t)index; }
        kp_aes_cbc_decrypt(&n->aes, iv, raw.data + skip, want - skip);
        rc = kp_buf_append(out, raw.data + skip + (size_t)(off - a), len);
        kp_buf_free(&raw);
        if (rc != KP_OK) goto fail;
        return KP_OK;
    }

    while (out->size < len) { /* hashed */
        uint64_t pos = off + out->size, block = pos / HDATA;
        size_t within = (size_t)(pos % HDATA), rest = len - out->size, k, blocks;
        uint64_t last = (off + len - 1) / HDATA;
        blocks = (size_t)(last - block + 1 < HGROUP ? last - block + 1 : HGROUP);
        if ((block + blocks) * HBLOCK > size) goto range;
        if ((rc = get(n, n->tid, name, block * HBLOCK, blocks * HBLOCK, &raw, why, why_size)) != KP_OK) goto fail;
        if (raw.size != blocks * HBLOCK) { kp_buf_free(&raw); goto range; }
        for (k = 0; k < blocks && rest; k++) {
            uint8_t *b = raw.data + k * HBLOCK;
            size_t take = HDATA - within < rest ? HDATA - within : rest;
            memset(iv, 0, 16);
            kp_aes_cbc_decrypt(&n->aes, iv, b, 0x400);
            memcpy(iv, b + 0x14 * (size_t)((block + k) % 16), 16);
            kp_aes_cbc_decrypt(&n->aes, iv, b + 0x400, HDATA);
            if ((rc = kp_buf_append(out, b + 0x400 + within, take)) != KP_OK) { kp_buf_free(&raw); goto fail; }
            rest -= take;
            within = 0;
        }
        kp_buf_free(&raw);
    }
    return KP_OK;
range:
    snprintf(why, why_size, "the server's content is shorter than expected");
    rc = KP_E_FORMAT;
fail:
    kp_buf_free(out);
    return rc;
}

static int load_title(kp_nus *n, uint64_t tid, char *why, size_t why_size)
{
    kp_buf cetk;
    uint8_t iv[16] = {0}, key[16];
    char name[24];
    kp_aes common;
    uint64_t fst_size;
    int version = -1, rc, i;

    if (n->have && n->tid == tid) return KP_OK;
    forget(n);
    if (n->io.title_version) version = n->io.title_version(n->io.ctx, tid);
    if (version == KP_NUS_NO_TITLE) {
        snprintf(why, why_size, "cannot tell the installed version of this title");
        return KP_E_ARG;
    }
    if (version >= 0) snprintf(name, sizeof name, "tmd.%d", version);
    else snprintf(name, sizeof name, "tmd");
    if ((rc = get(n, tid, name, 0, 0, &n->tmd, why, why_size)) != KP_OK) return rc;
    if (n->tmd.size < 0xB04 || n->tmd.size > TMD_MAX || rd64(n->tmd.data + 0x18C) != tid) goto bad_tmd;
    n->contents = rd16(n->tmd.data + 0x1DE);
    if (n->contents == 0 || 0xB04 + 0x30u * (size_t)n->contents > n->tmd.size) goto bad_tmd;

    if ((rc = get(n, tid, "cetk", 0, 0, &cetk, why, why_size)) != KP_OK) { forget(n); return rc; }
    if (cetk.size < 0x1BF + 16 || cetk.size > CETK_MAX) {
        kp_buf_free(&cetk);
        snprintf(why, why_size, "the server's ticket is not one");
        forget(n);
        return KP_E_FORMAT;
    }
    memcpy(key, cetk.data + 0x1BF, 16);
    kp_buf_free(&cetk);
    for (i = 0; i < 8; i++) iv[i] = (uint8_t)(tid >> (56 - 8 * i));
    kp_aes_init(&common, n->io.common_key);
    kp_aes_cbc_decrypt(&common, iv, key, 16);
    kp_aes_init(&n->aes, key);
    memset(&common, 0, sizeof common);
    memset(key, 0, sizeof key);

    n->tid = tid;
    fst_size = rd64(record(n, 0) + 8);
    if (fst_size < 0x30 || fst_size > FST_MAX) goto bad_tmd;
    if ((rc = read_content(n, 0, 0, (size_t)fst_size, &n->fst, why, why_size)) != KP_OK) { forget(n); return rc; }
    if (memcmp(n->fst.data, "FST\0", 4) != 0) {
        snprintf(why, why_size, "cannot decrypt the server's file table (wrong common key?)");
        forget(n);
        return KP_E_FORMAT;
    }
    n->have = 1;
    return KP_OK;
bad_tmd:
    snprintf(why, why_size, "the server's title description is not one");
    forget(n);
    return KP_E_FORMAT;
}

/* find `path` ("content/x/y") in the FST: content number, offset and size */
static int find_file(const kp_nus *n, const char *path, unsigned *content, uint64_t *off, uint64_t *size)
{
    const uint8_t *f = n->fst.data, *e;
    size_t len = n->fst.size, entries, names, total, i, end;
    uint32_t factor = kp_rd32be(f + 4), clusters = kp_rd32be(f + 8);
    const char *seg = path;

    if (clusters > (len - 0x20) / 0x20) return -1;
    entries = 0x20 + (size_t)clusters * 0x20;
    if (entries + 16 > len) return -1;
    total = kp_rd32be(f + entries + 8);
    if (total == 0 || total > (len - entries) / 16) return -1;
    names = entries + total * 16;
    i = 1;
    end = total;
    while (i < end) {
        uint32_t tn, ofs, sz, name_off;
        size_t seg_len = strcspn(seg, "/");
        const char *name;
        int dir;
        e = f + entries + i * 16;
        tn = kp_rd32be(e); ofs = kp_rd32be(e + 4); sz = kp_rd32be(e + 8);
        name_off = tn & 0xFFFFFFu;
        dir = (tn >> 24) & 1;
        if (dir && (sz <= i || sz > end)) return -1;
        if (names + name_off >= len) return -1;
        name = (const char *)f + names + name_off;
        if (!memchr(name, '\0', len - names - name_off)) return -1;
        if (strlen(name) == seg_len && !memcmp(name, seg, seg_len)) {
            if (dir && seg[seg_len] == '/') { end = sz; seg += seg_len + 1; i++; continue; }
            if (!dir && !seg[seg_len]) {
                if ((tn >> 24) & 0x80) return -1; /* not part of this package */
                *content = rd16(e + 14);
                *off = (rd16(e + 12) & 4) ? ofs : (uint64_t)ofs * factor;
                *size = sz;
                return *content < n->contents ? 0 : -1;
            }
        }
        i = dir ? sz : i + 1;
    }
    return -1;
}

static int hex8(const char *s, uint32_t *out)
{
    uint32_t v = 0;
    int i;
    for (i = 0; i < 8; i++) {
        char c = s[i];
        if (c >= '0' && c <= '9') v = v << 4 | (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') v = v << 4 | (uint32_t)(c - 'a' + 10);
        else return -1;
    }
    *out = v;
    return 0;
}

int kp_nus_fetch(void *nus, const char *rel, const uint8_t (*accept)[20], size_t count, kp_buf *out, char *why, size_t why_size)
{
    kp_nus *n = (kp_nus *)nus;
    uint32_t hi, lo;
    unsigned content;
    uint64_t off, size;
    uint8_t sha[20];
    size_t i;
    int rc;

    kp_buf_init(out);
    if (why_size) why[0] = '\0';
    /* only system titles are on the server: sys/title/<hi>/<lo>/<path> */
    if (!n || !kp_mlc_path_is_safe(rel) || strncmp(rel, "sys/title/", 10) != 0 || hex8(rel + 10, &hi) || hex8(rel + 19, &lo)) {
        snprintf(why, why_size, "not a system file");
        return KP_E_ARG;
    }
    if ((rc = load_title(n, (uint64_t)hi << 32 | lo, why, why_size)) != KP_OK) return rc;
    if (find_file(n, rel + 28, &content, &off, &size) != 0) {
        snprintf(why, why_size, "the server's title has no such file");
        return KP_E_FORMAT;
    }
    if (size > KP_MAX_SIZE) { snprintf(why, why_size, "file too big"); return KP_E_RANGE; }
    if ((rc = read_content(n, content, off, (size_t)size, out, why, why_size)) != KP_OK) return rc;
    kp_sha1(out->data, out->size, sha);
    for (i = 0; i < count; i++)
        if (!memcmp(sha, accept[i], 20)) return KP_OK;
    kp_buf_free(out);
    snprintf(why, why_size, "the server's file is not an original this package knows");
    return KP_E_HASH;
}
