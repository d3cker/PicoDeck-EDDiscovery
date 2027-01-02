#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Animated graphics for the 800x480 screen, together with the text of gfx.c:
 * stars, glow, orbits and the hyperspace tunnel. Plain C without ESP-IDF, so it
 * can also be compiled and looked at on a PC.
 */

/* Allocates the tables, about 420 KB. Call once. */
void fx_init(void);
/* For pages that never draw a corona or hyperspace tunnel. */
void fx_init_stars(void);
/* A frame is drawn in strips from top to bottom; every function here draws only
 * its part in the current strip. Call with the arguments of
 * gfx_begin_strip(). The rows must be even. */
void fx_begin(uint16_t *strip, int top, int bottom);
int fx_top(void);
int fx_bottom(void);
/* The row must be inside of the strip. */
uint16_t *fx_pixel_address(int x, int y);

/* Amounts are 0 to 32. */
uint16_t fx_mix(uint16_t from, uint16_t to, unsigned amount);
uint16_t fx_add(uint16_t color, uint16_t light);

void fx_blend(int x, int y, uint16_t color, unsigned amount);
/* Darkens a rectangle, for text on top of a picture. */
void fx_shade(int x, int y, int width, int height, unsigned amount);
void fx_line(int x0, int y0, int x1, int y1, uint16_t color, unsigned amount);
/* Ellipse around the center, dotted if gap > 1. */
void fx_ellipse(int cx, int cy, int rx, int ry, uint16_t color,
                unsigned amount, int gap);

/* Drifting star field behind everything. Only draws above bottom. */
void fx_starfield(uint32_t time_ms, int bottom);
/* Round glow, for small suns. */
void fx_glow(int cx, int cy, int radius, uint16_t color, unsigned amount);
/* Flickering corona from radius outwards; center on even coordinates. */
void fx_corona(int cx, int cy, int radius, uint16_t color, uint32_t time_ms,
               unsigned amount);
/* Whole screen. The phase moves the tunnel; amount fades it in. */
void fx_tunnel(uint32_t time_ms, uint16_t color, uint16_t second,
               unsigned amount);
/* Shaded ball for maps and lists, radius up to 24. */
void fx_ball(int cx, int cy, int radius, uint16_t color, bool glowing);

/* Deterministic pseudo-random numbers. */
uint32_t fx_hash(uint32_t value);
int fx_sin(int angle); /* 1024 steps per turn, result -1024 to 1024 */
int fx_cos(int angle);
