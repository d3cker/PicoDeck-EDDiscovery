#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "system_info.h"
#include "websocket_client.h"

/* Connection to EDDiscovery, and the copy of its data that is drawn. */

extern const system_info_t *const g_shown_info;

void messages_init(void);
/* Starts again with the address in the settings. */
void messages_connect(void);
/* Sends due requests and updates g_shown_info. Call between two frames. */
websocket_state_t messages_task(bool network_ready, uint64_t now_ms);
/* The game says that the ship is in hyperspace. */
bool messages_hyperspace(void);
/* For the test console */
bool messages_inject(const char *json, size_t length);
