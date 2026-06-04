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
    va_list ap;
    int cap, r;
    char *tmp;
    int ret;

    for (cap = 256;;) {
        tmp = (char *)malloc((size_t)cap);
        if (!tmp)
            return -1;
        va_start(ap, fmt);
        r = vsnprintf(tmp, (size_t)cap, fmt, ap);
        va_end(ap);
        /* retry if negative (pre-C99 error) or if output filled the buffer
         * (IRIX returns n-1 on truncation rather than the would-be length) */
        if (r >= 0 && r < cap - 1)
            break;
        free(tmp);
        if (cap > 1024 * 1024)
            return -1;
        cap *= 2;
    }
    ret = str_append(s, tmp, r);
    free(tmp);
    return ret;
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
