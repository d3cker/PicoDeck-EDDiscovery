#include "theme.h"

#include "board.h"

/* The first one is the palette of the Pico devices. In every theme accent,
 * detail, good, and bad must be easy to tell apart, so good is not green in the
 * green theme and bad is not red in the pink one. */
const theme_t g_themes[THEME_COUNT] = {
    {
        .name = "ORANGE",
        .accent = RGB565(255, 127, 0),
        .detail = RGB565(40, 190, 220),
        .good = RGB565(42, 210, 96),
        .bad = RGB565(235, 48, 48),
        .panel = RGB565(28, 30, 34),
        .muted = RGB565(120, 124, 132),
    },
    {
        .name = "PURPLE",
        .accent = RGB565(180, 100, 255),
        .detail = RGB565(255, 200, 80),
        .good = RGB565(60, 220, 180),
        .bad = RGB565(255, 72, 88),
        .panel = RGB565(34, 26, 46),
        .muted = RGB565(142, 130, 162),
    },
    {
        .name = "BLUE",
        .accent = RGB565(50, 150, 255),
        .detail = RGB565(255, 176, 64),
        .good = RGB565(80, 220, 140),
        .bad = RGB565(255, 80, 64),
        .panel = RGB565(20, 30, 46),
        .muted = RGB565(118, 134, 158),
    },
    {
        .name = "GREEN",
        .accent = RGB565(70, 225, 90),
        .detail = RGB565(255, 200, 88),
        .good = RGB565(72, 200, 255),
        .bad = RGB565(255, 84, 56),
        .panel = RGB565(20, 36, 24),
        .muted = RGB565(118, 142, 122),
    },
    {
        .name = "PINK",
        .accent = RGB565(255, 85, 165),
        .detail = RGB565(96, 212, 240),
        .good = RGB565(120, 224, 144),
        .bad = RGB565(255, 128, 32),
        .panel = RGB565(42, 26, 36),
        .muted = RGB565(152, 128, 142),
    },
};
const theme_t *g_theme = &g_themes[0];

void theme_select(uint8_t index) {
    g_theme = &g_themes[index < THEME_COUNT ? index : 0];
}
