#include "compat.h"
#include "tools.h"
#include "context.h"
#include "capture.h"

/* jsmn — include full implementation (static, file-local) */
#define JSMN_STATIC
#include "jsmn.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

/* dash */
#include "shell.h"
#include "var.h"
#include "eval.h"
#include "error.h"

#define TOOLS_JSMN_TOKENS 64

static int jsmn_str_val(const char *js, jsmntok_t *t, char *out, int outsz)
{
    int len = t->end - t->start;
    if (len >= outsz)
        len = outsz - 1;
    memcpy(out, js + t->start, len);
    out[len] = '\0';
    return len;
}

static int jsmn_find_key(const char *js, jsmntok_t *toks, int ntoks, int start, const char *key)
{
    int i;
    int klen = (int)strlen(key);
    for (i = start; i < ntoks - 1; i++) {
        int tlen = toks[i].end - toks[i].start;
        if (toks[i].type == JSMN_STRING && tlen == klen &&
            strncmp(js + toks[i].start, key, klen) == 0)
            return i + 1;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Tool: get_env                                                        */
/* ------------------------------------------------------------------ */

static int tool_get_env(const char *args_json, ddsh_str_t *result)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks;
    int name_tok;
    char name[256];
    const char *val;

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);
    if (ntoks < 1)
        return str_appendz(result, "{\"error\":\"invalid args\"}");

    name_tok = jsmn_find_key(args_json, toks, ntoks, 1, "name");
    if (name_tok < 0)
        return str_appendz(result, "{\"error\":\"missing name\"}");

    jsmn_str_val(args_json, &toks[name_tok], name, sizeof(name));

    val = lookupvar(name);
    if (!val)
        return str_appendz(result, "{\"value\":null}");

    str_appendz(result, "{\"value\":\"");
    /* Simple escaping */
    {
        const char *p2 = val;
        while (*p2) {
            if (*p2 == '"')      str_appendz(result, "\\\"");
            else if (*p2 == '\\') str_appendz(result, "\\\\");
            else if (*p2 == '\n') str_appendz(result, "\\n");
            else                  str_appendc(result, *p2);
            p2++;
        }
    }
    return str_appendz(result, "\"}");
}

/* ------------------------------------------------------------------ */
/* Tool: set_env                                                        */
/* ------------------------------------------------------------------ */

static int tool_set_env(const char *args_json, ddsh_str_t *result)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks;
    int name_tok, val_tok;
    char name[256];
    char value[4096];

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);
    if (ntoks < 1)
        return str_appendz(result, "{\"error\":\"invalid args\"}");

    name_tok = jsmn_find_key(args_json, toks, ntoks, 1, "name");
    val_tok  = jsmn_find_key(args_json, toks, ntoks, 1, "value");

    if (name_tok < 0 || val_tok < 0)
        return str_appendz(result, "{\"error\":\"missing name or value\"}");

    jsmn_str_val(args_json, &toks[name_tok], name,  sizeof(name));
    jsmn_str_val(args_json, &toks[val_tok],  value, sizeof(value));

    setvar(name, value, 0);
    return str_appendz(result, "{\"ok\":true}");
}

/* ------------------------------------------------------------------ */
/* Safety check (stub — full implementation after http/llm are tested) */
/* ------------------------------------------------------------------ */

static int safety_check(const char *cmd)
{
    /* For now: always ask user. Full LLM safety check comes in a later step. */
    char buf[8];
    ssize_t n;

    write(2, "[ddsh] run? ", 12);
    write(2, cmd, strlen(cmd));
    write(2, " [y/N] ", 7);

    n = read(0, buf, sizeof(buf) - 1);
    if (n <= 0)
        return 0;
    buf[n] = '\0';

    return (buf[0] == 'y' || buf[0] == 'Y');
}

/* ------------------------------------------------------------------ */
/* Tool: run_exec / run_builtin                                         */
/* ------------------------------------------------------------------ */

