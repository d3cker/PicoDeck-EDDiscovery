#pragma once

#include <stdbool.h>

typedef enum {
    HOST_FINDER_IDLE = 0,
    HOST_FINDER_RUNNING,
    HOST_FINDER_FOUND,
    HOST_FINDER_NOT_FOUND,
} host_finder_state_t;

/* Look for a PC with the EDDiscovery port open in the panel's own /24. */
void host_finder_start(const char *own_ip);
host_finder_state_t host_finder_state(void);
/* Address found; valid in state HOST_FINDER_FOUND. */
const char *host_finder_result(void);
void host_finder_reset(void);
