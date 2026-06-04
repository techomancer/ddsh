#ifndef DDSH_H
#define DDSH_H

#include "compat.h"

/* Lifecycle */
void ddsh_init(void);

/* Called from input.c after routing decision */
void ddsh_llm_query(const char *line);  /* send line to LLM */

#endif /* DDSH_H */
