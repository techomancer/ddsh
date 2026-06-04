#ifndef DDSH_CONTEXT_H
#define DDSH_CONTEXT_H

#include "compat.h"
#include "str.h"

#define LLM_ROLE_SYSTEM    0
#define LLM_ROLE_USER      1
#define LLM_ROLE_ASSISTANT 2
#define LLM_ROLE_TOOL      3

#define LLM_MAX_MSGS            128
#define LLM_CTX_LIMIT_DEFAULT   200000  /* tokens; override with DDSH_CTX_LIMIT */

typedef struct {
    int        role;
    ddsh_str_t content;
    char      *tool_call_id;
    char      *tool_name;
} llm_msg_t;

typedef struct {
    llm_msg_t  msgs[LLM_MAX_MSGS];
    int        nmsg;
    int        total_bytes;
    int        prompt_tokens;   /* updated from server usage after each round */
} llm_ctx_t;

/* Global context instance */
extern llm_ctx_t g_ctx;

void ddsh_ctx_init(void);
void ddsh_ctx_free(void);

/* Append a message; takes ownership of text (copies it) */
int  ddsh_ctx_append(int role, const char *text, int len);

/* Serialize context to JSON messages array into out */
int  ddsh_ctx_serialize(ddsh_str_t *out);

/* Compact: summarize via LLM, replace history with summary + system msg */
void ddsh_ctx_compact(void);

/* Returns configured token limit (DDSH_CTX_LIMIT env or default) */
int  ddsh_ctx_limit(void);

/* Meta-command handlers */
void ddsh_ctx_show(void);
void ddsh_ctx_clear(void);
void ddsh_ctx_dump(const char *path);

#endif /* DDSH_CONTEXT_H */
