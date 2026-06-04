#include "compat.h"
#include "llm.h"
#include "context.h"
#include "tools.h"

/* jsmn — include implementation once here */
#define JSMN_STATIC
#include "jsmn.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

/* dash */
#include "shell.h"
#include "var.h"

#define JSMN_TOKENS  256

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
    if (len >= outsz)
        len = outsz - 1;
    memcpy(out, js + t->start, len);
    out[len] = '\0';
    return len;
}

/* Find value token for a key at the same object depth (shallow search).
 * Returns token index of the value, or -1 if not found.
 * start: index of the first token inside the object (past the '{' token). */
static int find_key(const char *js, jsmntok_t *toks, int ntoks, int start, const char *key)
{
    int i;
    for (i = start; i < ntoks - 1; i++) {
        if (jsmn_eq(js, &toks[i], key))
            return i + 1;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Parse one SSE data line                                              */
/* ------------------------------------------------------------------ */

/*
 * Returns 1 if content was appended to r, 0 if done/no content, -1 on error.
 */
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

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, data, strlen(data), toks, JSMN_TOKENS);
    if (ntoks < 1)
        return 0;

    /* choices[0].delta.content */
    choices = find_key(data, toks, ntoks, 1, "choices");
    if (choices < 0)
        return 0;

    /* choices value should be an array; first element starts at choices+1+1 */
    if (toks[choices].type != JSMN_ARRAY || toks[choices].size < 1)
        return 0;

    delta = find_key(data, toks, ntoks, choices + 2, "delta");
    if (delta < 0)
        return 0;

    content_tok = find_key(data, toks, ntoks, delta + 1, "content");
    if (content_tok >= 0 && toks[content_tok].type == JSMN_STRING) {
        int len = toks[content_tok].end - toks[content_tok].start;
        if (len > 0) {
            str_append(&r->content, data + toks[content_tok].start, len);
            /* Print to stdout as it arrives */
            write(1, data + toks[content_tok].start, len);
            return 1;
        }
    }

    /* Tool calls */
    {
        int tool_calls_tok = find_key(data, toks, ntoks, delta + 1, "tool_calls");
        if (tool_calls_tok >= 0 && toks[tool_calls_tok].type == JSMN_ARRAY &&
            toks[tool_calls_tok].size > 0) {
            int tc_obj   = tool_calls_tok + 1;
            int idx_tok  = find_key(data, toks, ntoks, tc_obj + 1, "index");
            int idx      = 0;
            llm_tool_call_t *tc;

            if (idx_tok >= 0)
                idx = atoi(data + toks[idx_tok].start);

            if (idx < 0 || idx >= LLM_MAX_TOOL_CALLS)
                return 0;

            tc = &r->tool_calls[idx];
            if (idx >= r->num_tool_calls)
                r->num_tool_calls = idx + 1;

            /* id */
            {
                int id_tok = find_key(data, toks, ntoks, tc_obj + 1, "id");
                if (id_tok >= 0)
                    jsmn_str(data, &toks[id_tok], tc->id, sizeof(tc->id));
            }

            /* function.name and function.arguments */
            {
                int fn_tok   = find_key(data, toks, ntoks, tc_obj + 1, "function");
                if (fn_tok >= 0) {
                    int name_tok = find_key(data, toks, ntoks, fn_tok + 1, "name");
                    int args_tok = find_key(data, toks, ntoks, fn_tok + 1, "arguments");

                    if (name_tok >= 0)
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
        if (strcmp(tmp, "stop") == 0)
            r->finish_reason = LLM_FINISH_STOP;
        else if (strcmp(tmp, "tool_calls") == 0)
            r->finish_reason = LLM_FINISH_TOOL;
        else if (strcmp(tmp, "length") == 0)
            r->finish_reason = LLM_FINISH_LENGTH;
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

    str_appendf(out, "{\"model\":\"%s\",\"stream\":%s,\"messages\":%s",
                model ? model : "",
                stream ? "true" : "false",
                str_cstr(&messages));
    str_free(&messages);

    if (include_tools) {
        str_appendz(out, ",\"tools\":");
        tools_append_definitions(out);
    }

    str_appendz(out, "}");
    return 0;
}

/* ------------------------------------------------------------------ */
/* Stream response                                                      */
/* ------------------------------------------------------------------ */

int llm_stream_response(http_conn_t *c, llm_response_t *r)
{
    char line[4096];
    int  len;

    for (;;) {
        len = http_readline(c, line, sizeof(line));
        if (len < 0)
            break;

        if (strncmp(line, "data: ", 6) == 0) {
            parse_chunk(line + 6, r);
            if (r->finish_reason != LLM_FINISH_NONE)
                break;
        }
        /* skip "event:", "id:", blank lines */
    }

    /* Print a newline after streaming content */
    if (r->content.len > 0)
        write(1, "\n", 1);

    return 0;
}

/* ------------------------------------------------------------------ */
/* High-level query entry point                                         */
/* ------------------------------------------------------------------ */

/* Parse DDSH_ENDPOINT into host, port, path_prefix */
static void parse_endpoint(const char *endpoint,
                            char *host, int hsz,
                            int *port,
                            char *prefix, int psz)
{
    const char *p = endpoint;

    /* Skip http:// or https:// */
    if (strncmp(p, "http://", 7) == 0)
        p += 7;
    else if (strncmp(p, "https://", 8) == 0)
        p += 8;

    /* host[:port][/prefix] */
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

        if (hostlen >= hsz)
            hostlen = hsz - 1;
        memcpy(host, p, hostlen);
        host[hostlen] = '\0';

        if (slash) {
            /* Strip port from slash calculation if colon came before slash */
            const char *pstart = slash;
            /* Find the end of the port number if colon < slash */
            if (colon && colon < slash) {
                /* port number ends at slash */
            }
            strncpy(prefix, pstart, psz - 1);
            prefix[psz - 1] = '\0';
            /* Remove trailing slash */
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

int llm_query(const char *user_input)
{
    const char *endpoint;
    const char *apikey;
    char host[256];
    char prefix[128];
    char path[256];
    int  port;
    ddsh_str_t body;
    ddsh_str_t extra_hdrs;
    http_conn_t conn;
    llm_response_t resp;
    int status;
    int ret = -1;

    endpoint = lookupvar("DDSH_ENDPOINT");
    if (!endpoint || !*endpoint)
        endpoint = "http://" DDSH_DEFAULT_ENDPOINT_HOST ":"
                   /* stringify the port macro */
                   "1234/v1";

    parse_endpoint(endpoint, host, sizeof(host), &port, prefix, sizeof(prefix));
    snprintf(path, sizeof(path), "%s/chat/completions",
             prefix[0] ? prefix : "");

    /* Append user input to context */
    if (ddsh_ctx_append(LLM_ROLE_USER, user_input, (int)strlen(user_input)) < 0)
        return -1;

    /* Build request */
    str_init(&body);
    str_init(&extra_hdrs);
    http_init(&conn);
    llm_response_init(&resp);

    if (llm_build_request(&body, 1, 1) < 0)
        goto cleanup;

    /* Auth header if key is set */
    apikey = lookupvar("DDSH_API_KEY");
    if (apikey && *apikey)
        str_appendf(&extra_hdrs, "Authorization: Bearer %s\r\n", apikey);

    if (http_connect(&conn, host, port) < 0) {
        write(2, "[ddsh] cannot connect to LLM endpoint\n", 38);
        goto cleanup;
    }

    strncpy(conn.host, host, sizeof(conn.host) - 1);
    conn.port = port;

    if (http_post(&conn, path, str_cstr(&extra_hdrs),
                  str_cstr(&body), body.len) < 0) {
        write(2, "[ddsh] HTTP POST failed\n", 24);
        goto cleanup;
    }

    status = http_read_status(&conn);
    if (status != 200) {
        char errbuf[64];
        snprintf(errbuf, sizeof(errbuf), "[ddsh] HTTP %d\n", status);
        write(2, errbuf, strlen(errbuf));
        goto cleanup;
    }

    if (http_skip_headers(&conn) < 0)
        goto cleanup;

    /* Stream response to terminal */
    llm_stream_response(&conn, &resp);

    /* Append assistant response to context */
    if (resp.content.len > 0)
        ddsh_ctx_append(LLM_ROLE_ASSISTANT,
                        str_cstr(&resp.content), resp.content.len);

    ret = 0;

cleanup:
    str_free(&body);
    str_free(&extra_hdrs);
    http_disconnect(&conn);
    http_free(&conn);
    llm_response_free(&resp);
    return ret;
}
