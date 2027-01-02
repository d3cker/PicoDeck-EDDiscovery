#pragma once

#include "ship.h"
#include "websocket_client.h"

void ui_init(const ship_t *ship, const loadout_t *loadout);
void ui_set_connection(bool connected, websocket_state_t websocket);
void ui_show_setup(void);
void ui_touch(int x, int y);
unsigned ui_frame_interval_ms(void);
void ui_prepare(uint64_t now_ms);
void ui_draw(void *context);
