#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ship.h"

/* Keep the white lettering from the module map. Names such as "Lightweight
 * Alloy" are present only in this image, not in the WebSocket tooltips. */
#define MAP_WIDTH 1536
#define MAP_HEIGHT 1280
typedef struct {
    int width, height;
    uint8_t bits[MAP_HEIGHT][MAP_WIDTH / 8];
} map_image_t;

/* Decodes in place on the HTTP worker. */
bool map_decode(map_image_t *image, uint8_t *png, size_t size);
bool map_matches(const map_image_t *image, const loadout_t *loadout);
bool map_pixel(const map_image_t *image, int x, int y);
