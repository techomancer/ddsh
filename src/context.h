#ifndef DDSH_CONTEXT_H
#define DDSH_CONTEXT_H

#include "compat.h"
#include "str.h"

#define LLM_ROLE_SYSTEM    0
#define LLM_ROLE_USER      1
#define LLM_ROLE_ASSISTANT 2
#define LLM_ROLE_TOOL      3

#define LLM_MAX_MSGS       64

typedef struct {
    int        role;
    ddsh_str_t content;
    char      *tool_call_id;  /* for ROLE_TOOL, points into content or separate alloc */
    char      *tool_name;     /* for ROLE_TOOL */
} llm_msg_t;

typedef struct {
    llm_msg_t  msgs[LLM_MAX_MSGS];
    int        nmsg;
    int        total_bytes;
} llm_ctx_t;

/* Global context instance */
extern llm_ctx_t g_ctx;

void ddsh_ctx_init(void);
void ddsh_ctx_free(void);

/* Append a message; takes ownership of text (copies it) */
int  ddsh_ctx_append(int role, const char *text, int len);

/* Serialize context to JSON messages array into out */
int  ddsh_ctx_serialize(ddsh_str_t *out);

/* Compact if needed (called automatically by append) */
void ddsh_ctx_compact(void);

/* Meta-command handlers */
void ddsh_ctx_show(void);
void ddsh_ctx_clear(void);

#endif /* DDSH_CONTEXT_H */
