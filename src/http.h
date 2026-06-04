#ifndef DDSH_HTTP_H
#define DDSH_HTTP_H

#include "compat.h"
#include "str.h"

typedef struct {
    int        fd;          /* TCP socket, -1 if not connected */
    char       host[256];
    int        port;
    char       path_prefix[128];  /* e.g. "/v1" */
    ddsh_str_t rbuf;        /* receive accumulation buffer */
    int        rhead;       /* consumed-up-to index into rbuf */
    int        keep_alive;
    int        chunked;        /* response is chunked transfer-encoding */
    int        content_length; /* -1 = unknown, read until close */
    int        status;         /* last HTTP status code */
} http_conn_t;

void http_init(http_conn_t *c);
void http_free(http_conn_t *c);

/* Connect to host:port. Returns 0 on success, -1 on error. */
int  http_connect(http_conn_t *c, const char *host, int port);
void http_disconnect(http_conn_t *c);

/* Send a POST request. Returns 0 on success, -1 on error. */
int  http_post(http_conn_t *c, const char *path,
               const char *extra_headers,
               const char *body, int body_len);

/* Read response status line; returns HTTP status code or -1 on error. */
int  http_read_status(http_conn_t *c);

/* Skip all response headers; returns 0 on success, -1 on error. */
int  http_skip_headers(http_conn_t *c);

/* Read one CRLF-terminated line into buf[maxlen].
 * Returns line length (without CRLF) or -1 on error/EOF. */
int  http_readline(http_conn_t *c, char *buf, int maxlen);

/* Read a complete non-streaming response body into out. */
int  http_read_body(http_conn_t *c, ddsh_str_t *out);

#endif /* DDSH_HTTP_H */
