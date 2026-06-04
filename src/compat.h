/*
 * compat.h - portability shims for ddsh
 * Include first in every ddsh src file.
 * dash's own files are NOT affected by this header.
 */
#ifndef DDSH_COMPAT_H
#define DDSH_COMPAT_H

/* --- GCC/clang attribute guards for MIPSpro 7.4.4 --- */
#if !defined(__GNUC__) && !defined(__clang__)
# define __attribute__(x)
# define __builtin_expect(x, y) (x)
# define likely(x)              (x)
# define unlikely(x)            (x)
#endif

/* barrier() used in dash's error.h */
#ifndef __GNUC__
# define barrier() ((void)0)
#endif

/* --- stdbool fallback for pre-C99 / MIPSpro --- */
#if !defined(__cplusplus) && (!defined(__STDC_VERSION__) || __STDC_VERSION__ < 199901L)
# ifndef bool
#  define bool  int
#  define true  1
#  define false 0
# endif
#endif

/* --- snprintf return-value safety on IRIX --- */
#ifdef __sgi
# include <stdarg.h>
# include <stdio.h>
static int ddsh_snprintf(char *b, size_t n, const char *f, ...)
{
    va_list a;
    int r;
    va_start(a, f);
    r = vsnprintf(b, n, f, a);
    va_end(a);
    return r < 0 ? (int)n : r;
}
# define snprintf ddsh_snprintf
#endif

/* --- IRIX: AI_ADDRCONFIG may be absent --- */
#ifdef __sgi
# undef AI_ADDRCONFIG
#endif

/* --- Default LLM endpoint and config --- */
#ifndef DDSH_DEFAULT_ENDPOINT_HOST
# define DDSH_DEFAULT_ENDPOINT_HOST "192.168.86.3"
#endif
#ifndef DDSH_DEFAULT_ENDPOINT_PORT
# define DDSH_DEFAULT_ENDPOINT_PORT 1234
#endif
#ifndef DDSH_DEFAULT_ENDPOINT_PATH
# define DDSH_DEFAULT_ENDPOINT_PATH "/v1/chat/completions"
#endif

#endif /* DDSH_COMPAT_H */
