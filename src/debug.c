#include "compat.h"
#include "debug.h"

#include <time.h>
#include <string.h>

FILE *ddsh_debug_log = NULL;

void ddsh_debug_write(const char *tag, const char *data, int len)
{
    time_t t;
    char ts[32];

    if (!ddsh_debug_log)
        return;

    time(&t);
    strftime(ts, sizeof(ts), "%H:%M:%S", localtime(&t));

    fprintf(ddsh_debug_log, "\n=== [%s] %s ===\n", ts, tag);
    if (data && len > 0)
        fwrite(data, 1, len, ddsh_debug_log);
    if (len > 0 && data[len-1] != '\n')
        fputc('\n', ddsh_debug_log);
    fflush(ddsh_debug_log);
}
