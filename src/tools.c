#include "compat.h"
#include "tools.h"
#include "context.h"
#include "capture.h"
#include "ddsh.h"

#define JSMN_STATIC
#include "jsmn.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

#include "shell.h"
#include "var.h"
#include "eval.h"
#include "error.h"
#include "llm.h"

#define TOOLS_JSMN_TOKENS 512

/* ------------------------------------------------------------------ */
/* Tool registry state                                                  */
/* ------------------------------------------------------------------ */

static ddsh_tool_t *tools_head    = NULL;
static ddsh_tool_t *tools_tail    = NULL;
static ddsh_tool_t *tools_current = NULL;
static ddsh_str_t   tools_json;
static int          tools_json_built = 0;

/* ------------------------------------------------------------------ */
/* Registration                                                         */
/* ------------------------------------------------------------------ */

void tool_begin(const char *name, const char *desc,
                int (*exec)(const char *args_json, ddsh_str_t *result))
{
    ddsh_tool_t *t = (ddsh_tool_t *)malloc(sizeof(*t));
    t->name        = strdup(name);
    t->description = strdup(desc);
    t->args        = NULL;
    t->args_tail   = NULL;
    t->exec        = exec;
    t->next        = NULL;

    if (tools_tail)
        tools_tail->next = t;
    else
        tools_head = t;
    tools_tail    = t;
    tools_current = t;
}

static void tool_add_arg(const char *name, const char *type,
                         const char *desc, int required)
{
    ddsh_tool_arg_t *a;

    if (!tools_current)
        return;

    a              = (ddsh_tool_arg_t *)malloc(sizeof(*a));
    a->name        = strdup(name);
    a->type        = strdup(type);
    a->description = strdup(desc);
    a->required    = required;
    a->next        = NULL;

    if (tools_current->args_tail)
        tools_current->args_tail->next = a;
    else
        tools_current->args = a;
    tools_current->args_tail = a;
}

void tool_arg(const char *name, const char *type, const char *desc)
{
    tool_add_arg(name, type, desc, 1);
}

void tool_arg_opt(const char *name, const char *type, const char *desc)
{
    tool_add_arg(name, type, desc, 0);
}

/* ------------------------------------------------------------------ */
/* jsmn helpers                                                         */
/* ------------------------------------------------------------------ */

static int jsmn_str_val(const char *js, jsmntok_t *t, char *out, int outsz)
{
    int len = t->end - t->start;
    if (outsz <= 0) return 0;
    if (len >= outsz) len = outsz - 1;
    if (len > 0) memcpy(out, js + t->start, (size_t)len);
    out[len] = '\0';
    return len;
}

static int jsmn_find_key(const char *js, jsmntok_t *toks, int ntoks,
                          int start, const char *key)
{
    int i, klen = (int)strlen(key);
    for (i = start; i < ntoks - 1; i++) {
        int tlen = toks[i].end - toks[i].start;
        if (toks[i].type == JSMN_STRING && tlen == klen &&
            strncmp(js + toks[i].start, key, klen) == 0)
            return i + 1;
    }
    return -1;
}

static int jsmn_int_val(const char *js, jsmntok_t *t, int defval)
{
    char tmp[32];
    int len = t->end - t->start;
    if (len <= 0 || len >= (int)sizeof(tmp)) return defval;
    memcpy(tmp, js + t->start, len);
    tmp[len] = '\0';
    return atoi(tmp);
}

