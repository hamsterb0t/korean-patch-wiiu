/* Internal helpers shared by the engine sources. Not part of the public API. */
#ifndef KP_INTERNAL_H
#define KP_INTERNAL_H

#include "kopatch.h"

/* Upper bound for any single in-memory file (wrapped or unpacked). Wii U system files are a few MB;
 * the cap keeps a corrupt size field from asking for gigabytes. Fits a 32-bit size_t. */
#define KP_MAX_SIZE ((size_t)0x20000000u) /* 512 MiB */

/* AES-128-CBC decryption (aes.c), in place; len is a multiple of 16 */
typedef struct { uint8_t rk[176], sbox[256], inv[256], m9[256], m11[256], m13[256], m14[256]; } kp_aes;
void kp_aes_init(kp_aes *c, const uint8_t key[16]);
void kp_aes_cbc_decrypt(const kp_aes *c, const uint8_t iv[16], uint8_t *data, size_t len);

/* byte-wise big-endian access (works on both little- and big-endian hosts) */
static inline uint32_t kp_rd32be(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static inline void kp_wr32be(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

/* buffers: kp_buf_init zeroes; reserve grows capacity to at least `need` bytes */
void kp_buf_init(kp_buf *b);
int kp_buf_reserve(kp_buf *b, size_t need);
int kp_buf_append(kp_buf *b, const void *data, size_t len);
int kp_buf_append_byte(kp_buf *b, uint8_t v);

/* files (io.c). Paths are plain strings, devoptab prefixes such as "storage_mlc:" pass through. */
int kp_path_exists(const char *path);           /* 1 regular file, 2 directory, 0 absent/other */
int kp_read_file(const char *path, kp_buf *out); /* KP_E_IO if missing/unreadable, KP_E_RANGE if too big */
int kp_write_file(const char *path, const uint8_t *data, size_t len); /* create/truncate, flush, close */
int kp_sha1_file(const char *path, uint8_t out[20], uint64_t *size);   /* streaming */
int kp_mkdirs_for(const char *file_path);       /* create every missing parent folder of file_path */
int kp_copy_mode(const char *from, const char *to); /* give `to` the permission bits of `from` */
int kp_rename(const char *from, const char *to);
int kp_remove(const char *path);
/* malloc'd "root/rel" with trailing '/' of root dropped, or root+rel+suffix when suffix != NULL */
char *kp_path_join(const char *root, const char *rel, const char *suffix);
char *kp_strdup(const char *s);
char *kp_strcat3(const char *a, const char *b, const char *c);

/* relative package/mlc path check: no "..", ".", empty segment, leading '/', '\\', ':' or control chars */
int kp_path_is_safe(const char *rel);
/* kp_path_is_safe and sys|usr/title/<8 lowercase hex>/<8 lowercase hex>/<rest> (manifest file/ref paths) */
int kp_mlc_path_is_safe(const char *rel);

/* 1 when the backup root is the mlc root or lies inside it (install.c; refused by every entry point) */
int kp_roots_overlap(const char *mlc, const char *bak);

int kp_hex_digest(const char *hex, uint8_t out[20]); /* 40 hex chars -> 0, else -1 */

#endif
