#ifndef LANRACER_H
#define LANRACER_H

#include "race.h"

typedef struct {
    void *context;
    /* Poll a key. Return -1 for close, 0 for no event, or 1 for a key. */
    int (*poll)(void *context, char *key);
    /* A null state is the connection screen. The caller owns the view. */
    int (*present)(void *context, const race_state *state, unsigned driver);
} lanracer_view;

/* argv[0] is the command name. A null view uses the console. */
int lanracer_run(int argc, char **argv, const lanracer_view *view);
/* Numeric IPv4 address and decimal TCP port. Outputs are in host byte order. */
int lanracer_endpoint(const char *address, const char *port, uint32_t *ip, uint16_t *number);
const char *lanracer_play(int host, uint32_t address, uint16_t port, int automatic,
    const lanracer_view *view);

#endif
