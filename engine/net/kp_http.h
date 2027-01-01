/* A very small HTTP/1.0 GET over BSD sockets, for kp_nus_io.get (PC command line and the Wii U homebrew).
 * Plain HTTP is enough: what is downloaded is only used when its SHA-1 is a known original's. */
#ifndef KP_HTTP_H
#define KP_HTTP_H

#include "kopatch.h"

typedef struct {
    const char *base;  /* "http://host[:port]/path" */
    const char *proxy; /* "http://host[:port]" or NULL */
} kp_http;

/* kp_nus_io.get with ctx = kp_http*: `len` bytes at `off` of base/path, the whole file when len is 0.
 * KP_E_IO: the server cannot be reached or the transfer broke; KP_E_FORMAT: it answered, but not with the file. */
int kp_http_get(void *ctx, const char *path, uint64_t off, size_t len, kp_buf *out, char *why, size_t why_size);

#endif
