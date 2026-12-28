#pragma once

#include <stdbool.h>

#include "websocket_client.h"

/* SETUP page, and the full-screen network list, keyboard and keypad. */

void setup_ui_init(void);
/* Follow Wi-Fi and host finder progress. Returns true if a redraw is needed. */
bool setup_ui_task(websocket_state_t websocket);
/* True once after the EDDiscovery address changed. */
bool setup_ui_host_changed(void);

/* Content between the header and the tab bar. */
void setup_ui_draw_page(void);
void setup_ui_touch_page(int x, int y);

/* Full-screen dialogs. */
bool setup_ui_dialog_open(void);
void setup_ui_draw_dialog(void);
void setup_ui_touch_dialog(int x, int y);
