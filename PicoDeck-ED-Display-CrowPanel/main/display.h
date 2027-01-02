#pragma once

#include <stdint.h>

void display_init(void);
/* Frame buffer that is not on screen; draw the whole next frame into it. */
uint16_t *display_back_buffer(void);
/* Frame buffer that is on screen. */
const uint16_t *display_front_buffer(void);
/* Show the back buffer at the next frame boundary and wait for the swap. */
void display_flip(void);
#ifdef SHIP_PANEL
void display_stats(uint32_t *refreshes, uint32_t *missed);
#ifdef PANEL_FNK0115N
unsigned display_pins_at_target(void);
#endif
#endif
