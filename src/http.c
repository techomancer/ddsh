#include "compat.h"
#include "http.h"

#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>   /* strncasecmp */
#include <errno.h>
#include <signal.h>

#define RECV_CHUNK 4096

void http_init(http_conn_t *c)
{
    c->fd = -1;
    c->host[0] = '\0';
    c->port = 0;
    c->path_prefix[0] = '\0';
    str_init(&c->rbuf);
    c->rhead          = 0;
    c->keep_alive     = 0;
    c->chunked        = 0;
    c->content_length = -1;
    c->status         = 0;
}

void http_free(http_conn_t *c)
{
    http_disconnect(c);
    str_free(&c->rbuf);
}

int http_connect(http_conn_t *c, const char *host, int port)
{
    struct addrinfo hints;
    struct addrinfo *res = NULL;
    struct addrinfo *ai;
    char portstr[16];
    int fd = -1;
    int err;

    if (c->fd >= 0) {
        /* Stale socket from a previous interrupted request — close and reconnect */
        close(c->fd);
        c->fd = -1;
        c->rhead = 0;
        str_reset(&c->rbuf);
    }

    snprintf(portstr, sizeof(portstr), "%d", port);

    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    err = getaddrinfo(host, portstr, &hints, &res);
    if (err != 0)
        return -1;

    for (ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0)
            continue;
        if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0)
            break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);

    if (fd < 0)
        return -1;

    c->fd = fd;
    strncpy(c->host, host, sizeof(c->host) - 1);
    c->host[sizeof(c->host) - 1] = '\0';
    c->port = port;
    str_reset(&c->rbuf);
    c->rhead = 0;
    return 0;
}

void http_disconnect(http_conn_t *c)
{
    if (c->fd >= 0) {
        close(c->fd);
        c->fd = -1;
    }
    c->keep_alive = 0;
    c->chunked    = 0;
    c->status     = 0;
    str_reset(&c->rbuf);
    c->rhead = 0;
}

static int xwrite_all(int fd, const char *buf, int len)
{
    while (len > 0) {
        ssize_t n = write(fd, buf, len);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        buf += n;
        len -= (int)n;
    }
    return 0;
}

int http_post(http_conn_t *c, const char *path,
              const char *extra_headers,
              const char *body, int body_len)
{
    ddsh_str_t hdr;
    int ret;

    if (c->fd < 0) {
        if (http_connect(c, c->host, c->port) < 0)
            return -1;
    }

    str_init(&hdr);
    str_appendf(&hdr,
        "POST %s HTTP/1.1\r\n"
        "Host: %s:%d\r\n"
        "Content-Type: application/json; charset=utf-8\r\n"
        "Content-Length: %d\r\n"
        "Connection: keep-alive\r\n",
        path, c->host, c->port, body_len);

    if (extra_headers && *extra_headers)
        str_appendz(&hdr, extra_headers);

    str_appendz(&hdr, "\r\n");

    ret = xwrite_all(c->fd, str_cstr(&hdr), hdr.len);
    str_free(&hdr);

    if (ret < 0)
        return -1;

    if (body_len > 0)
        return xwrite_all(c->fd, body, body_len);

    return 0;
}

/* Fill rbuf with at least one new byte from the socket.
 * Returns number of new bytes read, 0 on EOF, -1 on error. */
static int http_fill(http_conn_t *c)
{
    char tmp[RECV_CHUNK];
    ssize_t n;

    /* Compact rbuf: discard consumed bytes */
    if (c->rhead > 0 && c->rbuf.len > 0) {
        int remaining = c->rbuf.len - c->rhead;
        if (remaining > 0)
            memmove(c->rbuf.buf, c->rbuf.buf + c->rhead, remaining);
        c->rbuf.len   = remaining > 0 ? remaining : 0;
        if (c->rbuf.buf && c->rbuf.len == 0)
            c->rbuf.buf[0] = '\0';
        c->rhead = 0;
    }

    n = read(c->fd, tmp, sizeof(tmp));
    if (n < 0) {
        if (errno == EINTR) {
            /* Signal received (e.g. SIGINT) — treat as abort, caller cleans up */
            return -1;
        }
        return -1;
    }
    if (n == 0)
        return 0;

    if (str_append(&c->rbuf, tmp, (int)n) < 0)
        return -1;

    return (int)n;
}

/* Read one CRLF-terminated line from the HTTP stream.
 * buf is filled with the line content (no CRLF).
 * Returns line length or -1 on error/EOF. */