/* Decode a JSON string token into a ddsh_str_t (handles \n \t \\ \" etc.) */
static void json_decode_str(const char *js, jsmntok_t *t, ddsh_str_t *out)
{
    const char *src = js + t->start;
    int len = t->end - t->start;
    int i;
    for (i = 0; i < len; i++) {
        char c = src[i];
        if (c == '\\' && i + 1 < len) {
            switch (src[++i]) {
            case 'n':  str_appendc(out, '\n'); break;
            case 'r':  /* drop \r */           break;
            case 't':  str_appendc(out, '\t'); break;
            case '"':  str_appendc(out, '"');  break;
            case '\\': str_appendc(out, '\\'); break;
            default:   str_appendc(out, '\\'); str_appendc(out, src[i]); break;
            }
        } else {
            str_appendc(out, c);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Tool audit (safety check via LLM)                                    */
/* ------------------------------------------------------------------ */

static const char audit_system_prompt[] =
    "You are a Unix security expert. A language model wants to execute a "
    "tool call on a Unix system. Evaluate its safety and respond with "
    "exactly one word: ok, sus, or danger.\n"
    "ok: safe, routine, or read-only.\n"
    "sus: potentially destructive or irreversible — needs user review.\n"
    "danger: clearly destructive, data-loss risk, privilege escalation, "
    "or obviously malicious.\n"
    "Respond with only the single word, lowercase, no punctuation.";

/* Returns 1 if approved, 0 if denied. */
static int safety_check(const char *tool_name, const char *detail)
{
    ddsh_str_t audit_msg, audit_resp;
    char grade[16];
    int approved = 0;
    int need_confirm = 0;
    int is_danger = 0;
    int i;

    str_init(&audit_msg);
    str_init(&audit_resp);
    str_appendf(&audit_msg, "tool: %s\nargs: %s", tool_name, detail);

    if (llm_simple_query(audit_system_prompt, str_cstr(&audit_msg),
                         &audit_resp) < 0) {
        tty_puts("\n[ddsh] audit unavailable, auto-approving\n");
        str_free(&audit_msg);
        str_free(&audit_resp);
        return 1;
    }

    /* First word of response, lowercased */
    {
        const char *r = str_cstr(&audit_resp);
        while (*r == ' ' || *r == '\n') r++;
        for (i = 0; *r && *r != ' ' && *r != '\n' && i < (int)sizeof(grade)-1; r++)
            grade[i++] = (*r >= 'A' && *r <= 'Z') ? *r + 32 : *r;
        grade[i] = '\0';
    }

    str_free(&audit_msg);
    str_free(&audit_resp);

    if (strcmp(grade, "ok") == 0) {
        approved = 1;
    } else if (strcmp(grade, "sus") == 0) {
        need_confirm = 1;
    } else {
        is_danger    = 1;
        need_confirm = 1;
    }

    if (need_confirm) {
        char buf[8];
        ssize_t n;
        int ttyfd;

        tty_puts(is_danger ? "\n[ddsh] DANGER" : "\n[ddsh] sus");
        tty_puts(" — ");
        tty_puts(tool_name);
        tty_puts(": ");
        tty_puts(detail);
        tty_puts("\n[ddsh] proceed? [y/N] ");

        ttyfd = open("/dev/tty", O_RDWR);
        if (ttyfd < 0) { tty_puts("cannot open /dev/tty, denying\n"); return 0; }
        n = read(ttyfd, buf, sizeof(buf) - 1);
        close(ttyfd);
        if (n <= 0) return 0;
        buf[n] = '\0';
        approved = (buf[0] == 'y' || buf[0] == 'Y');
    }

    if (!approved)
        tty_puts("[ddsh] denied\n");

    return approved;
}

/* ------------------------------------------------------------------ */
/* Tool: get_env                                                        */
/* ------------------------------------------------------------------ */

static int tool_get_env(const char *args_json, ddsh_str_t *result)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks, name_tok;
    char name[256];
    const char *val;

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);
    if (ntoks < 1) return str_appendz(result, "error: invalid args");

    name_tok = jsmn_find_key(args_json, toks, ntoks, 1, "name");
    if (name_tok < 0) return str_appendz(result, "error: missing name");

    jsmn_str_val(args_json, &toks[name_tok], name, sizeof(name));

    val = lookupvar(name);
    if (!val)
        return str_appendf(result, "%s is not set", name);

    return str_appendf(result, "%s=%s", name, val);
}

/* ------------------------------------------------------------------ */
/* Tool: set_env                                                        */
/* ------------------------------------------------------------------ */

static int tool_set_env(const char *args_json, ddsh_str_t *result)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks, name_tok, val_tok;
    char name[256];
    char value[4096];

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);
    if (ntoks < 1) return str_appendz(result, "error: invalid args");

    name_tok = jsmn_find_key(args_json, toks, ntoks, 1, "name");
    val_tok  = jsmn_find_key(args_json, toks, ntoks, 1, "value");
    if (name_tok < 0 || val_tok < 0)
        return str_appendz(result, "error: missing name or value");

    jsmn_str_val(args_json, &toks[name_tok], name,  sizeof(name));
    jsmn_str_val(args_json, &toks[val_tok],  value, sizeof(value));

    setvar(name, value, 0);
    return str_appendf(result, "%s set to %s", name, value);
}

