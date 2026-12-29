#pragma once

#include <stdint.h>

#include "globe.h"

/* Paints one globe at a time in the background, so that the screen keeps
 * moving. Call all functions between two frames. */
void painter_init(void);
/* The latest request wins; repeating it costs nothing. */
void painter_request(uint32_t key, const globe_style_t *style);
/* The finished globe of this key, or NULL. Valid until the next call. */
const globe_t *painter_get(uint32_t key);
