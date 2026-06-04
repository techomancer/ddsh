#include "compat.h"
#include "meta.h"
#include "context.h"
#include "debug.h"

#include <string.h>
#include <stdio.h>
#include <unistd.h>

#include "shell.h"
#include "var.h"
#include "output.h"

static void skip_ws(const char **p)
{
    while (**p == ' ' || **p == '\t')
        (*p)++;
}



static void meta_help(void)
{
    tty_puts(
        "\nddsh meta-commands:\n"
        "  // <message>                send message directly to LLM\n"
        "  //help                      show this help\n"
        "  //model [name]              get/set LLM model (DDSH_MODEL)\n"
        "  //endpoint [url]            get/set API endpoint (DDSH_ENDPOINT)\n"
        "  //key <apikey>              set API key (DDSH_API_KEY)\n"
        "  //ctx show                  show context stats (messages, tokens, limit)\n"
        "  //ctx clear                 clear conversation context\n"
        "  //ctx compact               force context compaction\n"
        "  //ctx dump <file>           dump context JSON to file\n"
        "  //debug on [file]           enable debug log (default: ddsh_debug.log)\n"
        "  //debug off                 disable debug log\n\n"
    );
}

static void meta_ctx(const char *args)
{
    skip_ws(&args);
    if (strncmp(args, "show", 4) == 0) {
        ddsh_ctx_show();
    } else if (strncmp(args, "clear", 5) == 0) {
        ddsh_ctx_clear();
        tty_puts("[ddsh] context cleared\n");
    } else if (strncmp(args, "compact", 7) == 0) {
        ddsh_ctx_compact();
    } else if (strncmp(args, "dump", 4) == 0) {
        const char *path = args + 4;
        skip_ws(&path);
        if (!*path)
            path = "ddsh_context.json";
        ddsh_ctx_dump(path);
    } else {
        tty_puts("[ddsh] ctx: unknown subcommand (show|clear|compact|dump <file>)\n");
    }
}

static void meta_debug(const char *args)
{
    skip_ws(&args);
    if (strncmp(args, "on", 2) == 0) {
        const char *path = args + 2;
        skip_ws(&path);
        if (!*path)
            path = "ddsh_debug.log";

        if (ddsh_debug_log && ddsh_debug_log != stderr)
            fclose(ddsh_debug_log);

        ddsh_debug_log = fopen(path, "a");
        if (!ddsh_debug_log) {
            tty_puts("[ddsh] debug: cannot open log file\n");
        } else {
            tty_puts("[ddsh] debug: logging to ");
            tty_puts(path);
            tty_puts("\n");
            ddsh_debug_write("session_start", "ddsh debug log opened", 21);
        }
    } else if (strncmp(args, "off", 3) == 0) {
        if (ddsh_debug_log && ddsh_debug_log != stderr)
            fclose(ddsh_debug_log);
        ddsh_debug_log = NULL;
        tty_puts("[ddsh] debug: off\n");
    } else {
        tty_puts("[ddsh] debug: on [file] | off\n");
    }
}

void ddsh_meta(const char *args)
{
    skip_ws(&args);

    if (strncmp(args, "help", 4) == 0 || *args == '\0') {
        meta_help();
    } else if (strncmp(args, "model", 5) == 0) {
        const char *val = args + 5;
        skip_ws(&val);
        if (*val) {
            setvar("DDSH_MODEL", val, 0);
            tty_puts("[ddsh] model set\n");
        } else {
            const char *m = lookupvar("DDSH_MODEL");
            tty_puts("model: ");
            tty_puts(m ? m : "(default)");
            tty_puts("\n");
        }
    } else if (strncmp(args, "endpoint", 8) == 0) {
        const char *val = args + 8;
        skip_ws(&val);
        if (*val) {
            setvar("DDSH_ENDPOINT", val, 0);
            tty_puts("[ddsh] endpoint set\n");
        } else {
            const char *e = lookupvar("DDSH_ENDPOINT");
            tty_puts("endpoint: ");
            tty_puts(e ? e : "(default)");
            tty_puts("\n");
        }
    } else if (strncmp(args, "key", 3) == 0) {
        const char *val = args + 3;
        skip_ws(&val);
        if (*val) {
            setvar("DDSH_API_KEY", val, 0);
            tty_puts("[ddsh] api key set\n");
        }
    } else if (strncmp(args, "ctx", 3) == 0) {
        meta_ctx(args + 3);
    } else if (strncmp(args, "debug", 5) == 0) {
        meta_debug(args + 5);
    } else {
        tty_puts("[ddsh] unknown meta-command (try // help)\n");
    }
}