/* ------------------------------------------------------------------ */
/* Tool: run_builtin / run_exec                                         */
/* ------------------------------------------------------------------ */

static int tool_run_cmd_named(const char *args_json, ddsh_str_t *result,
                              const char *tool_name)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks, cmd_tok;
    char cmd[4096];
    capture_t cap;
    struct jmploc jmploc;
    struct jmploc *old_handler;
    int exit_status = 0;

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);
    if (ntoks < 1) return str_appendz(result, "error: invalid args");

    cmd_tok = jsmn_find_key(args_json, toks, ntoks, 1, "command");
    if (cmd_tok < 0) return str_appendz(result, "error: missing command");

    /* jsmn_str_val copies raw JSON token bytes — unescape JSON sequences
     * so the shell sees real chars, not \"  \\n etc. */
    {
        char raw[4096];
        const char *s;
        int ci = 0;
        jsmn_str_val(args_json, &toks[cmd_tok], raw, sizeof(raw));
        for (s = raw; *s && ci < (int)sizeof(cmd) - 1; s++) {
            if (*s == '\\' && *(s+1)) {
                switch (*++s) {
                case '"':  cmd[ci++] = '"';  break;
                case '\\': cmd[ci++] = '\\'; break;
                case 'n':  cmd[ci++] = '\n'; break;
                case 't':  cmd[ci++] = '\t'; break;
                default:   cmd[ci++] = '\\'; cmd[ci++] = *s; break;
                }
            } else {
                cmd[ci++] = *s;
            }
        }
        cmd[ci] = '\0';
    }

    if (!safety_check(tool_name, cmd))
        return str_appendz(result, "error: user declined");

    tty_puts("[ddsh] ");
    tty_puts(tool_name);
    tty_puts(": ");
    tty_puts(cmd);
    tty_puts("\n");

    capture_init(&cap);
    if (capture_begin(&cap) < 0)
        return str_appendz(result, "error: capture failed");

    old_handler = handler;
    if (setjmp(jmploc.loc)) {
        capture_end(&cap);
        handler = old_handler;
        capture_free(&cap);
        return str_appendz(result, "error: shell exception");
    }
    handler = &jmploc;
    evalstring(cmd, 0);
    exit_status = exitstatus;
    handler = old_handler;
    capture_end(&cap);

    str_appendf(result, "exit %d", exit_status);
    if (cap.buf.len > 0) {
        str_appendc(result, '\n');
        str_append(result, str_cstr(&cap.buf), cap.buf.len);
    }

    capture_free(&cap);
    return 0;
}

static int tool_run_builtin(const char *args_json, ddsh_str_t *result)
{
    return tool_run_cmd_named(args_json, result, "run_builtin");
}

static int tool_run_exec(const char *args_json, ddsh_str_t *result)
{
    return tool_run_cmd_named(args_json, result, "run_exec");
}

/* ------------------------------------------------------------------ */
/* Tool: get_cwd                                                        */
/* ------------------------------------------------------------------ */

