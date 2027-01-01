#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netdb.h>
#include <unistd.h>
#include "kp_http.h"
#include "../src/kp_internal.h"

#define TIMEOUT_S 30
#define HEAD_MAX 8192
#define WHOLE_MAX ((size_t)1 << 21) /* tmd and cetk: a file asked for without a length */

static int split(const char *url, char *host, size_t hs, char *port, size_t ps, const char **path)
{
    const char *p, *slash, *colon;
    if (strncmp(url, "http://", 7) != 0) return -1;
    p = url + 7;
    slash = strchr(p, '/');
    if (!slash) slash = p + strlen(p);
    colon = (const char *)memchr(p, ':', (size_t)(slash - p));
    if (snprintf(host, hs, "%.*s", (int)((colon ? colon : slash) - p), p) >= (int)hs || !*host) return -1;
    if (snprintf(port, ps, "%.*s", colon ? (int)(slash - colon - 1) : 2, colon ? colon + 1 : "80") >= (int)ps) return -1;
    *path = slash;
    return 0;
}

/* wait until the socket can be read; 0 = ok */
static int wait_for(int fd)
{
    fd_set set;
    struct timeval tv;
    FD_ZERO(&set);
    FD_SET(fd, &set);
    tv.tv_sec = TIMEOUT_S;
    tv.tv_usec = 0;
    return select(fd + 1, &set, NULL, NULL, &tv) > 0 ? 0 : -1;
}

static int dial(const char *host, const char *port)
{
    struct addrinfo hints, *res = NULL, *a;
    int fd = -1;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &res) != 0) return -1;
    for (a = res; a; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0) continue;
        if (connect(fd, a->ai_addr, a->ai_addrlen) == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

/* value of header `name` in the (NUL-terminated) head, or NULL */
static const char *header(const char *head, const char *name)
{
    size_t n = strlen(name);
    const char *p;
    for (p = strstr(head, "\r\n"); p; p = strstr(p, "\r\n")) {
        p += 2;
        if (!strncasecmp(p, name, n) && p[n] == ':') {
            p += n + 1;
            while (*p == ' ') p++;
            return p;
        }
    }
    return NULL;
}

int kp_http_get(void *ctx, const char *path, uint64_t off, size_t len, kp_buf *out, char *why, size_t why_size)
{
    const kp_http *h = (const kp_http *)ctx;
    char host[128], port[8], phost[128], pport[8], req[640], head[HEAD_MAX + 1], range[96] = "";
    const char *base_path, *ignored, *v;
    uint8_t *chunk = NULL;
    uint64_t clen = 0, skip = 0, body = 0;
    size_t got = 0, want, limit, sent, rl;
    char *end = NULL;
    int fd = -1, status = 0, have_len = 0, rc = KP_E_IO;

    kp_buf_init(out);
    if (split(h->base, host, sizeof host, port, sizeof port, &base_path) != 0 ||
        (h->proxy && split(h->proxy, phost, sizeof phost, pport, sizeof pport, &ignored) != 0)) {
        snprintf(why, why_size, "bad server address");
        return KP_E_ARG;
    }
    if (len) snprintf(range, sizeof range, "Range: bytes=%llu-%llu\r\n", (unsigned long long)off, (unsigned long long)(off + len - 1));
    rl = (size_t)snprintf(req, sizeof req, "GET %s%s%s%s%s/%s HTTP/1.0\r\nHost: %s\r\n%sUser-Agent: kopatch\r\nConnection: close\r\n\r\n",
                          h->proxy ? "http://" : "", h->proxy ? host : "", h->proxy ? ":" : "", h->proxy ? port : "",
                          base_path, path, host, range);
    if (rl >= sizeof req) { snprintf(why, why_size, "address too long"); return KP_E_ARG; }

    fd = h->proxy ? dial(phost, pport) : dial(host, port);
    if (fd < 0) { snprintf(why, why_size, "cannot reach the server"); return KP_E_IO; }
    for (sent = 0; sent < rl;) {
        ssize_t w = send(fd, req + sent, rl - sent, 0);
        if (w <= 0) goto broke;
        sent += (size_t)w;
    }
    /* head */
    while (!end) {
        ssize_t r;
        if (got == HEAD_MAX || wait_for(fd) != 0 || (r = recv(fd, head + got, HEAD_MAX - got, 0)) <= 0) goto broke;
        got += (size_t)r;
        head[got] = '\0';
        end = strstr(head, "\r\n\r\n");
    }
    end += 4;
    if (sscanf(head, "HTTP/%*s %d", &status) != 1) goto broke;
    if (status != 200 && status != 206) {
        snprintf(why, why_size, "the server answered %d", status);
        rc = KP_E_FORMAT;
        goto done;
    }
    if ((v = header(head, "Content-Length")) != NULL) { clen = strtoull(v, NULL, 10); have_len = 1; }
    if (status == 206) {
        v = header(head, "Content-Range");
        if (!v || strncmp(v, "bytes ", 6) != 0 || strtoull(v + 6, NULL, 10) != off) {
            snprintf(why, why_size, "the server sent another part of the file");
            rc = KP_E_FORMAT;
            goto done;
        }
    } else if (len) {
        skip = off; /* the server ignored Range: take the part out of the whole */
    }
    limit = len ? len : WHOLE_MAX;
    chunk = (uint8_t *)malloc(1 << 16);
    if (!chunk) { rc = KP_E_NOMEM; snprintf(why, why_size, "out of memory"); goto done; }
    {
        const uint8_t *p = (const uint8_t *)end;
        size_t n = got - (size_t)(end - head);
        for (;;) {
            ssize_t r;
            body += n;
            if (skip) {
                size_t d = skip < n ? (size_t)skip : n;
                skip -= d; p += d; n -= d;
            }
            want = limit - out->size < n ? limit - out->size : n;
            if (want && (rc = kp_buf_append(out, p, want)) != KP_OK) { snprintf(why, why_size, "out of memory"); goto done; }
            if (len && out->size == len) break;
            if (!len && n > want) { snprintf(why, why_size, "file too big"); rc = KP_E_FORMAT; goto done; }
            if (have_len && body >= clen) break;
            if (wait_for(fd) != 0 || (r = recv(fd, chunk, 1 << 16, 0)) < 0) goto broke;
            if (r == 0) break;
            p = chunk;
            n = (size_t)r;
        }
    }
    if ((len && out->size != len) || (!len && have_len && body != clen)) goto broke;
    rc = KP_OK;
    goto done;
broke:
    snprintf(why, why_size, "the connection to the server broke");
    rc = KP_E_IO;
done:
    free(chunk);
    close(fd);
    if (rc != KP_OK) kp_buf_free(out);
    return rc;
}
