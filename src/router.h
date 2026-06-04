#ifndef DDSH_ROUTER_H
#define DDSH_ROUTER_H

#include "compat.h"

typedef enum {
    ROUTE_PASSTHROUGH = 0,
    ROUTE_META,
    ROUTE_LLM
} ddsh_route_t;

ddsh_route_t ddsh_route(const char *line);

#endif /* DDSH_ROUTER_H */
