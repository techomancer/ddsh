#ifndef DDSH_LLM_H
#define DDSH_LLM_H

#include "compat.h"
#include "str.h"
#include "http.h"

#define LLM_MAX_TOOL_CALLS  4
#define LLM_FINISH_NONE     0
#define LLM_FINISH_STOP     1
#define LLM_FINISH_TOOL     2
#define LLM_FINISH_LENGTH   3

typedef struct {
    int        index;
    char       id[64];
    char       name[64];
    ddsh_str_t args;        /* accumulated JSON argument string */
} llm_tool_call_t;

typedef struct {
    ddsh_str_t      content;            /* accumulated text response */
    llm_tool_call_t tool_calls[LLM_MAX_TOOL_CALLS];
    int             num_tool_calls;
    int             finish_reason;
} llm_response_t;

void llm_response_init(llm_response_t *r);
void llm_response_free(llm_response_t *r);

/* Build an OpenAI-style JSON request body into out.
 * include_tools: whether to include tool definitions in the request.
 * Returns 0 on success, -1 on error. */
int  llm_build_request(ddsh_str_t *out, int stream, int include_tools);

/* Stream a response from the LLM, printing content to stdout.
 * Fills in r with the complete response (for tool calls etc.).
 * Returns 0 on success, -1 on error. */
int  llm_stream_response(http_conn_t *c, llm_response_t *r);

/* Full round-trip: build request, send, stream response.
 * This is the high-level entry point called from ddsh_llm_query(). */
int  llm_query(const char *user_input);

/* Send a minimal two-message request (system + user) without touching g_ctx.
 * Non-streaming. Appends the response text into out.
 * Returns 0 on success, -1 on error. */
int  llm_simple_query(const char *system_prompt, const char *user_msg,
                      ddsh_str_t *out);

#endif /* DDSH_LLM_H */
