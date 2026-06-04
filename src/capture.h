#ifndef DDSH_CAPTURE_H
#define DDSH_CAPTURE_H

#include "compat.h"
#include "str.h"

typedef struct {
    int        saved_out;
    int        saved_err;
    int        pipe_out[2];
    int        pipe_err[2];
    ddsh_str_t buf;     /* captured stdout + stderr */
    int        active;
} capture_t;

/* Redirect fd 1 and fd 2 through pipes to capture output */
int  capture_begin(capture_t *cs);

/* Restore fd 1 and fd 2, drain pipes into cs->buf */
void capture_end(capture_t *cs);

void capture_init(capture_t *cs);
void capture_free(capture_t *cs);

#endif /* DDSH_CAPTURE_H */
