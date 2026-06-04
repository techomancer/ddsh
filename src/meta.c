#include "compat.h"
#include "meta.h"
#include "context.h"

#include <string.h>
#include <stdio.h>
#include <unistd.h>

/* dash */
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
    const char *msg =
        "\nddsh meta-commands (prefix: //):\n"
        "  // help                  show this help\n"
        "  // model <name>          set LLM model (DDSH_MODEL)\n"
        "  // endpoint <url>        set API endpoint (DDSH_ENDPOINT)\n"
        "  // key <apikey>          set API key (DDSH_API_KEY)\n"
        "  // ctx show              show context stats\n"
        "  // ctx clear             clear conversation context\n"
        "  // ctx compact           force context compaction\n\n";
    write(2, msg, strlen(msg));
}

static void meta_ctx(const char *args)
{
    skip_ws(&args);
    if (strncmp(args, "show", 4) == 0) {
        ddsh_ctx_show();
    } else if (strncmp(args, "clear", 5) == 0) {
        ddsh_ctx_clear();
        write(2, "[ddsh] context cleared\n", 23);
    } else if (strncmp(args, "compact", 7) == 0) {
        ddsh_ctx_compact();
    } else {
        write(2, "[ddsh] ctx: unknown subcommand (show|clear|compact)\n", 52);
    }
}

void ddsh_meta(const char *args)
{
    /* args points past '//', skip whitespace */
    skip_ws(&args);

    if (strncmp(args, "help", 4) == 0) {
        meta_help();
    } else if (strncmp(args, "model", 5) == 0) {
        const char *val = args + 5;
        skip_ws(&val);
        if (*val) {
            setvar("DDSH_MODEL", val, 0);
            write(2, "[ddsh] model set\n", 17);
        } else {
            const char *m = lookupvar("DDSH_MODEL");
            write(2, "model: ", 7);
            write(2, m ? m : "(default)", m ? strlen(m) : 9);
            write(2, "\n", 1);
        }
    } else if (strncmp(args, "endpoint", 8) == 0) {
        const char *val = args + 8;
        skip_ws(&val);
        if (*val) {
            setvar("DDSH_ENDPOINT", val, 0);
            write(2, "[ddsh] endpoint set\n", 20);
        } else {
            const char *e = lookupvar("DDSH_ENDPOINT");
            write(2, "endpoint: ", 10);
            write(2, e ? e : "(default)", e ? strlen(e) : 9);
            write(2, "\n", 1);
        }
    } else if (strncmp(args, "key", 3) == 0) {
        const char *val = args + 3;
        skip_ws(&val);
        if (*val) {
            setvar("DDSH_API_KEY", val, 0);
            write(2, "[ddsh] api key set\n", 19);
        }
    } else if (strncmp(args, "ctx", 3) == 0) {
        meta_ctx(args + 3);
    } else if (*args == '\0') {
        meta_help();
    } else {
        write(2, "[ddsh] unknown meta-command (try // help)\n", 42);
    }
}
