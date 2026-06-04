#include "compat.h"
#include "ddsh.h"
#include "context.h"
#include "llm.h"
#include "meta.h"
#include "tools.h"

/* meta.c implements ddsh_meta() declared in meta.h;
 * ddsh.h re-exports it as ddsh_meta() so input.c only needs ddsh.h */

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <unistd.h>

/* dash */
#include "shell.h"
#include "var.h"

const char *ddsh_distro = "unknown";
static char ddsh_distro_buf[256];

static void detect_distro(void)
{
    struct utsname uts;
    uname(&uts);

#ifdef __sgi
    snprintf(ddsh_distro_buf, sizeof(ddsh_distro_buf),
             "IRIX %s", uts.release);
    ddsh_distro = ddsh_distro_buf;
    return;
#endif

    {
        char distro_name[128];
        char distro_version[64];
        const char *init;
        const char *paths[3];
        int i;

        distro_name[0]    = '\0';
        distro_version[0] = '\0';
        paths[0] = "/etc/lsb-release";
        paths[1] = "/etc/os-release";
        paths[2] = NULL;

        for (i = 0; paths[i] && !distro_name[0]; i++) {
            FILE *f = fopen(paths[i], "r");
            char line[256];
            if (!f) continue;
            while (fgets(line, sizeof(line), f)) {
                char *eq = strchr(line, '=');
                char *val;
                int vlen;
                if (!eq) continue;
                *eq = '\0';
                val  = eq + 1;
                vlen = (int)strlen(val);
                if (vlen > 0 && val[vlen-1] == '\n') val[--vlen] = '\0';
                if (vlen > 1 && val[0] == '"' && val[vlen-1] == '"') {
                    val[vlen-1] = '\0'; val++;
                }
                if (strcmp(line, "DISTRIB_ID") == 0 ||
                    strcmp(line, "ID") == 0) {
                    if (!distro_name[0])
                        strncpy(distro_name, val, sizeof(distro_name) - 1);
                } else if (strcmp(line, "DISTRIB_RELEASE") == 0 ||
                           strcmp(line, "VERSION_ID") == 0) {
                    if (!distro_version[0])
                        strncpy(distro_version, val, sizeof(distro_version) - 1);
                }
            }
            fclose(f);
        }

        init = "";
        if      (access("/run/systemd/private",   F_OK) == 0 ||
                 access("/sys/fs/cgroup/systemd",  F_OK) == 0) init = ", systemd";
        else if (access("/sbin/openrc",            F_OK) == 0) init = ", openrc";
        else if (access("/sbin/runit",             F_OK) == 0 ||
                 access("/etc/runit",              F_OK) == 0) init = ", runit";

        if (distro_name[0] && distro_version[0])
            snprintf(ddsh_distro_buf, sizeof(ddsh_distro_buf),
                     "Linux %s (%s %s%s)",
                     uts.release, distro_name, distro_version, init);
        else if (distro_name[0])
            snprintf(ddsh_distro_buf, sizeof(ddsh_distro_buf),
                     "Linux %s (%s%s)",
                     uts.release, distro_name, init);
        else
            snprintf(ddsh_distro_buf, sizeof(ddsh_distro_buf),
                     "Linux %s%s", uts.release, init);
        ddsh_distro = ddsh_distro_buf;
    }
}

static const char *default_system_prompt =
    "You are a Unix expert embedded in ddsh, an interactive Unix shell. "
    "Help the user navigate the command line, write shell commands, "
    "automate tasks, and understand Unix systems. "
    "You have tools to interact with the live shell environment: "
    "run_exec and run_builtin to execute commands and pipelines, "
    "get_env and set_env to read and write environment variables, "
    "read_file, write_file, and str_replace to work with files, "
    "list_directory to browse the filesystem, "
    "and get_system_info to orient yourself. "
    "Always use tools to observe real state rather than guessing. "
    "Be concise. Prefer direct tool use over lengthy explanation. "
    "When a task requires multiple steps, execute them in sequence.";

void ddsh_init(void)
{
    const char *sysprompt;

    /* Ignore SIGPIPE globally — we handle connection errors via return codes */
    signal(SIGPIPE, SIG_IGN);

    detect_distro();

    /* Register tools and build cached JSON definitions */
    tools_init();

    /* Initialize context */
    ddsh_ctx_init();

    /* Set system message */
    sysprompt = lookupvar("DDSH_SYSTEM_PROMPT");
    if (!sysprompt || !*sysprompt)
        sysprompt = default_system_prompt;

    ddsh_ctx_append(LLM_ROLE_SYSTEM, sysprompt, (int)strlen(sysprompt));
}

/* ddsh_meta is defined in meta.c and declared in both meta.h and ddsh.h */

void ddsh_llm_query(const char *line)
{
    llm_query(line);
}

void ddsh_cmd_executed(const char *cmd, int exit_status)
{
    char msg[4096 + 32];
    int tokens_per_cmd;
    const char *v;

    if (!cmd || !*cmd)
        return;

    /* Record command + exit status in context */
    snprintf(msg, sizeof(msg), "user ran: %s  (exit %d)", cmd, exit_status);
    ddsh_ctx_append(LLM_ROLE_USER, msg, (int)strlen(msg));

    /* Bump token estimate by a flat amount per command.
     * A typical short command + its context overhead ≈ 20 tokens.
     * Override with DDSH_CMD_TOKENS env var. */
    v = lookupvar("DDSH_CMD_TOKENS");
    tokens_per_cmd = (v && *v) ? atoi(v) : 20;
    if (tokens_per_cmd < 1) tokens_per_cmd = 20;

    g_ctx.prompt_tokens += tokens_per_cmd;

    /* Compact if we've crossed the limit */
    if (g_ctx.prompt_tokens > ddsh_ctx_limit())
        ddsh_ctx_compact();
}
