#ifndef DDSH_H
#define DDSH_H

#include "compat.h"

/* Lifecycle */
void ddsh_init(void);

/* OS/distro string populated at init, e.g. "IRIX 6.5.30" or
 * "Linux 6.1.0 (Ubuntu 22.04, systemd)". Always non-NULL. */
extern const char *ddsh_distro;

/* Called from input.c after routing decision */
void ddsh_llm_query(const char *line);  /* send line to LLM */

/* Called from main.c cmdloop after evaltree — records passthrough command */
void ddsh_cmd_executed(const char *cmd, int exit_status);

#endif /* DDSH_H */
