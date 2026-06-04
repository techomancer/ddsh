/*
 * Shadow error.h for IRIX / MIPSpro 7.4.4.
 * Replaces GCC statement expressions ({ ... }) and inline asm with
 * do-while(0) equivalents that MIPSpro accepts.
 * All declarations are identical to dash/src/error.h.
 */

#include <setjmp.h>
#include <signal.h>

#define E_OPEN  01
#define E_CREAT 02
#define E_EXEC  04

struct jmploc {
	jmp_buf loc;
};

extern struct jmploc *handler;
extern int exception;

#define EXINT   0
#define EXERROR 1
#define EXEND   3
#define EXEXIT  4

extern int suppressint;
extern volatile sig_atomic_t intpending;

/* MIPSpro has no inline asm and no statement expressions — use plain C */
#define barrier()       ((void)0)

#define INTOFF \
	do { suppressint++; } while (0)

#ifdef REALLY_SMALL
void __inton(void);
#define INTON __inton()
#else
#define INTON \
	do { if (--suppressint == 0 && intpending) onint(); } while (0)
#endif

#define FORCEINTON \
	do { suppressint = 0; if (intpending) onint(); } while (0)

#define SAVEINT(v)      ((v) = suppressint)

#define RESTOREINT(v) \
	do { if ((suppressint = (v)) == 0 && intpending) onint(); } while (0)

#define CLEAR_PENDING_INT  intpending = 0
#define int_pending()      intpending

/* __attribute__((__noreturn__)) is neutralised by compat.h on MIPSpro */
void exraise(int) __attribute__((__noreturn__));
void onint(void)  __attribute__((__noreturn__));
extern int errlinno;
void sh_error(const char *, ...) __attribute__((__noreturn__));
void exerror(int, const char *, ...) __attribute__((__noreturn__));
const char *errmsg(int, int);

void sh_warnx(const char *, ...);
