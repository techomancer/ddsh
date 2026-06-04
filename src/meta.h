#ifndef DDSH_META_H
#define DDSH_META_H

#include "compat.h"

/* Handle a // meta-command. args points past the // prefix, trimmed of whitespace. */
void ddsh_meta(const char *args);

#endif /* DDSH_META_H */
