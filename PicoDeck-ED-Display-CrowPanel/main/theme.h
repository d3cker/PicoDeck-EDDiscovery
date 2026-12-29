#pragma once

#include <stdint.h>

/* Color themes. Only white and black are the same in all of them. */

typedef struct {
    const char *name;
    uint16_t accent; /* frames, buttons, icons, main values */
    uint16_t detail; /* second color for values, contrasts with accent */
    uint16_t good;   /* connected, on, shields up */
    uint16_t bad;    /* errors and warnings */
    uint16_t panel;  /* dark areas */
    uint16_t muted;  /* labels, inactive parts */
} theme_t;

#define THEME_COUNT 5

extern const theme_t g_themes[THEME_COUNT];
/* Colors in use, never NULL. */
extern const theme_t *g_theme;

void theme_select(uint8_t index);
