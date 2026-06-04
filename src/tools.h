#ifndef DDSH_TOOLS_H
#define DDSH_TOOLS_H

#include "compat.h"
#include "str.h"

/* ------------------------------------------------------------------ */
/* Tool descriptor types (opaque outside tools.c)                      */
/* ------------------------------------------------------------------ */

typedef struct ddsh_tool_arg  ddsh_tool_arg_t;
typedef struct ddsh_tool      ddsh_tool_t;

struct ddsh_tool_arg {
    char             *name;
    char             *type;
    char             *description;
    int               required;
    ddsh_tool_arg_t  *next;
};

struct ddsh_tool {
    char             *name;
    char             *description;
    ddsh_tool_arg_t  *args;
    ddsh_tool_arg_t  *args_tail;
    int             (*exec)(const char *args_json, ddsh_str_t *result);
    ddsh_tool_t      *next;
};

/* ------------------------------------------------------------------ */
/* Registration API — call from tools_init()                           */
/* ------------------------------------------------------------------ */

/* Start a new tool definition; subsequent tool_arg() calls attach to it */
void tool_begin(const char *name, const char *desc,
                int (*exec)(const char *args_json, ddsh_str_t *result));

/* Add a required argument to the current tool */
void tool_arg(const char *name, const char *type, const char *desc);

/* Add an optional argument to the current tool */
void tool_arg_opt(const char *name, const char *type, const char *desc);

/* ------------------------------------------------------------------ */
/* Lifecycle                                                            */
/* ------------------------------------------------------------------ */

/* Register all tools and build the cached JSON definitions string */
void tools_init(void);

/* ------------------------------------------------------------------ */
/* Public API                                                           */
/* ------------------------------------------------------------------ */

/* Append the pre-built tools JSON array into out */
int tools_append_definitions(ddsh_str_t *out);

/* Dispatch a tool call by name with JSON args.
 * Writes result JSON into result_out. Returns 0 on success, -1 on error. */
int tools_dispatch(const char *name, const char *args_json, ddsh_str_t *result_out);

/* Look up a tool by name. Returns the tool pointer or NULL if not found. */
const ddsh_tool_t *tools_lookup(const char *name);

#endif /* DDSH_TOOLS_H */
