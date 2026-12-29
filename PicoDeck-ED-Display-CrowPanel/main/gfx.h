#pragma once

#include <stdbool.h>
#include <stdint.h>

/* 5x7 bitmap text and rectangles on an 800x480 RGB565 frame buffer. */

/* Starts a black frame. With upside_down everything is turned by 180 degrees;
 * the coordinates stay the same. */
void gfx_begin(uint16_t *frame_buffer, bool upside_down);
/* Starts a black strip, the rows top to bottom - 1 of a frame that is drawn in
 * parts. The coordinates stay those of the whole screen. */
void gfx_begin_strip(uint16_t *strip, int top, int bottom);
void gfx_rect(int x, int y, int width, int height, uint16_t color);
void gfx_outline(int x, int y, int width, int height, int thickness,
                 uint16_t color);
/* Upper-case text, like the RP2040 dashboard. */
void gfx_text(int x, int y, const char *text, int scale, uint16_t color);
/* Text exactly as given, for names and passwords. */
void gfx_text_exact(int x, int y, const char *text, int scale, uint16_t color);
void gfx_text_clipped(int x, int y, const char *text, int scale,
                      uint16_t color, int clip_x, int clip_width, bool exact);
void gfx_text_centered(int x, int y, int width, const char *text, int scale,
                       uint16_t color);
/* Icon with 2 bits of coverage per pixel, scaled smoothly to width x height. */
void gfx_icon(int x, int y, int width, int height, const uint8_t *mask,
              int mask_width, int mask_height, uint16_t color,
              uint16_t background);
int gfx_text_width(const char *text, int scale);
