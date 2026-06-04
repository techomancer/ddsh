/* config.h for Linux / GCC/clang builds - hand-written, no autoconf needed */
#ifndef CONFIG_H
#define CONFIG_H

/* Feature-test macros — must come before any system headers.
 * _GNU_SOURCE enables: mempcpy, strchrnul, open64/stat64, vfork,
 *   _PATH_TTY, _PATH_BSHELL, _PATH_DEVNULL, NSIG, strcasecmp, stat64 etc. */
#ifndef _GNU_SOURCE
# define _GNU_SOURCE
#endif

/* Use SMALL mode to disable libedit (we own the interactive read loop) */
#define SMALL 1

/* Available functions */
#define HAVE_ALLOCA_H           1
#define HAVE_MEMPCPY            1
#define HAVE_STPCPY             1
#define HAVE_STRCHRNUL          1
#define HAVE_GETDELIM           1
#define HAVE_SETENV             1
#define HAVE_F_DUPFD_CLOEXEC    1
#define HAVE_STRTOD             1
#define HAVE_STRTOIMAX          1
#define HAVE_STRTOUMAX          1
#define HAVE_KILLPG             1
#define HAVE_SYSCONF            1
#define HAVE_BSEARCH            1
#define HAVE_STRSIGNAL          1
#define HAVE_FNMATCH            1
#define HAVE_GLOB               1
#define HAVE_MEMFD_CREATE       1
#define HAVE_ISALPHA            1   /* ctype.h provides isalpha etc. as inline functions */
#define HAVE_WAIT3              1
#define USE_MEMFD_CREATE        1
#define HAVE_MEMRCHR            1
#define HAVE_PATHS_H            1

/* isblank is declared in ctype.h on Linux */
#define HAVE_DECL_ISBLANK       1

/* stat64 / open64 available on Linux glibc */
/* no define needed — they exist in sys/stat.h */

/* tee(2) syscall available on Linux */
#define USE_TEE                 1
#define HAVE_TEE                1

/* __alias__ attribute - GCC supports it */
#define HAVE_ALIAS_ATTRIBUTE    1

/* Not using glibc stdio wrappers */
/* #undef USE_GLIBC_STDIO */

#endif /* CONFIG_H */
