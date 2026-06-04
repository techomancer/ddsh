#include "compat.h"
#include "context.h"

#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>

llm_ctx_t g_ctx;

#define CTX_COMPACT_THRESHOLD (96 * 1024)

static const char *role_name(int role)
{
    switch (role) {
    case LLM_ROLE_SYSTEM:    return "system";
    case LLM_ROLE_USER:      return "user";
    case LLM_ROLE_ASSISTANT: return "assistant";
    case LLM_ROLE_TOOL:      return "tool";
    default:                 return "user";
    }
}

/* JSON-escape src into out */
static int json_escape(ddsh_str_t *out, const char *src, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)src[i];
        switch (c) {
        case '"':  if (str_appendz(out, "\\\"") < 0) return -1; break;
        case '\\': if (str_appendz(out, "\\\\") < 0) return -1; break;
        case '\n': if (str_appendz(out, "\\n")  < 0) return -1; break;
        case '\r': if (str_appendz(out, "\\r")  < 0) return -1; break;
        case '\t': if (str_appendz(out, "\\t")  < 0) return -1; break;
        default:
            if (c < 0x20) {
                char esc[8];
                snprintf(esc, sizeof(esc), "\\u%04x", c);
                if (str_appendz(out, esc) < 0) return -1;
            } else {
                if (str_appendc(out, (char)c) < 0) return -1;
            }
            break;
        }
    }
    return 0;
}

void ddsh_ctx_init(void)
{
    int i;
    memset(&g_ctx, 0, sizeof(g_ctx));
    for (i = 0; i < LLM_MAX_MSGS; i++)
        str_init(&g_ctx.msgs[i].content);
}

static void free_msg(llm_msg_t *m)
{
    str_free(&m->content);
    free(m->tool_call_id);
    free(m->tool_name);
    m->tool_call_id = NULL;
    m->tool_name    = NULL;
}

void ddsh_ctx_free(void)
{
    int i;
    for (i = 0; i < LLM_MAX_MSGS; i++)
        free_msg(&g_ctx.msgs[i]);
    g_ctx.nmsg        = 0;
    g_ctx.total_bytes = 0;
}

int ddsh_ctx_append(int role, const char *text, int len)
{
    llm_msg_t *m;

    if (g_ctx.nmsg >= LLM_MAX_MSGS) {
        /* Must compact before we can add more */
        ddsh_ctx_compact();
        if (g_ctx.nmsg >= LLM_MAX_MSGS)
            return -1;
    }

    m = &g_ctx.msgs[g_ctx.nmsg];
    m->role         = role;
    m->tool_call_id = NULL;
    m->tool_name    = NULL;
    str_init(&m->content);

    if (str_append(&m->content, text, len) < 0)
        return -1;

    g_ctx.nmsg++;
    g_ctx.total_bytes += len;

    if (g_ctx.total_bytes > CTX_COMPACT_THRESHOLD)
        ddsh_ctx_compact();

    return 0;
}

int ddsh_ctx_serialize(ddsh_str_t *out)
{
    int i;

    if (str_appendz(out, "[") < 0)
        return -1;

    for (i = 0; i < g_ctx.nmsg; i++) {
        llm_msg_t *m = &g_ctx.msgs[i];

        if (i > 0 && str_appendz(out, ",") < 0)
            return -1;

        if (str_appendf(out, "{\"role\":\"%s\",\"content\":\"",
                        role_name(m->role)) < 0)
            return -1;

        if (json_escape(out, str_cstr(&m->content), m->content.len) < 0)
            return -1;

        if (str_appendz(out, "\"}") < 0)
            return -1;
    }

    return str_appendz(out, "]");
}

void ddsh_ctx_show(void)
{
    char buf[128];
    snprintf(buf, sizeof(buf),
             "[ddsh] context: %d messages, %d bytes\n",
             g_ctx.nmsg, g_ctx.total_bytes);
    write(2, buf, strlen(buf));
}

void ddsh_ctx_clear(void)
{
    int i;
    /* Keep the system message (index 0) if present */
    int keep = (g_ctx.nmsg > 0 && g_ctx.msgs[0].role == LLM_ROLE_SYSTEM) ? 1 : 0;

    for (i = keep; i < g_ctx.nmsg; i++)
        free_msg(&g_ctx.msgs[i]);

    if (keep) {
        g_ctx.total_bytes = g_ctx.msgs[0].content.len;
        g_ctx.nmsg        = 1;
    } else {
        g_ctx.total_bytes = 0;
        g_ctx.nmsg        = 0;
    }
}

void ddsh_ctx_compact(void)
{
    /* Stub: for now just clear old messages beyond the system prompt.
     * Full LLM-based compaction is wired in after llm.c is complete. */
    ddsh_ctx_clear();
    write(2, "[ddsh] context compacted\n", 25);
}
