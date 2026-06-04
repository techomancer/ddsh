#include "compat.h"
#include "ddsh_input.h"

#include <errno.h>
#include <stdio.h>   /* BUFSIZ */
#include <string.h>
#include <unistd.h>

#include "shell.h"
#include "input.h"   /* struct parsefile */
#include "syntax.h"  /* PEOF */

#include "ddsh.h"
#include "router.h"
#include "meta.h"

/* Last passthrough command line — read by ddsh_cmd_executed() in main.c hook */
static char ddsh_last_cmd[4096];

const char *ddsh_get_last_cmd(void)
{
    return ddsh_last_cmd;
}

/* Returns number of chars read (0 = empty line), -1 = error, -2 = EOF */
#define READLINE_EOF (-2)

static int readline_interactive(char *buf, int buflen)
{
    int n = 0;

    while (n < buflen - 1) {
        ssize_t r = read(0, buf + n, 1);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (r == 0) {
            buf[n] = '\0';
            return READLINE_EOF;
        }
        if ((unsigned char)buf[n] == '\n') {
            buf[n] = '\0';
            return n;
        }
        n++;
    }
    buf[n] = '\0';
    return n;
}

int ddsh_readline_hook(struct parsefile *pf)
{
    char linebuf[4096];
    int nr;
    ddsh_route_t route;

    /* dash already printed the prompt via setprompt() before calling
     * preadbuffer() — do not print it again here. */
    nr = readline_interactive(linebuf, sizeof(linebuf));

    if (nr < 0 || nr == READLINE_EOF) {
        pf->nleft = 0;
        pf->eof = 3;
        return PEOF;
    }

    route = ddsh_route(linebuf);

    if (route == ROUTE_META) {
        ddsh_meta(linebuf + 2);
        ddsh_last_cmd[0] = '\0';
        pf->buf[0] = '\n';
        pf->buf[1] = '\0';
        pf->nextc = pf->buf;
        pf->nleft = 0;
        return '\n';
    }

    if (route == ROUTE_LLM) {
        ddsh_last_cmd[0] = '\0';
        const char *msg = (linebuf[0] == '/' && linebuf[1] == '/' &&
                           linebuf[2] == ' ') ? linebuf + 3 : linebuf;
        ddsh_llm_query(msg);
        pf->buf[0] = '\n';
        pf->buf[1] = '\0';
        pf->nextc = pf->buf;
        pf->nleft = 0;
        return '\n';
    }

    /* ROUTE_PASSTHROUGH: save command for post-execution hook */
    strncpy(ddsh_last_cmd, linebuf, sizeof(ddsh_last_cmd) - 1);
    ddsh_last_cmd[sizeof(ddsh_last_cmd) - 1] = '\0';

    {
        int linelen = nr;
        if (linelen > BUFSIZ - 2)
            linelen = BUFSIZ - 2;

        memcpy(pf->buf, linebuf, linelen);
        pf->buf[linelen]     = '\n';
        pf->buf[linelen + 1] = '\0';
        pf->nextc = pf->buf + 1;
        pf->nleft = linelen;  /* remaining chars after the one we return */

        return (signed char)pf->buf[0];
    }
}
