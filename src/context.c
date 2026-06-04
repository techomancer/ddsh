#include "compat.h"
#include "context.h"
#include "debug.h"

#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>

/* llm.h included after context.h to avoid circular dependency —
 * llm_simple_query is only called from ddsh_ctx_compact() */
#include "llm.h"
#include "var.h"

llm_ctx_t g_ctx;

static const char *compact_system_prompt =
    "You are a conversation summarizer. Summarize the following conversation "
    "history as concisely as possible, preserving all key facts, decisions, "
    "file contents written, commands run and their output, and any important "
    "context the assistant will need to continue helping the user. "
    "Output only the summary, no preamble.";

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

int ddsh_ctx_limit(void)
{
    const char *v = lookupvar("DDSH_CTX_LIMIT");
    if (v && *v) {
        int n = atoi(v);
        if (n > 0) return n;
    }
    return LLM_CTX_LIMIT_DEFAULT;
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
    g_ctx.nmsg          = 0;
    g_ctx.total_bytes   = 0;
    g_ctx.prompt_tokens = 0;
}

int ddsh_ctx_append(int role, const char *text, int len)
{
    llm_msg_t *m;

    if (g_ctx.nmsg >= LLM_MAX_MSGS) {
        ddsh_ctx_compact();
        if (g_ctx.nmsg >= LLM_MAX_MSGS)
            return -1;
    }

    m               = &g_ctx.msgs[g_ctx.nmsg];
    m->role         = role;
    m->tool_call_id = NULL;
    m->tool_name    = NULL;
    str_init(&m->content);

    if (str_append(&m->content, text, len) < 0)
        return -1;

    g_ctx.nmsg++;
    g_ctx.total_bytes += len;

    /* Token-based compaction check — only when we have a real count */
    if (g_ctx.prompt_tokens > 0 &&
        g_ctx.prompt_tokens > ddsh_ctx_limit())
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
    char buf[256];
    if (g_ctx.prompt_tokens > 0) {
        snprintf(buf, sizeof(buf),
                 "[ddsh] context: %d messages, %d tokens / %d limit, %d bytes\n",
                 g_ctx.nmsg, g_ctx.prompt_tokens,
                 ddsh_ctx_limit(), g_ctx.total_bytes);
    } else {
        snprintf(buf, sizeof(buf),
                 "[ddsh] context: %d messages, %d bytes (token count pending)\n",
                 g_ctx.nmsg, g_ctx.total_bytes);
    }
    tty_puts(buf);
}

void ddsh_ctx_clear(void)
{
    int i;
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
    g_ctx.prompt_tokens = 0;
}

void ddsh_ctx_compact(void)
{
    ddsh_str_t history, summary;
    int i;
    int keep = (g_ctx.nmsg > 0 && g_ctx.msgs[0].role == LLM_ROLE_SYSTEM) ? 1 : 0;

    /* Need at least something beyond the system message to summarize */
    if (g_ctx.nmsg <= keep) {
        tty_puts("[ddsh] context: nothing to compact\n");
        return;
    }

    tty_puts("[ddsh] compacting context...\n");

    /* Build plain-text history of all non-system messages */
    str_init(&history);
    for (i = keep; i < g_ctx.nmsg; i++) {
        llm_msg_t *m = &g_ctx.msgs[i];
        str_appendz(&history, role_name(m->role));
        str_appendz(&history, ": ");
        str_append(&history, str_cstr(&m->content), m->content.len);
        str_appendc(&history, '\n');
    }

    str_init(&summary);
    if (llm_simple_query(compact_system_prompt,
                         str_cstr(&history), &summary) < 0 ||
        summary.len == 0) {
        tty_puts("[ddsh] compaction failed, clearing instead\n");
        str_free(&history);
        str_free(&summary);
        ddsh_ctx_clear();
        return;
    }

    str_free(&history);

    /* Replace context: keep system msg, add summary as assistant message */
    for (i = keep; i < g_ctx.nmsg; i++)
        free_msg(&g_ctx.msgs[i]);

    g_ctx.nmsg          = keep;
    g_ctx.total_bytes   = keep ? g_ctx.msgs[0].content.len : 0;
    g_ctx.prompt_tokens = 0;

    {
        ddsh_str_t notice;
        str_init(&notice);
        str_appendz(&notice, "[conversation summary]\n");
        str_append(&notice, str_cstr(&summary), summary.len);
        ddsh_ctx_append(LLM_ROLE_ASSISTANT, str_cstr(&notice), notice.len);
        str_free(&notice);
    }
    str_free(&summary);

    tty_puts("[ddsh] context compacted\n");
}

void ddsh_ctx_dump(const char *path)
{
    ddsh_str_t json;
    FILE *f;

    str_init(&json);
    if (ddsh_ctx_serialize(&json) < 0) {
        tty_puts("[ddsh] ctx dump: serialize failed\n");
        str_free(&json);
        return;
    }

    f = fopen(path, "w");
    if (!f) {
        tty_puts("[ddsh] ctx dump: cannot open file\n");
        str_free(&json);
        return;
    }

    fwrite(str_cstr(&json), 1, json.len, f);
    fputc('\n', f);
    fclose(f);
    str_free(&json);

    tty_puts("[ddsh] context dumped to ");
    tty_puts(path);
    tty_puts("\n");
}