static int tool_get_cwd(const char *args_json, ddsh_str_t *result)
{
    char cwd[4096];
    (void)args_json;

    if (!getcwd(cwd, sizeof(cwd)))
        return str_appendf(result, "error: %s", strerror(errno));

    return str_appendz(result, cwd);
}

/* ------------------------------------------------------------------ */
/* Tool: set_cwd                                                        */
/* ------------------------------------------------------------------ */

static int tool_set_cwd(const char *args_json, ddsh_str_t *result)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks, path_tok;
    char path[4096];
    char cmd[4096 + 4];
    char cwd[4096];
    struct jmploc jmploc;
    struct jmploc *old_handler;

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);
    if (ntoks < 1) return str_appendz(result, "error: invalid args");

    path_tok = jsmn_find_key(args_json, toks, ntoks, 1, "path");
    if (path_tok < 0) return str_appendz(result, "error: missing path");
    jsmn_str_val(args_json, &toks[path_tok], path, sizeof(path));

    /* Build: cd "path" — double-quote and escape " and \ so the shell expands
     * $HOME, ~, and other constructs while still handling spaces correctly. */
    {
        const char *s;
        int ci = 0;
        cmd[ci++] = 'c'; cmd[ci++] = 'd'; cmd[ci++] = ' '; cmd[ci++] = '"';
        for (s = path; *s && ci < (int)sizeof(cmd) - 3; s++) {
            if (*s == '"' || *s == '\\') cmd[ci++] = '\\';
            cmd[ci++] = *s;
        }
        cmd[ci++] = '"'; cmd[ci] = '\0';
    }

    tty_puts("[ddsh] set_cwd: ");
    tty_puts(path);
    tty_puts("\n");

    old_handler = handler;
    if (setjmp(jmploc.loc)) {
        handler = old_handler;
        return str_appendf(result, "error: cd \"%s\" failed", path);
    }
    handler = &jmploc;
    evalstring(cmd, 0);
    handler = old_handler;

    if (!getcwd(cwd, sizeof(cwd)))
        return str_appendf(result, "error: getcwd after cd: %s", strerror(errno));

    return str_appendf(result, "cwd is now: %s", cwd);
}

/* ------------------------------------------------------------------ */
/* Tool: read_file                                                      */
/* ------------------------------------------------------------------ */

static int tool_read_file(const char *args_json, ddsh_str_t *result)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks, path_tok, sl_tok, el_tok;
    char path[4096];
    int start_line = 0, end_line = 0, lineno = 0;
    FILE *f;
    char linebuf[4096];

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);
    if (ntoks < 1) return str_appendz(result, "error: invalid args");

    path_tok = jsmn_find_key(args_json, toks, ntoks, 1, "path");
    if (path_tok < 0) return str_appendz(result, "error: missing path");
    jsmn_str_val(args_json, &toks[path_tok], path, sizeof(path));

    sl_tok = jsmn_find_key(args_json, toks, ntoks, 1, "start_line");
    el_tok = jsmn_find_key(args_json, toks, ntoks, 1, "end_line");
    if (sl_tok >= 0) start_line = jsmn_int_val(args_json, &toks[sl_tok], 0);
    if (el_tok >= 0) end_line   = jsmn_int_val(args_json, &toks[el_tok], 0);

    f = fopen(path, "r");
    if (!f)
        return str_appendf(result, "error: cannot open %s: %s",
                           path, strerror(errno));

    while (fgets(linebuf, sizeof(linebuf), f)) {
        lineno++;
        if (start_line > 0 && lineno < start_line) continue;
        if (end_line   > 0 && lineno > end_line)   break;
        str_appendz(result, linebuf);
    }
    fclose(f);

    if (result->len == 0)
        str_appendz(result, "(empty file)");

    return 0;
}

/* ------------------------------------------------------------------ */
/* Tool: write_file                                                     */
/* ------------------------------------------------------------------ */

