#include "compat.h"
#include "llm.h"
#include "context.h"
#include "tools.h"
#include "debug.h"

#define JSMN_STATIC
#include "jsmn.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

#include "shell.h"
#include "var.h"

#define JSMN_TOKENS  1024

/* Maximum tool-call round-trips per user query */
#define LLM_MAX_ROUNDS 32

/* ------------------------------------------------------------------ */
/* Response struct lifecycle                                            */
/* ------------------------------------------------------------------ */

void llm_response_init(llm_response_t *r)
{
    int i;
    str_init(&r->content);
    for (i = 0; i < LLM_MAX_TOOL_CALLS; i++) {
        r->tool_calls[i].id[0]   = '\0';
        r->tool_calls[i].name[0] = '\0';
        str_init(&r->tool_calls[i].args);
    }
    r->num_tool_calls = 0;
    r->finish_reason  = LLM_FINISH_NONE;
}

void llm_response_free(llm_response_t *r)
{
    int i;
    str_free(&r->content);
    for (i = 0; i < LLM_MAX_TOOL_CALLS; i++)
        str_free(&r->tool_calls[i].args);
}

/* ------------------------------------------------------------------ */
/* jsmn helpers                                                         */
/* ------------------------------------------------------------------ */

static int jsmn_eq(const char *js, jsmntok_t *t, const char *s)
{
    int len = t->end - t->start;
    return t->type == JSMN_STRING &&
           (int)strlen(s) == len &&
           strncmp(js + t->start, s, len) == 0;
}

static int jsmn_str(const char *js, jsmntok_t *t, char *out, int outsz)
{
    int len = t->end - t->start;
    if (len >= outsz) len = outsz - 1;
    if (len > 0) memcpy(out, js + t->start, len);
    out[len] = '\0';
    return len;
}

