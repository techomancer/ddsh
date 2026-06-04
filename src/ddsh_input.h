#ifndef DDSH_INPUT_H
#define DDSH_INPUT_H

/* Forward-declare only what we need — input.h may already be included */
struct parsefile;

/* Sentinel: hook did not handle the line, fall through to dash's own logic. */
#define DDSH_HOOK_PASSTHROUGH  (-2)

/*
 * Called by dash's preadbuffer() when stdin is a TTY.
 * Reads a line, routes it, and either:
 *   - returns DDSH_HOOK_PASSTHROUGH (we never use this path currently, but
 *     it's available for future transparent delegation back to dash)
 *   - stuffs the line into parsefile->buf and returns the first character
 *     (ROUTE_PASSTHROUGH), or returns '\n' after handling META/LLM.
 */
int ddsh_readline_hook(struct parsefile *pf);

/* Returns the last passthrough command line (empty string if none) */
const char *ddsh_get_last_cmd(void);

#endif /* DDSH_INPUT_H */