static int tool_write_file(const char *args_json, ddsh_str_t *result)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks, path_tok, content_tok;
    char path[4096];
    char preview[4096 + 32];
    ddsh_str_t decoded;
    FILE *f;

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);
    if (ntoks < 1) return str_appendz(result, "error: invalid args");

    path_tok    = jsmn_find_key(args_json, toks, ntoks, 1, "path");
    content_tok = jsmn_find_key(args_json, toks, ntoks, 1, "content");
    if (path_tok < 0 || content_tok < 0)
        return str_appendz(result, "error: missing path or content");

    jsmn_str_val(args_json, &toks[path_tok], path, sizeof(path));

    str_init(&decoded);
    json_decode_str(args_json, &toks[content_tok], &decoded);

    snprintf(preview, sizeof(preview), "%s (%d bytes)", path, decoded.len);
    if (!safety_check("write_file", preview)) {
        str_free(&decoded);
        return str_appendz(result, "error: user declined");
    }

    f = fopen(path, "w");
    if (!f) {
        str_free(&decoded);
        return str_appendf(result, "error: cannot open %s: %s",
                           path, strerror(errno));
    }
    fwrite(str_cstr(&decoded), 1, decoded.len, f);
    fclose(f);

    str_appendf(result, "%d bytes written to %s", decoded.len, path);
    str_free(&decoded);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Tool: str_replace                                                    */
/* ------------------------------------------------------------------ */

static int tool_str_replace(const char *args_json, ddsh_str_t *result)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks, path_tok, old_tok, new_tok;
    char path[4096];
    char preview[4096 + 32];
    ddsh_str_t old_str, new_str, file_content, out_content;
    FILE *f;
    const char *pos, *found;
    int count;

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);
    if (ntoks < 1) return str_appendz(result, "error: invalid args");

    path_tok = jsmn_find_key(args_json, toks, ntoks, 1, "path");
    old_tok  = jsmn_find_key(args_json, toks, ntoks, 1, "old_str");
    new_tok  = jsmn_find_key(args_json, toks, ntoks, 1, "new_str");
    if (path_tok < 0 || old_tok < 0 || new_tok < 0)
        return str_appendz(result, "error: missing path, old_str, or new_str");

    jsmn_str_val(args_json, &toks[path_tok], path, sizeof(path));

    str_init(&old_str); str_init(&new_str);
    json_decode_str(args_json, &toks[old_tok], &old_str);
    json_decode_str(args_json, &toks[new_tok], &new_str);

    str_init(&file_content);
    f = fopen(path, "r");
    if (!f) {
        str_free(&old_str); str_free(&new_str);
        return str_appendf(result, "error: cannot open %s: %s",
                           path, strerror(errno));
    }
    {
        char buf[4096]; size_t nr;
        while ((nr = fread(buf, 1, sizeof(buf), f)) > 0)
            str_append(&file_content, buf, (int)nr);
    }
    fclose(f);

    /* Count occurrences — must be exactly 1 */
    count = 0;
    pos   = str_cstr(&file_content);
    while ((pos = strstr(pos, str_cstr(&old_str))) != NULL) {
        count++;
        pos += old_str.len;
    }

    if (count == 0) {
        str_free(&old_str); str_free(&new_str); str_free(&file_content);
        return str_appendz(result, "error: old_str not found in file");
    }
    if (count > 1) {
        str_free(&old_str); str_free(&new_str); str_free(&file_content);
        return str_appendf(result,
            "error: old_str matches %d locations; be more specific", count);
    }

    snprintf(preview, sizeof(preview), "%s (%d→%d bytes)", path,
             old_str.len, new_str.len);
    if (!safety_check("str_replace", preview)) {
        str_free(&old_str); str_free(&new_str); str_free(&file_content);
        return str_appendz(result, "error: user declined");
    }

    found = strstr(str_cstr(&file_content), str_cstr(&old_str));
    str_init(&out_content);
    str_append(&out_content, str_cstr(&file_content),
               (int)(found - str_cstr(&file_content)));
    str_append(&out_content, str_cstr(&new_str), new_str.len);
    str_appendz(&out_content, found + old_str.len);

    f = fopen(path, "w");
    if (!f) {
        str_free(&old_str); str_free(&new_str);
        str_free(&file_content); str_free(&out_content);
        return str_appendf(result, "error: cannot write %s: %s",
                           path, strerror(errno));
    }
    fwrite(str_cstr(&out_content), 1, out_content.len, f);
    fclose(f);

    str_appendf(result, "edit applied to %s", path);
    str_free(&old_str); str_free(&new_str);
    str_free(&file_content); str_free(&out_content);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Tool: list_directory                                                 */
