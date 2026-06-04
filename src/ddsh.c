#include "compat.h"
#include "ddsh.h"
#include "context.h"
#include "llm.h"
#include "meta.h"

/* meta.c implements ddsh_meta() declared in meta.h;
 * ddsh.h re-exports it as ddsh_meta() so input.c only needs ddsh.h */

#include <signal.h>
#include <string.h>
#include <unistd.h>

/* dash */
#include "shell.h"
#include "var.h"

static const char *default_system_prompt =
    "You are an intelligent assistant embedded in a Unix shell (ddsh). "
    "You have access to tools to interact with the shell environment: "
    "get_env, set_env, run_builtin, and run_exec. "
    "When asked to perform tasks, prefer using tools to actually execute them "
    "rather than just explaining how. "
    "Be concise. Command output will be provided as tool results. "
    "Do not invent output — use tools to observe real state.";

void ddsh_init(void)
{
    const char *sysprompt;

    /* Ignore SIGPIPE globally — we handle connection errors via return codes */
    signal(SIGPIPE, SIG_IGN);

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
