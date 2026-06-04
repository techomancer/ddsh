#ifndef DDSH_STR_H
#define DDSH_STR_H

#include "compat.h"
#include <stddef.h>

typedef struct {
    char *buf;  /* heap-allocated, always null-terminated when len>0 */
    int   len;  /* bytes written, not counting \0 */
    int   cap;  /* bytes allocated including space for \0 */
} ddsh_str_t;

void  str_init(ddsh_str_t *s);
void  str_free(ddsh_str_t *s);
void  str_reset(ddsh_str_t *s);                          /* len=0, keep allocation */

/* All append functions return 0 on success, -1 on OOM */
int   str_append(ddsh_str_t *s, const char *data, int len);
int   str_appendz(ddsh_str_t *s, const char *z);        /* null-terminated string */
int   str_appendc(ddsh_str_t *s, char c);
int   str_appendf(ddsh_str_t *s, const char *fmt, ...); /* printf into s */

/* Return the buffer pointer (always non-NULL after any successful append) */
const char *str_cstr(const ddsh_str_t *s);

/* Detach the buffer from s; caller owns it (must free()), s is reset */
char *str_take(ddsh_str_t *s);

#endif /* DDSH_STR_H */