static int find_key(const char *js, jsmntok_t *toks, int ntoks,
                    int start, const char *key)
{
    int i;
    for (i = start; i < ntoks - 1; i++) {
        if (jsmn_eq(js, &toks[i], key))
            return i + 1;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Spinner                                                              */
/* ------------------------------------------------------------------ */

static const char spinner_chars[] = "/-\\|";
static int spinner_pos = 0;
static int spinner_active = 0;

static void spinner_tick(void)
{
    char buf[2];
    spinner_active = 1;
    buf[0] = '\r';
    buf[1] = spinner_chars[spinner_pos % 4];
    spinner_pos++;
    out_write(buf, 2);   /* stdout — same fd as content, so ordering is guaranteed */
}

static void spinner_clear(void)
{
    if (spinner_active) {
        out_write("\r \r", 3);
        spinner_active = 0;
        spinner_pos    = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Parse one SSE data line                                              */
/* ------------------------------------------------------------------ */

static int parse_chunk(const char *data, llm_response_t *r)
{
    jsmntok_t toks[JSMN_TOKENS];
    jsmn_parser p;
    int ntoks;
    int choices, delta, content_tok, finish_tok;
    char tmp[128];

    if (strcmp(data, "[DONE]") == 0) {
        r->finish_reason = LLM_FINISH_STOP;
        return 0;
    }

    ddsh_debug_write("chunk", data, (int)strlen(data));

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, data, strlen(data), toks, JSMN_TOKENS);
    if (ntoks < 1)
        return 0;

    choices = find_key(data, toks, ntoks, 1, "choices");

    /* Usage-only chunk: choices array is empty, contains token counts */
    if (choices >= 0 && toks[choices].type == JSMN_ARRAY &&
        toks[choices].size == 0) {
        int usage_tok = find_key(data, toks, ntoks, 1, "usage");
        if (usage_tok >= 0) {
            int pt = find_key(data, toks, ntoks, usage_tok + 1, "prompt_tokens");
            if (pt >= 0) {
                char tmp2[32];
                jsmn_str(data, &toks[pt], tmp2, sizeof(tmp2));
                g_ctx.prompt_tokens = atoi(tmp2);
            }
        }
        return 0;
    }

    if (choices < 0 || toks[choices].type != JSMN_ARRAY || toks[choices].size < 1)
        return 0;

    delta = find_key(data, toks, ntoks, choices + 2, "delta");
    if (delta < 0)
        return 0;

    /* Content delta */
    content_tok = find_key(data, toks, ntoks, delta + 1, "content");
    if (content_tok >= 0 && toks[content_tok].type == JSMN_STRING) {
        int len = toks[content_tok].end - toks[content_tok].start;
        if (len > 0) {
            /* Unescape JSON string in-place into a stack buffer before printing.
             * The raw token is JSON-encoded: \n is two bytes '\\' 'n', etc. */
            const char *src = data + toks[content_tok].start;
            char out[8192];
            int i, oi = 0;
            for (i = 0; i < len && oi < (int)sizeof(out) - 1; i++) {
                if (src[i] == '\\' && i + 1 < len) {
                    switch (src[++i]) {
                    case 'n':  out[oi++] = '\n'; break;
                    case 'r':  /* drop \r — terminal is Unix, \n suffices */ break;
                    case 't':  out[oi++] = '\t'; break;
                    case '"':  out[oi++] = '"';  break;
                    case '\\': out[oi++] = '\\'; break;
                    case '/':  out[oi++] = '/';  break;
                    default:   out[oi++] = '\\'; out[oi++] = src[i]; break;
                    }
                } else {
                    out[oi++] = src[i];
                }
            }
            spinner_clear();
            str_append(&r->content, out, oi);
            out_write(out, oi);
            return 1;
        }
    }

    /* Tool call deltas */
    {
        int tc_tok = find_key(data, toks, ntoks, delta + 1, "tool_calls");
        if (tc_tok >= 0 && toks[tc_tok].type == JSMN_ARRAY && toks[tc_tok].size > 0) {
            int tc_obj  = tc_tok + 1;
            int idx_tok = find_key(data, toks, ntoks, tc_obj + 1, "index");
            int idx     = 0;
            llm_tool_call_t *tc;

            if (idx_tok >= 0)
                idx = atoi(data + toks[idx_tok].start);
            if (idx < 0 || idx >= LLM_MAX_TOOL_CALLS)
                return 0;

            tc = &r->tool_calls[idx];
            if (idx >= r->num_tool_calls)
                r->num_tool_calls = idx + 1;

            {
                int id_tok = find_key(data, toks, ntoks, tc_obj + 1, "id");
                if (id_tok >= 0)
                    jsmn_str(data, &toks[id_tok], tc->id, sizeof(tc->id));
            }
            {
                int fn_tok = find_key(data, toks, ntoks, tc_obj + 1, "function");
                if (fn_tok >= 0) {
                    int name_tok = find_key(data, toks, ntoks, fn_tok + 1, "name");
                    int args_tok = find_key(data, toks, ntoks, fn_tok + 1, "arguments");

                    if (name_tok >= 0 &&
                        toks[name_tok].type == JSMN_STRING &&
                        tc->name[0] == '\0')  /* only set once — name arrives in first chunk */
                        jsmn_str(data, &toks[name_tok], tc->name, sizeof(tc->name));
                    if (args_tok >= 0 && toks[args_tok].type == JSMN_STRING) {
                        int alen = toks[args_tok].end - toks[args_tok].start;
                        str_append(&tc->args, data + toks[args_tok].start, alen);
                    }
                }
            }
        }
    }

    /* finish_reason */
    finish_tok = find_key(data, toks, ntoks, choices + 2, "finish_reason");
    if (finish_tok >= 0 && toks[finish_tok].type == JSMN_STRING) {
        jsmn_str(data, &toks[finish_tok], tmp, sizeof(tmp));
        if      (strcmp(tmp, "stop")       == 0) r->finish_reason = LLM_FINISH_STOP;
        else if (strcmp(tmp, "tool_calls") == 0) r->finish_reason = LLM_FINISH_TOOL;
        else if (strcmp(tmp, "length")     == 0) r->finish_reason = LLM_FINISH_LENGTH;
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* Build request JSON                                                   */
/* ------------------------------------------------------------------ */

int llm_build_request(ddsh_str_t *out, int stream, int include_tools)
{
    const char *model = lookupvar("DDSH_MODEL");
    ddsh_str_t messages;

    str_init(&messages);
    if (ddsh_ctx_serialize(&messages) < 0) {
        str_free(&messages);
        return -1;
    }

    str_appendf(out, "{\"model\":\"%s\",\"stream\":%s",
                model ? model : "",
                stream ? "true" : "false");

    if (stream)
        str_appendz(out, ",\"stream_options\":{\"include_usage\":true}");

    str_appendf(out, ",\"messages\":%s", str_cstr(&messages));
    str_free(&messages);

    if (include_tools) {
        str_appendz(out, ",\"tools\":");
        tools_append_definitions(out);
    }

    str_appendz(out, "}");

    ddsh_debug_write("request", str_cstr(out), out->len);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Stream response                                                      */
/* ------------------------------------------------------------------ */

int llm_stream_response(http_conn_t *c, llm_response_t *r)
{
    char line[8192];
    int  len;
    int  content_started = 0;

    spinner_active = 1;
    spinner_pos    = 0;
    spinner_tick();

    for (;;) {
        len = http_readline(c, line, sizeof(line));
        if (len < 0)
            break;

        if (strncmp(line, "data: ", 6) == 0) {
            int had_content = r->content.len;
            parse_chunk(line + 6, r);
            /* Once first content token arrives, kill spinner permanently */
            if (!content_started && r->content.len > had_content) {
                content_started = 1;
                /* spinner_clear already called inside parse_chunk */
            }
            if (r->finish_reason != LLM_FINISH_NONE)
                break;
        } else if (!content_started) {
            /* Still waiting for first token — tick spinner on non-data lines */
            spinner_tick();
        }
    }

    spinner_clear();

    if (r->content.len > 0)
        out_write("\n", 1);

    if (r->num_tool_calls > 0 && ddsh_debug_log) {
        int i;
        for (i = 0; i < r->num_tool_calls; i++) {
            char tag[128];
            snprintf(tag, sizeof(tag), "tool_call[%d] %s",
                     i, r->tool_calls[i].name);
            ddsh_debug_write(tag,
                             str_cstr(&r->tool_calls[i].args),
                             r->tool_calls[i].args.len);
        }
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* Endpoint parser                                                      */
/* ------------------------------------------------------------------ */

static void parse_endpoint(const char *endpoint,
                            char *host, int hsz,
                            int *port,
                            char *prefix, int psz)
{
    const char *p = endpoint;

    if      (strncmp(p, "http://",  7) == 0) p += 7;
    else if (strncmp(p, "https://", 8) == 0) p += 8;

    {
        const char *slash = strchr(p, '/');
        const char *colon = strchr(p, ':');
        int hostlen;

        if (colon && (!slash || colon < slash)) {
            hostlen = (int)(colon - p);
            *port   = atoi(colon + 1);
        } else if (slash) {
            hostlen = (int)(slash - p);
            *port   = 80;
        } else {
            hostlen = (int)strlen(p);
            *port   = 80;
            slash   = NULL;
        }

        if (hostlen >= hsz) hostlen = hsz - 1;
        if (hostlen > 0) memcpy(host, p, hostlen);
        host[hostlen] = '\0';

        if (slash) {
            strncpy(prefix, slash, psz - 1);
            prefix[psz - 1] = '\0';
            {
                int pl = (int)strlen(prefix);
                if (pl > 1 && prefix[pl-1] == '/')
                    prefix[pl-1] = '\0';
            }
        } else {
            prefix[0] = '\0';
        }
    }
}

/* ------------------------------------------------------------------ */
/* Simple one-shot query (no g_ctx, no tools, non-streaming)           */
/* ------------------------------------------------------------------ */

int llm_simple_query(const char *system_prompt, const char *user_msg,
                     ddsh_str_t *out)
{
    const char *endpoint, *apikey;
    char host[256], prefix[128], path[256];
    int  port, status;
    ddsh_str_t body, extra_hdrs, resp_body;
    http_conn_t conn;
    int ret = -1;

    endpoint = lookupvar("DDSH_ENDPOINT");
    if (!endpoint || !*endpoint)
        endpoint = "http://" DDSH_DEFAULT_ENDPOINT_HOST ":1234/v1";

    parse_endpoint(endpoint, host, sizeof(host), &port, prefix, sizeof(prefix));
    snprintf(path, sizeof(path), "%s/chat/completions",
             prefix[0] ? prefix : "");

    str_init(&body);
    str_init(&extra_hdrs);
    str_init(&resp_body);
    http_init(&conn);

    /* Build minimal request: system + user, no tools, no stream */
    {
        const char *model = lookupvar("DDSH_MODEL");
        str_appendf(&body,
            "{\"model\":\"%s\",\"stream\":false,\"messages\":["
            "{\"role\":\"system\",\"content\":\"",
            model ? model : "");
        /* inline json-escape system prompt */
        {
            const char *c;
            for (c = system_prompt; *c; c++) {
                if      (*c == '"')  str_appendz(&body, "\\\"");
                else if (*c == '\\') str_appendz(&body, "\\\\");
                else if (*c == '\n') str_appendz(&body, "\\n");
                else                 str_appendc(&body, *c);
            }
        }
        str_appendz(&body, "\"},{\"role\":\"user\",\"content\":\"");
        {
            const char *c;
            for (c = user_msg; *c; c++) {
                if      (*c == '"')  str_appendz(&body, "\\\"");
                else if (*c == '\\') str_appendz(&body, "\\\\");
                else if (*c == '\n') str_appendz(&body, "\\n");
                else                 str_appendc(&body, *c);
            }
        }
        str_appendz(&body, "\"}]}");
    }

    ddsh_debug_write("audit_request", str_cstr(&body), body.len);

    apikey = lookupvar("DDSH_API_KEY");
    if (apikey && *apikey)
        str_appendf(&extra_hdrs, "Authorization: Bearer %s\r\n", apikey);

    if (http_connect(&conn, host, port) < 0)
        goto cleanup;

    memcpy(conn.host, host, sizeof(conn.host) - 1);
    conn.host[sizeof(conn.host) - 1] = '\0';
    conn.port = port;

    if (http_post(&conn, path, str_cstr(&extra_hdrs),
                  str_cstr(&body), body.len) < 0)
        goto cleanup;

    status = http_read_status(&conn);
    if (status != 200)
        goto cleanup;

    if (http_skip_headers(&conn) < 0)
        goto cleanup;

    if (http_read_body(&conn, &resp_body) < 0)
        goto cleanup;

    ddsh_debug_write("audit_response", str_cstr(&resp_body), resp_body.len);

    /* Extract choices[0].message.content.
     * Avoid jsmn here — the response may contain large reasoning_content
     * fields that exhaust a fixed token array.  Instead find "content":"
     * after the "message" key, then scan to the closing unescaped quote. */
    {
        const char *body = str_cstr(&resp_body);
        const char *p;
        const char *val_start;

        /* Find "message" then "content" after it, skipping "reasoning_content" */
        p = strstr(body, "\"message\"");
        if (!p) goto cleanup;
        /* Find "content": after message — must come before reasoning_content */
        {
            const char *c1 = strstr(p, "\"content\"");
            const char *c2 = strstr(p, "\"reasoning_content\"");
            /* Use c1 only if it exists and comes before reasoning_content */
            if (!c1) goto cleanup;
            if (c2 && c2 < c1) {
                /* content appears after reasoning_content — find next "content" */
                c1 = strstr(c2 + 1, "\"content\"");
                if (!c1) goto cleanup;
            }
            p = c1;
        }
        /* Skip past "content": " */
        p = strchr(p + 9, ':');
        if (!p) goto cleanup;
        p++;
        while (*p == ' ') p++;
        if (*p != '"') goto cleanup;
        val_start = ++p;

        /* Scan to closing unescaped quote, decoding as we go */
        while (*p && !(*p == '"' && *(p-1) != '\\')) {
            if (*p == '\\' && *(p+1)) {
                p++;
                switch (*p) {
                case 'n':  str_appendc(out, '\n'); break;
                case 'r':  break;
                case 't':  str_appendc(out, '\t'); break;
                case '"':  str_appendc(out, '"');  break;
                case '\\': str_appendc(out, '\\'); break;
                default:   str_appendc(out, '\\'); str_appendc(out, *p); break;
                }
            } else {
                str_appendc(out, *p);
            }
            p++;
        }
        (void)val_start;
        ret = 0;
    }

cleanup:
    str_free(&body);
    str_free(&extra_hdrs);
    str_free(&resp_body);
    http_disconnect(&conn);
    http_free(&conn);
    return ret;
}

/* ------------------------------------------------------------------ */
/* Tool dispatch: execute tool calls, append results to context        */
/* ------------------------------------------------------------------ */

static void dispatch_tool_calls(llm_response_t *r)
{
    int i;

    /* Build one assistant turn listing all tool calls the model made.
     * This anchors the model's memory: it sees itself calling the tools
     * before it sees the results, so it doesn't repeat them. */
    {
        ddsh_str_t aturn;
        str_init(&aturn);
        if (r->content.len > 0) {
            str_append(&aturn, str_cstr(&r->content), r->content.len);
            str_appendc(&aturn, '\n');
        }
        for (i = 0; i < r->num_tool_calls; i++) {
            if (r->tool_calls[i].name[0])
                str_appendf(&aturn, "I called tool: %s", r->tool_calls[i].name);
        }
        if (aturn.len > 0)
            ddsh_ctx_append(LLM_ROLE_ASSISTANT, str_cstr(&aturn), aturn.len);
        str_free(&aturn);
    }

    for (i = 0; i < r->num_tool_calls; i++) {
        llm_tool_call_t *tc = &r->tool_calls[i];
        ddsh_str_t result, msg;

        if (!tc->name[0])
            continue;

        /* Decode args from raw SSE JSON encoding before anything else */
        {
            ddsh_str_t decoded_args;
            const char *src = str_cstr(&tc->args);
            int slen = tc->args.len;
            int si;
            str_init(&decoded_args);
            for (si = 0; si < slen; si++) {
                char c = src[si];
                if (c == '\\' && si + 1 < slen) {
                    switch (src[++si]) {
                    case '"':  str_appendc(&decoded_args, '"');  break;
                    case '\\': str_appendc(&decoded_args, '\\'); break;
                    case 'n':  str_appendc(&decoded_args, '\n'); break;
                    case 'r':  /* drop */                        break;
                    case 't':  str_appendc(&decoded_args, '\t'); break;
                    default:   str_appendc(&decoded_args, '\\');
                               str_appendc(&decoded_args, src[si]); break;
                    }
                } else {
                    str_appendc(&decoded_args, c);
                }
            }

            spinner_clear();

            /* Validate tool name — skip unknown tools with a clear message */
            if (!tools_lookup(tc->name)) {
                tty_puts("[ddsh] unknown tool: ");
                tty_puts(tc->name);
                tty_puts(" (args: ");
                tty_puts(str_cstr(&decoded_args));
                tty_puts(")\n");
                str_free(&decoded_args);
                /* Tell model the tool doesn't exist */
                str_init(&result);
                str_appendf(&result, "error: tool \"%s\" does not exist. "
                            "Available tools: run_exec, run_builtin, get_env, "
                            "set_env, read_file, write_file, str_replace, "
                            "list_directory, get_cwd, set_cwd, get_system_info",
                            tc->name);
                ddsh_debug_write("tool_result", str_cstr(&result), result.len);
                str_init(&msg);
                str_appendf(&msg, "Tool result for %s:\n%s", tc->name, str_cstr(&result));
                ddsh_ctx_append(LLM_ROLE_USER, str_cstr(&msg), msg.len);
                str_free(&result);
                str_free(&msg);
                continue;
            }

            tty_puts("[ddsh] tool: ");
            tty_puts(tc->name);
            tty_puts(": ");
            tty_puts(str_cstr(&decoded_args));
            tty_puts("\n");

            str_init(&result);
            tools_dispatch(tc->name, str_cstr(&decoded_args), &result);
            str_free(&decoded_args);
        }
        ddsh_debug_write("tool_result", str_cstr(&result), result.len);

        /* Print tool output to terminal so the user can see it */
        if (result.len > 0) {
            tty_puts("[ddsh] output:\n");
            tty_write(str_cstr(&result), result.len);
            if (str_cstr(&result)[result.len - 1] != '\n')
                tty_puts("\n");
        }

        /* Feed result back labelled so model knows which tool produced it */
        str_init(&msg);
        str_appendf(&msg, "Tool result for %s:\n%s", tc->name, str_cstr(&result));
        ddsh_ctx_append(LLM_ROLE_USER, str_cstr(&msg), msg.len);

        str_free(&result);
        str_free(&msg);
    }
}

/* ------------------------------------------------------------------ */
/* High-level query entry point                                         */
/* ------------------------------------------------------------------ */

int llm_query(const char *user_input)
{
    const char *endpoint, *apikey;
    char host[256], prefix[128], path[256];
    int  port;
    ddsh_str_t body, extra_hdrs;
    http_conn_t conn;
    int ret  = -1;
    int round = 0;

    endpoint = lookupvar("DDSH_ENDPOINT");
    if (!endpoint || !*endpoint)
        endpoint = "http://" DDSH_DEFAULT_ENDPOINT_HOST ":1234/v1";

    parse_endpoint(endpoint, host, sizeof(host), &port, prefix, sizeof(prefix));
    snprintf(path, sizeof(path), "%s/chat/completions",
             prefix[0] ? prefix : "");

    /* Append user turn to context */
    if (ddsh_ctx_append(LLM_ROLE_USER, user_input, (int)strlen(user_input)) < 0)
        return -1;

    apikey = lookupvar("DDSH_API_KEY");

    http_init(&conn);
    str_init(&extra_hdrs);
    if (apikey && *apikey)
        str_appendf(&extra_hdrs, "Authorization: Bearer %s\r\n", apikey);

    /* Tool dispatch loop: send request, execute tool calls, repeat */
    for (round = 0; round < LLM_MAX_ROUNDS; round++) {
        llm_response_t resp;
        int status;

        str_init(&body);
        llm_response_init(&resp);

        if (llm_build_request(&body, 1, 1) < 0) {
            str_free(&body);
            goto cleanup;
        }

        if (http_connect(&conn, host, port) < 0) {
            spinner_clear();
            tty_puts("[ddsh] cannot connect to LLM endpoint\n");
            str_free(&body);
            llm_response_free(&resp);
            goto cleanup;
        }
        memcpy(conn.host, host, sizeof(conn.host) - 1);
        conn.host[sizeof(conn.host) - 1] = '\0';
        conn.port = port;

        if (http_post(&conn, path, str_cstr(&extra_hdrs),
                      str_cstr(&body), body.len) < 0) {
            spinner_clear();
            tty_puts("[ddsh] HTTP POST failed\n");
            str_free(&body);
            llm_response_free(&resp);
            goto cleanup;
        }
        str_free(&body);

        status = http_read_status(&conn);
        if (status != 200) {
            char errbuf[64];
            spinner_clear();
            snprintf(errbuf, sizeof(errbuf), "[ddsh] HTTP %d\n", status);
            tty_puts(errbuf);
            llm_response_free(&resp);
            goto cleanup;
        }

        if (http_skip_headers(&conn) < 0) {
            llm_response_free(&resp);
            goto cleanup;
        }

        llm_stream_response(&conn, &resp);
        http_disconnect(&conn);

        if (resp.finish_reason == LLM_FINISH_TOOL && resp.num_tool_calls > 0) {
            dispatch_tool_calls(&resp);
            llm_response_free(&resp);
            /* Loop: send context (now including tool results) back to model */
            continue;
        }

        /* Normal stop or length — append final assistant response to context */
        if (resp.content.len > 0)
            ddsh_ctx_append(LLM_ROLE_ASSISTANT,
                            str_cstr(&resp.content), resp.content.len);

        llm_response_free(&resp);
        ret = 0;
        goto cleanup;
    }

    tty_puts("[ddsh] tool call limit reached\n");

cleanup:
    str_free(&extra_hdrs);
    http_disconnect(&conn);
    http_free(&conn);
    return ret;
}