static int tool_run_cmd(const char *args_json, ddsh_str_t *result, int is_exec)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks;
    int cmd_tok;
    char cmd[4096];
    capture_t cap;
    struct jmploc jmploc;
    struct jmploc *old_handler;

    (void)is_exec;  /* distinction used only for safety prompt in future */

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);
    if (ntoks < 1)
        return str_appendz(result, "{\"error\":\"invalid args\"}");

    cmd_tok = jsmn_find_key(args_json, toks, ntoks, 1, "command");
    if (cmd_tok < 0)
        return str_appendz(result, "{\"error\":\"missing command\"}");

    jsmn_str_val(args_json, &toks[cmd_tok], cmd, sizeof(cmd));

    if (!safety_check(cmd))
        return str_appendz(result, "{\"error\":\"user declined\"}");

    capture_init(&cap);
    if (capture_begin(&cap) < 0)
        return str_appendz(result, "{\"error\":\"capture failed\"}");

    /* Run command with error recovery */
    old_handler = handler;
    if (setjmp(jmploc.loc)) {
        capture_end(&cap);
        handler = old_handler;
        str_appendz(result, "{\"error\":\"shell exception\"}");
        return 0;
    }
    handler = &jmploc;

    evalstring(cmd, 0);

    handler = old_handler;
    capture_end(&cap);

    /* Append captured output to context as a tool result */
    if (cap.buf.len > 0) {
        ddsh_ctx_append(LLM_ROLE_TOOL, str_cstr(&cap.buf), cap.buf.len);
        str_appendf(result, "{\"output\":\"%.*s\"}",
                    cap.buf.len > 256 ? 256 : cap.buf.len,
                    str_cstr(&cap.buf));
    } else {
        str_appendz(result, "{\"output\":\"\"}");
    }

    capture_free(&cap);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Public API                                                           */
/* ------------------------------------------------------------------ */

int tools_append_definitions(ddsh_str_t *out)
{
    return str_appendz(out,
        "["
        "{\"type\":\"function\",\"function\":{"
            "\"name\":\"get_env\","
            "\"description\":\"Get the value of a shell environment variable\","
            "\"parameters\":{\"type\":\"object\","
                "\"properties\":{\"name\":{\"type\":\"string\",\"description\":\"Variable name\"}},"
                "\"required\":[\"name\"]}}},"
        "{\"type\":\"function\",\"function\":{"
            "\"name\":\"set_env\","
            "\"description\":\"Set a shell environment variable\","
            "\"parameters\":{\"type\":\"object\","
                "\"properties\":{"
                    "\"name\":{\"type\":\"string\"},"
                    "\"value\":{\"type\":\"string\"}},"
                "\"required\":[\"name\",\"value\"]}}},"
        "{\"type\":\"function\",\"function\":{"
            "\"name\":\"run_builtin\","
            "\"description\":\"Run a shell builtin command (cd, export, etc)\","
            "\"parameters\":{\"type\":\"object\","
                "\"properties\":{\"command\":{\"type\":\"string\"}},"
                "\"required\":[\"command\"]}}},"
        "{\"type\":\"function\",\"function\":{"
            "\"name\":\"run_exec\","
            "\"description\":\"Run an external command or shell pipeline\","
            "\"parameters\":{\"type\":\"object\","
                "\"properties\":{\"command\":{\"type\":\"string\"}},"
                "\"required\":[\"command\"]}}}"
        "]");
}

int tools_dispatch(const char *name, const char *args_json, ddsh_str_t *result)
{
    if (strcmp(name, "get_env") == 0)
        return tool_get_env(args_json, result);
    if (strcmp(name, "set_env") == 0)
        return tool_set_env(args_json, result);
    if (strcmp(name, "run_builtin") == 0)
        return tool_run_cmd(args_json, result, 0);
    if (strcmp(name, "run_exec") == 0)
        return tool_run_cmd(args_json, result, 1);

    return str_appendf(result, "{\"error\":\"unknown tool: %s\"}", name);
}
