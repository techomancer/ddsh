#include "compat.h"
#include "router.h"

#include <string.h>

/* dash internals */
#include "shell.h"
#include "exec.h"
#include "var.h"

/* Shell keywords that should always pass through to the parser */
static const char *const keywords[] = {
    "if", "then", "else", "elif", "fi",
    "while", "until", "for", "do", "done",
    "case", "esac", "in",
    "function", "select",
    "{", "}",
    "!", "[[", "]]",
    NULL
};

static int is_keyword(const char *word, int len)
{
    int i;
    for (i = 0; keywords[i]; i++) {
        if ((int)strlen(keywords[i]) == len &&
            strncmp(keywords[i], word, len) == 0)
            return 1;
    }
    return 0;
}

/* Extract the first word from a command line.
 * Returns length of word (0 if line is empty or comment). */
static int first_word(const char *line, const char **start)
{
    const char *p = line;
    const char *w;
    int len;

    /* skip leading whitespace */
    while (*p == ' ' || *p == '\t')
        p++;

    *start = p;

    if (*p == '\0' || *p == '\n' || *p == '#')
        return 0;

    w = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '\n' &&
           *p != ';' && *p != '|' && *p != '&' &&
           *p != '(' && *p != ')' && *p != '<' && *p != '>')
        p++;

    len = (int)(p - w);
    return len;
}

ddsh_route_t ddsh_route(const char *line)
{
    const char *word;
    int wlen;
    struct cmdentry entry;
    char namebuf[256];

    /* Empty line or comment */
    wlen = first_word(line, &word);
    if (wlen == 0)
        return ROUTE_PASSTHROUGH;

    /* "// " (slash slash space) — direct LLM message, skipping router */
    if (line[0] == '/' && line[1] == '/' && line[2] == ' ')
        return ROUTE_LLM;

    /* "//word" — meta command */
    if (line[0] == '/' && line[1] == '/')
        return ROUTE_META;

    /* Absolute or relative path — let the shell handle it */
    if (wlen > 0 && memchr(word, '/', wlen) != NULL)
        return ROUTE_PASSTHROUGH;

    /* Shell keyword */
    if (is_keyword(word, wlen))
        return ROUTE_PASSTHROUGH;

    /* dash builtin */
    if (wlen < (int)sizeof(namebuf)) {
        memcpy(namebuf, word, wlen);
        namebuf[wlen] = '\0';

        if (find_builtin(namebuf))
            return ROUTE_PASSTHROUGH;

        /* Command in PATH */
        find_command(namebuf, &entry, 0, pathval());
        if (entry.cmdtype != CMDUNKNOWN)
            return ROUTE_PASSTHROUGH;
    }

    return ROUTE_LLM;
}
