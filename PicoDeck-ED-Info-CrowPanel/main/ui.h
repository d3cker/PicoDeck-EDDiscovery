#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "system_info.h"
#include "websocket_client.h"

typedef enum {
    UI_SOUND_JUMP = 0,
    UI_SOUND_ARRIVAL,
    UI_SOUND_DISCOVERY,
    UI_SOUND_SCAN,
    UI_SOUND_LETTER,
    UI_SOUND_LINE,
} ui_sound_t;

/* The info must stay valid; it may only change between two frames. */
void ui_init(const system_info_t *info, void (*play)(ui_sound_t sound));
void ui_set_connection(bool wifi, websocket_state_t websocket);
void ui_show_setup(void);
/* From the game's status: the ship is in hyperspace. */
void ui_set_hyperspace(bool active);
void ui_touch(int x, int y);
/* Moves everything to the given time. Call once before each frame. */
void ui_prepare(uint64_t now_ms);
/* Draws the current strip. */
void ui_draw(void *context);
