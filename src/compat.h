/*
 * compat.h - portability shims for ddsh
 * Include first in every ddsh src file.
 * dash's own files are NOT affected by this header.
 */
#ifndef DDSH_COMPAT_H
#define DDSH_COMPAT_H

/* Must be set before any system header is included. */
#ifndef __sgi
# ifndef _GNU_SOURCE
#  define _GNU_SOURCE
# endif
#endif

/* --- GCC/clang attribute guards for MIPSpro 7.4.4 --- */
#if !defined(__GNUC__) && !defined(__clang__)
# ifndef __attribute__
#  define __attribute__(x)
# endif
# ifndef __builtin_expect
#  define __builtin_expect(x, y) (x)
# endif
# ifndef likely
#  define likely(x)              (x)
# endif
# ifndef unlikely
#  define unlikely(x)            (x)
# endif
#endif

/* barrier() used in dash's error.h — let error.h override with asm version */
#if !defined(__GNUC__) && !defined(barrier)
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


/* --- snprintf return-value safety on IRIX ---
 * IRIX 6.5 vsnprintf returns -1 on truncation (pre-C99 behaviour).
 * str_appendf handles vsnprintf's -1 directly via a doubling-retry loop,
 * so only snprintf needs a shim (used in places that don't retry). */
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

/* --- write() to stderr for user-facing messages.
 * GCC marks write() __wur; assigning the result suppresses the warning
 * without needing a pragma or disabling -Wunused-result globally. --- */
#include <unistd.h>
#include <string.h>
#define tty_write(s, n)  do { ssize_t _wr = write(2, (s), (n)); (void)_wr; } while(0)
#define tty_puts(s)      tty_write((s), strlen(s))
#define out_write(s, n)  do { ssize_t _wr = write(1, (s), (n)); (void)_wr; } while(0)

/* --- Default LLM endpoint and config --- */
#ifndef DDSH_DEFAULT_ENDPOINT_HOST
# define DDSH_DEFAULT_ENDPOINT_HOST "localhost"
#endif
#ifndef DDSH_DEFAULT_ENDPOINT_PORT
# define DDSH_DEFAULT_ENDPOINT_PORT 1234
#endif
#ifndef DDSH_DEFAULT_ENDPOINT_PATH
# define DDSH_DEFAULT_ENDPOINT_PATH "/v1/chat/completions"
#endif

#endif /* DDSH_COMPAT_H */