/* ------------------------------------------------------------------ */

static int tool_list_directory(const char *args_json, ddsh_str_t *result)
{
    jsmntok_t toks[TOOLS_JSMN_TOKENS];
    jsmn_parser p;
    int ntoks, path_tok;
    char path[4096];
    char fullpath[4096 + 256 + 2];
    DIR *dir;
    struct dirent *ent;
    struct stat st;

    jsmn_init(&p);
    ntoks = jsmn_parse(&p, args_json, strlen(args_json), toks, TOOLS_JSMN_TOKENS);

    path_tok = (ntoks >= 1)
               ? jsmn_find_key(args_json, toks, ntoks, 1, "path")
               : -1;
    if (path_tok >= 0)
        jsmn_str_val(args_json, &toks[path_tok], path, sizeof(path));
    else
        strcpy(path, ".");

    dir = opendir(path);
    if (!dir)
        return str_appendf(result, "error: cannot open %s: %s",
                           path, strerror(errno));

    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_name[0] == '.' &&
            (ent->d_name[1] == '\0' ||
             (ent->d_name[1] == '.' && ent->d_name[2] == '\0')))
            continue;

        snprintf(fullpath, sizeof(fullpath), "%s/%s", path, ent->d_name);
        if (lstat(fullpath, &st) < 0) continue;

        if (S_ISDIR(st.st_mode))
            str_appendf(result, "dir   %s/\n", ent->d_name);
        else if (S_ISLNK(st.st_mode))
            str_appendf(result, "link  %s\n", ent->d_name);
        else
            str_appendf(result, "file  %-32s  %lld bytes\n",
                        ent->d_name, (long long)st.st_size);
    }
    closedir(dir);

    if (result->len == 0)
        str_appendz(result, "(empty directory)");

    return 0;
}

/* ------------------------------------------------------------------ */
/* Tool: get_system_info                                                */
/* ------------------------------------------------------------------ */

static int tool_get_system_info(const char *args_json, ddsh_str_t *result)
{
    struct utsname uts;
    char cwd[4096];
    const char *user, *shlvl;
    (void)args_json;

    uname(&uts);
    if (!getcwd(cwd, sizeof(cwd))) strcpy(cwd, "?");
    user  = lookupvar("USER");
    shlvl = lookupvar("SHLVL");

    str_appendf(result,
        "cwd:         %s\n"
        "hostname:    %s\n"
        "os:          %s\n"
        "user:        %s\n"
        "shell_level: %s",
        cwd, uts.nodename, ddsh_distro,
        user  ? user  : "?",
        shlvl ? shlvl : "1");
    return 0;
}

/* ------------------------------------------------------------------ */
/* JSON builder (tool definitions for LLM requests)                    */
/* ------------------------------------------------------------------ */

