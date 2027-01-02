#pragma once

#include "module_map.h"
#include "websocket_client.h"

/* Stable for one frame. */
extern ship_t g_ship;
extern loadout_t g_loadout;
extern map_image_t g_labels;

void messages_init(void);
void messages_connect(void);
websocket_state_t messages_task(bool connected, uint64_t now);
bool messages_inject(const char *text, size_t length);
