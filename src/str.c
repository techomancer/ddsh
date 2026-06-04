#include "compat.h"
#include "str.h"

#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>

#define STR_MIN_CAP 64

void str_init(ddsh_str_t *s)
{
    s->buf = NULL;
    s->len = 0;
    s->cap = 0;
}

void str_free(ddsh_str_t *s)
{
    free(s->buf);
    s->buf = NULL;
    s->len = 0;
    s->cap = 0;
}

void str_reset(ddsh_str_t *s)
{
    s->len = 0;
    if (s->buf)
        s->buf[0] = '\0';
}

static int str_grow(ddsh_str_t *s, int needed)
{
    int newcap;
    char *newbuf;

    if (needed < s->cap)
        return 0;

    newcap = s->cap < STR_MIN_CAP ? STR_MIN_CAP : s->cap;
    while (newcap <= needed)
        newcap *= 2;

    newbuf = (char *)realloc(s->buf, (size_t)newcap);
    if (!newbuf)
        return -1;

    s->buf = newbuf;
    s->cap = newcap;
    return 0;
}

int str_append(ddsh_str_t *s, const char *data, int len)
{
    if (len <= 0)
        return 0;
    /* need s->len + len + 1 bytes (the +1 for null terminator) */
    if (str_grow(s, s->len + len) < 0)
        return -1;
    memcpy(s->buf + s->len, data, (size_t)len);
    s->len += len;
    s->buf[s->len] = '\0';
    return 0;
}

int str_appendz(ddsh_str_t *s, const char *z)
{
    return str_append(s, z, (int)strlen(z));
}

int str_appendc(ddsh_str_t *s, char c)
{
    return str_append(s, &c, 1);
}

int str_appendf(ddsh_str_t *s, const char *fmt, ...)
{
    char scratch[256];
    va_list ap;
    int needed;

    /* First try into a stack scratch buffer */
    va_start(ap, fmt);
    needed = vsnprintf(scratch, sizeof(scratch), fmt, ap);
    va_end(ap);

    if (needed < 0)
        return -1;  /* format error */

    if (needed < (int)sizeof(scratch)) {
        /* Fit in scratch — fast path */
        return str_append(s, scratch, needed);
    }

    /* Didn't fit: grow and format directly into str buf */
    if (str_grow(s, s->len + needed) < 0)
        return -1;

    va_start(ap, fmt);
    vsnprintf(s->buf + s->len, (size_t)(s->cap - s->len), fmt, ap);
    va_end(ap);

    s->len += needed;
    s->buf[s->len] = '\0';
    return 0;
}

const char *str_cstr(const ddsh_str_t *s)
{
    /* Return a static empty string if nothing was ever appended */
    static const char empty[] = "";
    return s->buf ? s->buf : empty;
}

char *str_take(ddsh_str_t *s)
{
    char *buf = s->buf;
    s->buf = NULL;
    s->len = 0;
    s->cap = 0;
    return buf;  /* caller must free() */
}
