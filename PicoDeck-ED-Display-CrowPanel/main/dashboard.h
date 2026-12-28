#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "edd_state.h"
#include "websocket_client.h"

typedef enum {
    PAGE_ROUTE = 0,
    PAGE_SHIP,
    PAGE_SYSTEM,
    PAGE_INFO,
    PAGE_KEYS,
    PAGE_SETUP,
    PAGE_COUNT,
} page_t;

void dashboard_set_connection(bool wifi, websocket_state_t websocket);
void dashboard_select_page(page_t page);
void dashboard_touch(int x, int y);
/* Draws a complete frame. Returns true if some text is scrolling and the
 * dashboard therefore wants to be drawn again soon. */
bool dashboard_draw(const edd_state_t *state, uint64_t now_ms);
