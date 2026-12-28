#pragma once

#include <stdbool.h>
#include <stdint.h>

/* KEYS page: the 24 buttons of PicoDeck-ED-Keyboard, sent over Bluetooth. */

/* Fills the screen above the tab bar. Without telemetry no button is shown as
 * active. Returns true if it wants to be drawn again soon. */
bool keys_page_draw(bool telemetry, uint64_t now_ms);
void keys_page_touch(int x, int y);
