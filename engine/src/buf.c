/* Growable byte buffers and error strings. */
#include <stdlib.h>
#include <string.h>
#include "kp_internal.h"

void kp_buf_init(kp_buf *b) { b->data = NULL; b->size = 0; b->cap = 0; }

void kp_buf_free(kp_buf *b)
{
    if (!b) return;
    free(b->data);
    kp_buf_init(b);
}

int kp_buf_reserve(kp_buf *b, size_t need)
{
    size_t cap;
    uint8_t *p;
    if (need <= b->cap) return KP_OK;
    if (need > KP_MAX_SIZE + 64) return KP_E_RANGE;
    cap = b->cap ? b->cap : 256;
    while (cap < need) cap = cap > KP_MAX_SIZE / 2 ? need : cap * 2;
    p = (uint8_t *)realloc(b->data, cap);
    if (!p) return KP_E_NOMEM;
    b->data = p; b->cap = cap;
    return KP_OK;
}

int kp_buf_append(kp_buf *b, const void *data, size_t len)
{
    int rc;
    if (len > KP_MAX_SIZE || b->size > KP_MAX_SIZE + 64 - len) return KP_E_RANGE;
    if ((rc = kp_buf_reserve(b, b->size + len)) != KP_OK) return rc;
    if (len) memcpy(b->data + b->size, data, len);
    b->size += len;
    return KP_OK;
}

int kp_buf_append_byte(kp_buf *b, uint8_t v) { return kp_buf_append(b, &v, 1); }

const char *kp_strerror(int code)
{
    switch (code) {
    case KP_OK: return "ok";
    case KP_E_IO: return "i/o error";
    case KP_E_FORMAT: return "bad format";
    case KP_E_NOMEM: return "out of memory";
    case KP_E_HASH: return "hash mismatch";
    case KP_E_RANGE: return "out of range";
    case KP_E_ARG: return "bad argument";
    case KP_E_NOTREADY: return "not ready; nothing was installed";
    case KP_E_FONT: return "system font not installed; the rest was left alone";
    default: return "unknown error";
    }
}