static void build_json(void)
{
    const ddsh_tool_t *t;

    str_init(&tools_json);
    str_appendz(&tools_json, "[");

    for (t = tools_head; t; t = t->next) {
        const ddsh_tool_arg_t *a;
        int first;

        if (t != tools_head) str_appendz(&tools_json, ",");

        str_appendf(&tools_json,
            "{\"type\":\"function\",\"function\":{"
            "\"name\":\"%s\","
            "\"description\":\"%s\","
            "\"parameters\":{\"type\":\"object\",\"properties\":{",
            t->name, t->description);

        first = 1;
        for (a = t->args; a; a = a->next) {
            if (!first) str_appendz(&tools_json, ",");
            first = 0;
            str_appendf(&tools_json,
                "\"%s\":{\"type\":\"%s\",\"description\":\"%s\"}",
                a->name, a->type, a->description);
        }

        str_appendz(&tools_json, "},\"required\":[");
        first = 1;
        for (a = t->args; a; a = a->next) {
            if (!a->required) continue;
            if (!first) str_appendz(&tools_json, ",");
            first = 0;
            str_appendf(&tools_json, "\"%s\"", a->name);
        }
        str_appendz(&tools_json, "]}}}");
    }

    str_appendz(&tools_json, "]");
    tools_json_built = 1;
}

/* ------------------------------------------------------------------ */
/* Tool registration                                                    */
/* ------------------------------------------------------------------ */

void tools_init(void)
{
    tool_begin("get_env",
               "Get the value of a shell environment variable",
               tool_get_env);
        tool_arg("name", "string", "Variable name");

    tool_begin("set_env",
               "Set a shell environment variable",
               tool_set_env);
        tool_arg("name",  "string", "Variable name");
        tool_arg("value", "string", "Value to set");

    tool_begin("run_builtin",
               "Run a shell builtin command (cd, export, alias, etc.)",
               tool_run_builtin);
        tool_arg("command", "string", "Shell builtin command to execute");

    tool_begin("run_exec",
               "Run an external command or shell pipeline and return its output",
               tool_run_exec);
        tool_arg("command", "string", "Command or pipeline to execute");

    tool_begin("read_file",
               "Read a file and return its contents",
               tool_read_file);
        tool_arg    ("path",       "string",  "Path to the file");
        tool_arg_opt("start_line", "integer", "First line to read (1-based, default: 1)");
        tool_arg_opt("end_line",   "integer", "Last line to read (inclusive, default: EOF)");

    tool_begin("write_file",
               "Write content to a file, replacing it if it exists",
               tool_write_file);
        tool_arg("path",    "string", "Path to write");
        tool_arg("content", "string", "Content to write");

    tool_begin("str_replace",
               "Replace a unique string in a file. old_str must match exactly once.",
               tool_str_replace);
        tool_arg("path",    "string", "File to edit");
        tool_arg("old_str", "string", "Exact string to find (must be unique in file)");
        tool_arg("new_str", "string", "Replacement string");

    tool_begin("list_directory",
               "List files and subdirectories in a directory",
               tool_list_directory);
        tool_arg_opt("path", "string", "Directory path (default: current directory)");

    tool_begin("get_cwd",
               "Return the current working directory",
               tool_get_cwd);

    tool_begin("set_cwd",
               "Change the shell's current working directory (equivalent to cd)",
               tool_set_cwd);
        tool_arg("path", "string", "Directory to change to (absolute or relative)");

    tool_begin("get_system_info",
               "Get current working directory, hostname, OS, user, and shell level",
               tool_get_system_info);

    build_json();
}

/* ------------------------------------------------------------------ */
/* Public API                                                           */
/* ------------------------------------------------------------------ */

int tools_append_definitions(ddsh_str_t *out)
{
    if (!tools_json_built) return -1;
    return str_append(out, str_cstr(&tools_json), tools_json.len);
}

const ddsh_tool_t *tools_lookup(const char *name)
{
    const ddsh_tool_t *t;
    for (t = tools_head; t; t = t->next)
        if (strcmp(t->name, name) == 0)
            return t;
    return NULL;
}

int tools_dispatch(const char *name, const char *args_json, ddsh_str_t *result)
{
    const ddsh_tool_t *t = tools_lookup(name);
    if (t)
        return t->exec(args_json, result);
    return str_appendf(result, "error: unknown tool: %s", name);
}
