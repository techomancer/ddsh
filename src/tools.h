#ifndef DDSH_TOOLS_H
#define DDSH_TOOLS_H

#include "compat.h"
#include "str.h"

/* Append the tools JSON array definition into out (for use in LLM requests) */
int  tools_append_definitions(ddsh_str_t *out);

/* Dispatch a tool call by name with JSON args.
 * Writes result JSON into result_out. Returns 0 on success, -1 on error. */
int  tools_dispatch(const char *name, const char *args_json, ddsh_str_t *result_out);

#endif /* DDSH_TOOLS_H */
