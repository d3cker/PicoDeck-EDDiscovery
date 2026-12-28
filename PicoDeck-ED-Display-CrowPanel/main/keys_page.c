#include "keys_page.h"

#include <stdio.h>

#include "board.h"
#include "bt_keyboard.h"
#include "buttons.h"
#include "edd_buttons.h"
#include "esp_timer.h"
#include "gfx.h"
#include "icons.h"
#include "settings.h"

#define COLUMNS 6
#define TILE_WIDTH (LCD_WIDTH / COLUMNS)
#define TILE_HEIGHT 107
/* The icons are 56x44. */
#define ICON_DRAW_WIDTH 84
#define ICON_DRAW_HEIGHT 66
#define PRESSED_MS 250u

static int s_pressed = -1;
static uint64_t s_pressed_until_ms;

static void draw_tile(int index, bool active, bool usable) {
    const button_definition_t *button = &g_buttons[index];
    int x = (index % COLUMNS) * TILE_WIDTH + 2;
    int y = (index / COLUMNS) * TILE_HEIGHT + 2;
    int width = TILE_WIDTH - 4;
    int height = TILE_HEIGHT - 4;
    uint16_t color = !usable ? COLOR_MUTED
                   : active ? COLOR_WHITE : COLOR_ACCENT;
    uint16_t background = active ? COLOR_PANEL : COLOR_BLACK;

    if (active) gfx_rect(x, y, width, height, background);
    gfx_outline(x, y, width, height, active ? 3 : 1, color);
    gfx_icon(x + (width - ICON_DRAW_WIDTH) / 2, y + 1, ICON_DRAW_WIDTH,
             ICON_DRAW_HEIGHT, active ? button->icon_active
                                      : button->icon_normal,
             ICON_WIDTH, ICON_HEIGHT, color, background);
    if (button->label_top[0] && button->label_bottom[0]) {
        gfx_text_centered(x, y + 67, width, button->label_top, 2, color);
        gfx_text_centered(x, y + 84, width, button->label_bottom, 2, color);
    } else {
        gfx_text_centered(x, y + 76, width, button->label_top[0]
                          ? button->label_top : button->label_bottom, 2,
                          color);
    }
}

static void draw_notice(const char *title, const char *hint) {
    gfx_rect(90, 164, 620, 100, COLOR_BLACK);
    gfx_outline(90, 164, 620, 100, 3, COLOR_ACCENT);
    gfx_text_centered(90, 184, 620, title, 3, COLOR_ACCENT);
    gfx_text_exact(90 + (620 - gfx_text_width(hint, 2)) / 2, 226, hint, 2,
                   COLOR_WHITE);
}

bool keys_page_draw(bool telemetry, uint64_t now_ms) {
    bt_keyboard_state_t state = bt_keyboard_state();
    if (s_pressed >= 0 && now_ms >= s_pressed_until_ms) s_pressed = -1;
    for (int i = 0; i < (int)g_button_count; ++i)
        draw_tile(i, i == s_pressed ||
                     (telemetry && edd_button_active((uint8_t)i)),
                  state == BT_KEYBOARD_READY);
    if (state == BT_KEYBOARD_OFF)
        draw_notice("BLUETOOTH IS STARTING", "WAITING FOR WI-FI FIRST");
    else if (state == BT_KEYBOARD_WAITING) {
        char hint[64];
        snprintf(hint, sizeof(hint), "ADD \"%s\" IN WINDOWS BLUETOOTH",
                 g_settings.bt_name);
        draw_notice("KEYBOARD NOT CONNECTED", hint);
    } else if (state == BT_KEYBOARD_CONNECTED)
        draw_notice("CONNECTING", "ONE MOMENT");
    return s_pressed >= 0;
}

void keys_page_touch(int x, int y) {
    int column = x / TILE_WIDTH;
    int index = y / TILE_HEIGHT * COLUMNS + column;
    if (column >= COLUMNS || index >= (int)g_button_count) return;
    uint64_t now_ms = (uint64_t)esp_timer_get_time() / 1000u;
    if (!bt_keyboard_press(g_buttons[index].hid_usage, now_ms)) return;
    s_pressed = index;
    s_pressed_until_ms = now_ms + PRESSED_MS;
}
