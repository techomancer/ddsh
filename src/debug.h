#ifndef DDSH_DEBUG_H
#define DDSH_DEBUG_H

#include <stdio.h>

/* Global debug log file. NULL = disabled. Set by // debug on <path>. */
extern FILE *ddsh_debug_log;

/* Write a timestamped section to the debug log. No-op if log is NULL. */
void ddsh_debug_write(const char *tag, const char *data, int len);

#endif /* DDSH_DEBUG_H */
