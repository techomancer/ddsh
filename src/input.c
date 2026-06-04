/*
 * ddsh/src/input.c — replacement for dash's input.c
 *
 * All non-interactive machinery (parsefile stack, pushstring/popstring,
 * setinputfile, setinputstring, alias expansion etc.) is kept intact.
 * The interactive read path (preadbuffer for stdin) is replaced with our
 * own that calls the ddsh router before handing a line to the parser.
 */

#include "compat.h"

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>    /* BUFSIZ */
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

/* dash internals — order matters: shell.h first, then system.h */
#include "shell.h"
#include "alias.h"
#include "error.h"
#include "eval.h"
#include "input.h"
#include "main.h"
#include "memalloc.h"
#include "myhistedit.h"
#include "options.h"
#include "output.h"
#include "parser.h"
#include "redir.h"
#include "syntax.h"
#include "system.h"
#include "trap.h"
#include "var.h"

/* ddsh */
#include "ddsh.h"
#include "router.h"
#include "meta.h"

#define IBUFSIZ (BUFSIZ + PUNGETC_MAX + 1)

MKINIT
struct stdin_state {
    off_t seekable;
    int   pip[2];
    int   pending;
    tcflag_t bufferable;
};

MKINIT struct parsefile basepf;
MKINIT char basebuf[IBUFSIZ];
MKINIT struct parsefile *toppf = &basepf;
MKINIT struct stdin_state stdin_state;
struct parsefile *parsefile = &basepf;
int whichprompt;
int stdin_istty = -1;

STATIC void pushfile(void);
static void popstring(void);
static int preadfd(void);
static int preadbuffer(void);
static int __pgetc(void);
static void setinputfd(int fd, int push);

#ifdef mkinit
INCLUDE <stdio.h>
INCLUDE <string.h>
INCLUDE <termios.h>
INCLUDE <unistd.h>
INCLUDE "input.h"
INCLUDE "error.h"
INCLUDE "syntax.h"

INIT {
    basepf.nextc = basepf.buf = basebuf;
    basepf.linno = 1;
}

RESET {
    int c;

    popallfiles();

    c = PEOF;
    if (toppf->nextc - toppf->buf > toppf->unget)
        c = toppf->nextc[-toppf->unget - 1];
    while (c != '\n' && c != PEOF && !int_pending())
        c = pgetc();
}

FORKRESET {
    popallfiles();
    if (parsefile->fd > 0) {
        close(parsefile->fd);
        parsefile->fd = 0;
    }
    if (stdin_state.pip[0]) {
        close(stdin_state.pip[0]);
        close(stdin_state.pip[1]);
        memset(stdin_state.pip, 0, sizeof(stdin_state.pip));
    }
}

POSTEXITRESET {
    flush_input();
}
#endif

void input_init(void)
{
    struct stdin_state *st = &stdin_state;
    struct termios tios;
    int istty;

    istty = tcgetattr(0, &tios) + 1;
    stdin_istty = istty;
    if (istty)
        st->bufferable = tios.c_lflag & ICANON;
    else {
        st->seekable = lseek(0, 0, SEEK_CUR) + 1;
        st->bufferable = !!st->seekable;
    }
}

/* ------------------------------------------------------------------ */
/* Interactive line reader                                              */
/* ------------------------------------------------------------------ */

/*
 * Read one line from stdin into buf (max buflen-1 bytes).
 * Strips the trailing newline. Returns number of bytes read,
 * 0 on EOF, -1 on error.
 */
static int readline_interactive(char *buf, int buflen)
{
    int n = 0;
    int c;

    while (n < buflen - 1) {
        ssize_t r = read(0, buf + n, 1);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (r == 0)
            return 0; /* EOF */
        c = (unsigned char)buf[n];
        if (c == '\n') {
            buf[n] = '\0';
            return n;
        }
        n++;
    }
    buf[n] = '\0';
    return n;
}

/* ------------------------------------------------------------------ */
/* preadbuffer — called by __pgetc when the parse buffer is empty      */
/* ------------------------------------------------------------------ */

