#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "models.h"

/*
 * Draws the shaded 3D models of models.c: flat triangles with a depth buffer,
 * lamps, and laser beams. Plain C without ESP-IDF, like fx.c.
 */

#define ICON_WIDTH 52
#define ICON_HEIGHT 44
#define ICON_EMPTY 0x0821 /* this pixel does not belong to the picture */

/* Allocates the buffers. Call once. */
void solid_init(void);
/* Turns the model to the given time. Call once before each frame that shows it;
 * size is about half of its width in pixels. */
void solid_prepare(model_t model, int cx, int cy, int size, uint32_t time_ms);
/* Draws the prepared model into the current strip of fx.c. */
void solid_draw(void);

/* Small picture for lists, NULL while there is none. solid_make_icon() paints
 * one, which takes some milliseconds; not between prepare and draw. */
const uint16_t *solid_icon(model_t model);
void solid_make_icon(model_t model);

/* The same for samples of materials; slot is any number below MATERIAL_SLOTS. */
#define MATERIAL_WIDTH 26
#define MATERIAL_HEIGHT 22
#define MATERIAL_SLOTS 32
const uint16_t *solid_material(int slot);
void solid_make_material(int slot, shape_t shape, rgb_t color);
