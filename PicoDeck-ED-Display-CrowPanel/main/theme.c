#include "theme.h"

#include "board.h"

/* The first one is the palette of the Pico devices. */
const theme_t g_themes[THEME_COUNT] = {
    {"ORANGE", RGB565(255, 127, 0), RGB565(40, 190, 220),
     RGB565(28, 30, 34), RGB565(120, 124, 132)},
    {"PURPLE", RGB565(180, 100, 255), RGB565(255, 150, 220),
     RGB565(34, 26, 46), RGB565(134, 122, 152)},
    {"BLUE", RGB565(50, 150, 255), RGB565(120, 230, 255),
     RGB565(20, 30, 46), RGB565(112, 128, 150)},
    {"GREEN", RGB565(70, 225, 90), RGB565(205, 240, 90),
     RGB565(20, 36, 24), RGB565(112, 136, 116)},
    {"PINK", RGB565(255, 85, 165), RGB565(255, 195, 120),
     RGB565(42, 26, 36), RGB565(146, 122, 134)},
};
const theme_t *g_theme = &g_themes[0];

void theme_select(uint8_t index) {
    g_theme = &g_themes[index < THEME_COUNT ? index : 0];
}
