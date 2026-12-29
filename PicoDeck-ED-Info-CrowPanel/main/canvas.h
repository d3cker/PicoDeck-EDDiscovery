#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Draws a frame in strips that fit into the fast internal memory, and copies
 * them to the back buffer by DMA. About three times as fast as drawing into the
 * frame buffer in PSRAM.
 */

#define CANVAS_STRIP_HEIGHT 24

/* Call after display_init(). */
void canvas_init(void);
/* Calls draw() for every strip, from top to bottom, and shows the frame. draw()
 * uses gfx.h and fx.h with normal screen coordinates and must draw the same
 * each time. */
void canvas_show(void (*draw)(void *context), void *context, bool upside_down);