int http_readline(http_conn_t *c, char *buf, int maxlen)
{
    for (;;) {
        /* Scan from rhead forward for \n */
        int i;
        for (i = c->rhead; i < c->rbuf.len - 1; i++) {
            if (c->rbuf.buf[i] == '\r' && c->rbuf.buf[i+1] == '\n') {
                int len = i - c->rhead;
                if (len >= maxlen)
                    len = maxlen - 1;
                memcpy(buf, c->rbuf.buf + c->rhead, len);
                buf[len] = '\0';
                c->rhead = i + 2;  /* skip past CRLF */
                return len;
            }
        }
        /* Also handle bare \n (non-standard but some servers send it) */
        for (i = c->rhead; i < c->rbuf.len; i++) {
            if (c->rbuf.buf[i] == '\n') {
                int start = c->rhead;
                int len = i - start;
                /* Strip trailing \r if present */
                if (len > 0 && c->rbuf.buf[start + len - 1] == '\r')
                    len--;
                if (len >= maxlen)
                    len = maxlen - 1;
                memcpy(buf, c->rbuf.buf + start, len);
                buf[len] = '\0';
                c->rhead = i + 1;
                return len;
            }
        }

        /* Need more data */
        if (http_fill(c) <= 0)
            return -1;
    }
}

int http_read_status(http_conn_t *c)
{
    char line[256];
    int status;

    if (http_readline(c, line, sizeof(line)) < 0)
        return -1;

    /* "HTTP/1.1 200 OK" */
    if (sscanf(line, "HTTP/%*s %d", &status) != 1)
        return -1;

    c->status   = status;
    c->chunked  = 0;
    return status;
}

int http_skip_headers(http_conn_t *c)
{
    char line[1024];
    int len;

    c->chunked        = 0;
    c->content_length = -1;

    for (;;) {
        len = http_readline(c, line, sizeof(line));
        if (len < 0)
            return -1;
        if (len == 0)
            break;  /* blank line = end of headers */

        if (strncasecmp(line, "Transfer-Encoding:", 18) == 0) {
            if (strstr(line + 18, "chunked"))
                c->chunked = 1;
        }
        if (strncasecmp(line, "Content-Length:", 15) == 0) {
            c->content_length = atoi(line + 15);
        }
        if (strncasecmp(line, "Connection:", 11) == 0) {
            if (strstr(line + 11, "keep-alive"))
                c->keep_alive = 1;
        }
    }
    return 0;
}

int http_read_body(http_conn_t *c, ddsh_str_t *out)
{
    char line[4096];
    int len;

    if (c->chunked) {
        for (;;) {
            /* Read chunk size line (hex) */
            len = http_readline(c, line, sizeof(line));
            if (len < 0)
                return -1;
            int chunk_size = 0;
            sscanf(line, "%x", (unsigned int *)&chunk_size);
            if (chunk_size == 0)
                break;  /* last chunk */

            /* Read exactly chunk_size bytes */
            while (chunk_size > 0) {
                int want = chunk_size < (int)sizeof(line) ? chunk_size : (int)sizeof(line);
                /* Ensure buffer has data */
                while (c->rbuf.len - c->rhead < want) {
                    if (http_fill(c) <= 0)
                        return -1;
                }
                if (str_append(out, c->rbuf.buf + c->rhead, want) < 0)
                    return -1;
                c->rhead  += want;
                chunk_size -= want;
            }
            /* Skip CRLF after chunk data */
            http_readline(c, line, sizeof(line));
        }
    } else if (c->content_length >= 0) {
        /* Read exactly content_length bytes */
        int remaining = c->content_length;
        while (remaining > 0) {
            int available = c->rbuf.len - c->rhead;
            if (available <= 0) {
                if (http_fill(c) <= 0)
                    break;
                available = c->rbuf.len - c->rhead;
            }
            int take = available < remaining ? available : remaining;
            if (str_append(out, c->rbuf.buf + c->rhead, take) < 0)
                return -1;
            c->rhead   += take;
            remaining  -= take;
        }
    } else {
        /* No Content-Length — read until connection close */
        for (;;) {
            int n = http_fill(c);
            if (n <= 0)
                break;
            if (str_append(out, c->rbuf.buf + c->rhead, c->rbuf.len - c->rhead) < 0)
                return -1;
            c->rhead = c->rbuf.len;
        }
    }
    return 0;
}
