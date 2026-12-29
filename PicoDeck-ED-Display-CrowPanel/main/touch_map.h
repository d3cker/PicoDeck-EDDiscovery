#pragma once

#include <stdbool.h>

/*
 * Conversion from the readings of a resistive touch screen to pixels:
 * x = m[0] * raw_x + m[1] * raw_y + m[2], y the same with m[3] to m[5].
 * Plain C without ESP-IDF, so it can also be tested on a PC.
 */

typedef struct {
    int raw_x, raw_y;
    int x, y; /* where the finger was asked to touch */
} touch_point_t;

/* Finds the best m for the points. False, and m unchanged, if a point is more
 * than tolerance pixels off or if the points do not span the screen. */
bool touch_map_fit(const touch_point_t *points, int count, int tolerance,
                   float m[6]);
void touch_map_apply(const float m[6], int raw_x, int raw_y, int *x, int *y);
