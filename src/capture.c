#include "compat.h"
#include "capture.h"

#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>

#define DRAIN_CHUNK 4096

void capture_init(capture_t *cs)
{
    cs->saved_out = -1;
    cs->saved_err = -1;
    cs->pipe_out[0] = cs->pipe_out[1] = -1;
    cs->pipe_err[0] = cs->pipe_err[1] = -1;
    str_init(&cs->buf);
    cs->active = 0;
}

void capture_free(capture_t *cs)
{
    str_free(&cs->buf);
}

int capture_begin(capture_t *cs)
{
    cs->saved_out = dup(1);
    cs->saved_err = dup(2);
    if (cs->saved_out < 0 || cs->saved_err < 0)
        goto fail;

    if (pipe(cs->pipe_out) < 0)
        goto fail;
    if (pipe(cs->pipe_err) < 0)
        goto fail;

    if (dup2(cs->pipe_out[1], 1) < 0)
        goto fail;
    if (dup2(cs->pipe_err[1], 2) < 0)
        goto fail;

    close(cs->pipe_out[1]); cs->pipe_out[1] = -1;
    close(cs->pipe_err[1]); cs->pipe_err[1] = -1;

    cs->active = 1;
    return 0;

fail:
    capture_end(cs);  /* best-effort cleanup */
    return -1;
}

static void drain_pipe(int fd, ddsh_str_t *out)
{
    char tmp[DRAIN_CHUNK];
    ssize_t n;
    int flags;

    /* Set non-blocking so we don't hang if there's nothing left */
    flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    for (;;) {
        n = read(fd, tmp, sizeof(tmp));
        if (n > 0) {
            str_append(out, tmp, (int)n);
        } else if (n == 0) {
            break;
        } else {
            if (errno == EINTR)
                continue;
            break;  /* EAGAIN or error — no more data */
        }
    }

    /* Restore blocking */
    fcntl(fd, F_SETFL, flags);
}

void capture_end(capture_t *cs)
{
    /* Restore stdout and stderr first */
    if (cs->saved_out >= 0) {
        dup2(cs->saved_out, 1);
        close(cs->saved_out);
        cs->saved_out = -1;
    }
    if (cs->saved_err >= 0) {
        dup2(cs->saved_err, 2);
        close(cs->saved_err);
        cs->saved_err = -1;
    }

    /* Drain the read ends */
    if (cs->pipe_out[0] >= 0) {
        drain_pipe(cs->pipe_out[0], &cs->buf);
        close(cs->pipe_out[0]);
        cs->pipe_out[0] = -1;
    }
    if (cs->pipe_err[0] >= 0) {
        str_appendz(&cs->buf, "[stderr] ");
        drain_pipe(cs->pipe_err[0], &cs->buf);
        close(cs->pipe_err[0]);
        cs->pipe_err[0] = -1;
    }

    /* Close any write ends that weren't closed in begin */
    if (cs->pipe_out[1] >= 0) { close(cs->pipe_out[1]); cs->pipe_out[1] = -1; }
    if (cs->pipe_err[1] >= 0) { close(cs->pipe_err[1]); cs->pipe_err[1] = -1; }

    cs->active = 0;
}