static int preadbuffer(void)
{
    int first = whichprompt == 1;
    char savec;
    int more;
    char *q;

    /* --- alias / string push pop --- */
    if (unlikely(parsefile->strpush)) {
        popstring();
        return __pgetc();
    }

    if (parsefile->eof & 2) {
eof:
        parsefile->eof = 3;
        return PEOF;
    }

    flushall();

    /* --- non-interactive / script path: original dash logic --- */
    if (!stdin_istty || parsefile->fd != 0) {
        int something;
        q = parsefile->nextc;
        something = !first;

        more = input_get_lleft(parsefile);

        INTOFF;
        if (more <= 0) {
            int nr;
again:
            nr = q - parsefile->nextc;
            input_set_lleft(parsefile, nr);
            more = preadfd();
            q = parsefile->nextc + nr;
            if (more <= 0) {
                input_set_lleft(parsefile, parsefile->nleft = 0);
                if (!IS_DEFINED_SMALL && nr > 0)
                    goto save_script;
                INTON;
                goto eof;
            }
        }

        for (;;) {
            int c;
            more--;
            c = *q;
            if (!c) {
                memmove(q, q + 1, more);
                goto check_script;
            }
            q++;
            if (IS_DEFINED_SMALL)
                goto check_script;
            switch (c) {
            case '\n':
                goto done_script;
            default:
                something = 1;
                /* fall through */
            case '\t':
            case ' ':
                break;
            }
check_script:
            if (more <= 0) {
                if (!IS_DEFINED_SMALL)
                    goto again;
                break;
            }
        }
done_script:
        input_set_lleft(parsefile, more);
save_script:
        parsefile->nleft = q - parsefile->nextc - 1;
        if (!IS_DEFINED_SMALL)
            savec = *q;
        *q = '\0';

        if (parsefile->fd == 0 && hist && something) {
            HistEvent he;
            history(hist, &he, first ? H_ENTER : H_APPEND,
                    parsefile->nextc);
        }
        INTON;

        if (vflag) {
            out2str(parsefile->nextc);
#ifdef FLUSHERR
            flushout(out2);
#endif
        }
        if (!IS_DEFINED_SMALL)
            *q = savec;

        return (signed char)*parsefile->nextc++;
    }

    /* --- interactive path: our routing layer --- */
    {
        char linebuf[4096];
        int nr;
        ddsh_route_t route;

        /* Print prompt */
        if (whichprompt == 1) {
            const char *ps1 = lookupvar("PS1");
            out1str(ps1 ? ps1 : "$ ");
            flushout(out1);
        } else if (whichprompt == 2) {
            const char *ps2 = lookupvar("PS2");
            out2str(ps2 ? ps2 : "> ");
            flushout(out2);
        }

        nr = readline_interactive(linebuf, sizeof(linebuf));

        if (nr < 0 || (nr == 0 && linebuf[0] == '\0')) {
            /* EOF or error */
            parsefile->nleft = 0;
            parsefile->eof = 3;
            return PEOF;
        }

        route = ddsh_route(linebuf);

        if (route == ROUTE_META) {
            ddsh_meta(linebuf + 2);  /* skip the // prefix */
            /* Return a blank line so the parser sees TNL (no-op) */
            parsefile->buf[0] = '\n';
            parsefile->buf[1] = '\0';
            parsefile->nextc = parsefile->buf;
            parsefile->nleft = 0;
            return '\n';
        }

        if (route == ROUTE_LLM) {
            ddsh_llm_query(linebuf);
            /* Blank line back to parser */
            parsefile->buf[0] = '\n';
            parsefile->buf[1] = '\0';
            parsefile->nextc = parsefile->buf;
            parsefile->nleft = 0;
            return '\n';
        }

        /* ROUTE_PASSTHROUGH: inject line into parsefile buffer */
        {
            int linelen = nr;
            /* Ensure it fits — IBUFSIZ is BUFSIZ+PUNGETC_MAX+1 which is at
             * least 512+2+1. Truncate silently if somehow too long. */
            if (linelen > BUFSIZ - 2)
                linelen = BUFSIZ - 2;

            memcpy(parsefile->buf, linebuf, linelen);
            parsefile->buf[linelen]     = '\n';
            parsefile->buf[linelen + 1] = '\0';
            parsefile->nextc = parsefile->buf;
            parsefile->nleft = linelen; /* chars left after first one is returned */

            /* Add to history */
            if (hist && linelen > 0) {
                HistEvent he;
                history(hist, &he, H_ENTER, parsefile->buf);
            }

            return (signed char)*parsefile->nextc++;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Below here: verbatim from dash's input.c (unchanged)               */
/* ------------------------------------------------------------------ */

static void freestrings(struct strpush *sp)
{
    INTOFF;
    do {
        struct strpush *psp;

        if (sp->ap) {
            sp->ap->flag &= ~ALIASINUSE;
            if (sp->ap->flag & ALIASDEAD)
                unalias(sp->ap->name);
        }

        psp = sp;
        sp = sp->spfree;

        if (psp != &(parsefile->basestrpush))
            ckfree(psp);
    } while (sp);

    parsefile->spfree = NULL;
    INTON;
}

static int __pgetc(void)
{
    int c;

    if (parsefile->unget) {
        long unget = -(long)(unsigned)parsefile->unget--;
        return parsefile->nextc[unget];
    }

    if (parsefile->nleft > 0) {
        parsefile->nleft--;
        c = (signed char)*parsefile->nextc++;
    } else
        c = preadbuffer();

    return c;
}

int __attribute__((noinline)) pgetc(void)
{
    struct strpush *sp = parsefile->spfree;

    if (unlikely(sp))
        freestrings(sp);

    return __pgetc();
}

int pgetc_eoa(void)
{
    return parsefile->strpush && parsefile->nleft == -1 &&
           parsefile->strpush->ap ? PEOA : pgetc();
}

static int stdin_clear_nonblock(void)
{
    int flags = fcntl(0, F_GETFL, 0);

    if (flags >= 0) {
        flags &= ~O_NONBLOCK;
        flags = fcntl(0, F_SETFL, flags);
    }

    return flags;
}

static int preadfd(void)
{
    char *buf = parsefile->buf;
    int fd = parsefile->fd;
    int unget;
    int nr;

    nr = input_get_lleft(parsefile);

    unget = parsefile->nextc - buf;
    if (unget > PUNGETC_MAX)
        unget = PUNGETC_MAX;

    memmove(buf, parsefile->nextc - unget, unget + nr);
    buf += unget;
    parsefile->nextc = buf;
    buf += nr;

    nr = BUFSIZ - nr;
    if (!IS_DEFINED_SMALL && !nr)
        return nr;

retry:
    nr = read(fd, buf, nr);

    if (nr < 0) {
        if (errno == EINTR && !(basepf.prev && pending_sig))
            goto retry;
        if (fd == 0 && errno == EWOULDBLOCK &&
            stdin_clear_nonblock() >= 0) {
            out2str("sh: turning off NDELAY mode\n");
            goto retry;
        }
    }
    return nr;
}

void pungetn(int n)
{
    parsefile->unget += n;
}

void pungetc(void)
{
    pungetn(1 - (parsefile->eof & 1));
    parsefile->eof &= ~1;
}

void pushstring(char *s, void *ap)
{
    struct strpush *sp;
    size_t len;

    len = strlen(s);
    INTOFF;
    if ((unsigned long)parsefile->strpush |
        (unsigned long)parsefile->spfree) {
        sp = ckmalloc(sizeof(struct strpush));
        sp->prev = parsefile->strpush;
        parsefile->strpush = sp;
    } else
        sp = parsefile->strpush = &(parsefile->basestrpush);
    sp->prevstring = parsefile->nextc;
    sp->prevnleft  = parsefile->nleft;
    sp->unget      = parsefile->unget;
    sp->spfree     = parsefile->spfree;
    sp->ap         = (struct alias *)ap;
    if (ap) {
        ((struct alias *)ap)->flag |= ALIASINUSE;
        sp->string = ((struct alias *)ap)->name;
    }
    parsefile->nextc = s;
    parsefile->nleft = len;
    parsefile->unget = 0;
    parsefile->spfree = NULL;
    INTON;
}

static void popstring(void)
{
    struct strpush *sp = parsefile->strpush;

    INTOFF;
    if (sp->ap && parsefile->nextc > sp->string) {
        if (parsefile->nextc[-1] == ' ' || parsefile->nextc[-1] == '\t')
            checkkwd |= CHKALIAS;
        if (sp->string != sp->ap->name)
            ckfree(sp->string);
    }
    parsefile->nextc  = sp->prevstring;
    parsefile->nleft  = sp->prevnleft;
    parsefile->unget  = sp->unget;
    parsefile->strpush = sp->prev;
    parsefile->spfree  = sp;
    INTON;
}

int setinputfile(const char *fname, int flags)
{
    int fd;

    INTOFF;
    fd = sh_open(fname, O_RDONLY, flags & INPUT_NOFILE_OK);
    if (fd < 0)
        goto out;
    if (fd < 10)
        fd = savefd(fd, fd);
    setinputfd(fd, flags & INPUT_PUSH_FILE);
out:
    INTON;
    return fd;
}

static void setinputfd(int fd, int push)
{
    pushfile();
    if (!push)
        toppf = parsefile;
    parsefile->fd = fd;
    parsefile->nextc = parsefile->buf = ckmalloc(IBUFSIZ);
}

void setinputstring(char *string)
{
    INTOFF;
    pushfile();
    parsefile->nextc = string;
    parsefile->nleft = strlen(string);
    parsefile->eof   = 2;
    INTON;
}

STATIC void pushfile(void)
{
    struct parsefile *pf;

    pf = (struct parsefile *)ckmalloc(sizeof(struct parsefile));
    memset(pf, 0, sizeof(*pf));
    pf->prev  = parsefile;
    pf->linno = 1;
    pf->fd    = -1;
    parsefile = pf;
}

void pushstdin(void)
{
    INTOFF;
    basepf.prev = parsefile;
    parsefile   = &basepf;
    INTON;
}

void popfile(void)
{
    struct parsefile *pf = parsefile;

    INTOFF;
    parsefile = pf->prev;
    pf->prev  = NULL;
    if (pf == &basepf)
        goto out;

    if (pf->fd >= 0)
        close(pf->fd);
    ckfree(pf->buf);
    if (parsefile->spfree)
        freestrings(parsefile->spfree);
    while (pf->strpush) {
        popstring();
        freestrings(parsefile->spfree);
    }
    ckfree(pf);

out:
    INTON;
}

void __attribute__((noinline)) unwindfiles(struct parsefile *stop)
{
    while (basepf.prev || parsefile != stop)
        popfile();
}

void popallfiles(void)
{
    unwindfiles(toppf);
}

void __attribute__((noinline)) flush_input(void)
{
    int left = basepf.nleft + input_get_lleft(&basepf);

    INTOFF;
    if (stdin_state.seekable && left)
        lseek(0, -left, SEEK_CUR);
    input_set_lleft(&basepf, basepf.nleft = 0);
    INTON;
}

void reset_input(void)
{
    stdin_istty = -1;
    basepf.eof  = 0;
    flush_input();
}
