/* config.h for IRIX 6.5 / MIPSpro cc builds - hand-written */
#ifndef CONFIG_H
#define CONFIG_H

/* IRIX does not have _GNU_SOURCE; use SGI + XPG4v2 extensions */
#ifndef _SGI_SOURCE
# define _SGI_SOURCE
#endif


/* Use SMALL mode to disable libedit (we own the interactive read loop) */
#define SMALL 1

/* Available functions on IRIX 6.5 */
#define HAVE_ALLOCA_H           1
#undef  HAVE_MEMPCPY
#define HAVE_STPCPY             1
#undef  HAVE_STRCHRNUL
#define HAVE_GETDELIM           1
#define HAVE_SETENV             1
/* F_DUPFD_CLOEXEC is Linux-specific; define as 0 so if(HAVE_F_DUPFD_CLOEXEC) compiles */
#define HAVE_F_DUPFD_CLOEXEC    0
#define HAVE_STRTOD             1
/* strtoimax / strtoumax are in C99 / POSIX.1-2001 — IRIX 6.5 with MIPSpro */
#define HAVE_STRTOIMAX          1
#define HAVE_STRTOUMAX          1
#define HAVE_KILLPG             1
#define HAVE_SYSCONF            1
#define HAVE_BSEARCH            1
#define HAVE_STRSIGNAL          1
#define HAVE_FNMATCH            1
#define HAVE_GLOB               1
/* memfd_create is Linux-specific; define as 0 so ternary USE_MEMFD_CREATE?... compiles */
#define HAVE_MEMFD_CREATE       0
#define USE_MEMFD_CREATE        0
#define HAVE_ISALPHA            1
#define HAVE_WAIT3              1
/* memrchr is a GNU extension; not on IRIX */
#undef  HAVE_MEMRCHR
#define HAVE_PATHS_H            1

/* isblank is declared in IRIX locale headers; suppress system.h redeclaration */
#define HAVE_DECL_ISBLANK       1

/* tee(2) is Linux-specific; define as 0 so if(USE_TEE) compiles */
#define USE_TEE                 0
#undef  HAVE_TEE

/* MIPSpro does not support GCC __alias__ attribute */
#undef  HAVE_ALIAS_ATTRIBUTE

/* Pull in compat shims so all TUs see them (no -include flag on MIPSpro) */
#include "../../src/compat.h"

/* IRIX has glob/globfree but not glob64/globfree64 — alias them */
#include <glob.h>
#define glob64_t   glob_t
#define glob64     glob
#define globfree64 globfree

/* IRIX vfork == fork; declare it to avoid implicit declaration warnings */
#include <sys/types.h>
#include <unistd.h>
#ifndef vfork
# define vfork fork
#endif

/* NSIG is in sys/signal.h under _SGIAPI; guard against _XOPEN_SOURCE suppressing it */
#include <signal.h>
#ifndef NSIG
# define NSIG 65
#endif

/* IRIX uses MAXPATHLEN instead of PATH_MAX */
#include <sys/param.h>
#ifndef PATH_MAX
# ifdef MAXPATHLEN
#  define PATH_MAX MAXPATHLEN
# else
#  define PATH_MAX 1024
# endif
#endif

/* --- IRIX missing POSIX.1-2008 string functions ---
 * stpcpy, strsignal: dash's system.c provides fallbacks guarded by HAVE_*
 * stpncpy: jobs.c uses it; provide a shim here since system.c doesn't cover it */
#ifdef __sgi
#include <stdio.h>
#include <string.h>

static char *ddsh_stpcpy(char *dst, const char *src)
{
    while ((*dst = *src) != '\0') { dst++; src++; }
    return dst;
}
#define stpcpy ddsh_stpcpy

static char *ddsh_strsignal(int sig)
{
    static char buf[32];
    sprintf(buf, "Signal %d", sig);
    return buf;
}
#define strsignal ddsh_strsignal

static char *ddsh_stpncpy(char *dst, const char *src, size_t n)
{
    while (n-- > 0) {
        if ((*dst = *src) == '\0') {
            while (n-- > 0) *++dst = '\0';
            return dst;
        }
        dst++; src++;
    }
    return dst;
}
#define stpncpy ddsh_stpncpy

#endif /* __sgi */

#endif /* CONFIG_H */
