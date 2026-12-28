#include "dashboard.h"

#include <stdio.h>
#include <string.h>

#include "board.h"
#include "bt_keyboard.h"
#include "gfx.h"
#include "keys_page.h"
#include "settings.h"
#include "setup_ui.h"

#define TAB_TOP 428
#define SCROLL_HOLD_MS 900u
#define SCROLL_PIXEL_MS 16u

static const char *const s_page_names[PAGE_COUNT] = {"ROUTE", "SHIP", "SYSTEM",
                                                     "INFO", "KEYS",
                                                     "SETUP"};
static const edd_state_t *s_data;
static page_t s_page;
static bool s_wifi;
static websocket_state_t s_websocket;
static uint64_t s_now_ms;
static bool s_scrolling;

static int scroll_offset(int overflow) {
    uint64_t travel_ms = (uint64_t)overflow * SCROLL_PIXEL_MS;
    uint64_t cycle_ms = 2u * (SCROLL_HOLD_MS + travel_ms);
    uint64_t phase = s_now_ms % cycle_ms;
    if (phase < SCROLL_HOLD_MS) return 0;
    phase -= SCROLL_HOLD_MS;
    if (phase < travel_ms) return (int)(phase / SCROLL_PIXEL_MS);
    phase -= travel_ms;
    if (phase < SCROLL_HOLD_MS) return overflow;
    phase -= SCROLL_HOLD_MS;
    return overflow - (int)(phase / SCROLL_PIXEL_MS);
}

static void value_area(int x, int y, int width, const char *value, int scale,
                       uint16_t color, bool center_if_short) {
    const char *shown = value && value[0] ? value : "-";
    int overflow = gfx_text_width(shown, scale) - width;
    int draw_x = x;
    if (overflow > 0) {
        s_scrolling = true;
        draw_x -= scroll_offset(overflow);
    } else if (center_if_short) {
        draw_x -= overflow / 2;
    }
    gfx_text_clipped(draw_x, y, shown, scale, color, x, width, false);
}

static void label_value(int x, int y, int width, const char *label,
                        const char *value, uint16_t color) {
    gfx_text(x, y, label, 3, COLOR_MUTED);
    value_area(x, y + 28, width, value, 4, color, false);
}

static void header(void) {
    const char *status = "RECONNECT";
    uint16_t color = COLOR_ACCENT;
    if (!s_wifi) {
        status = "WI-FI OFF";
        color = COLOR_RED;
    } else if (s_websocket == WS_OPEN) {
        status = "ONLINE";
        color = COLOR_GREEN;
    }
    gfx_rect(0, 0, LCD_WIDTH, 50, COLOR_PANEL);
    gfx_text(16, 15, "ED DISCOVERY", 3, COLOR_ACCENT);
    gfx_text_centered(0, 15, LCD_WIDTH, s_page_names[s_page], 3, COLOR_WHITE);
    gfx_text(LCD_WIDTH - 16 - gfx_text_width(status, 3), 15, status, 3, color);
    gfx_rect(0, 50, LCD_WIDTH, 3, COLOR_ACCENT);
}

static bool page_visible(page_t page) {
    if (page == PAGE_KEYS) return g_settings.keyboard && bt_keyboard_started();
    return page == PAGE_SETUP || g_settings.pages;
}

static int visible_pages(page_t pages[PAGE_COUNT]) {
    int count = 0;
    for (int i = 0; i < PAGE_COUNT; ++i)
        if (page_visible((page_t)i)) pages[count++] = (page_t)i;
    return count;
}

static void tabs(void) {
    page_t pages[PAGE_COUNT];
    int count = visible_pages(pages);
    int width = LCD_WIDTH / count;
    for (int i = 0; i < count; ++i) {
        bool active = pages[i] == s_page;
        int x = i * width;
        gfx_rect(x + 2, TAB_TOP, width - 4, LCD_HEIGHT - TAB_TOP,
                 active ? COLOR_ACCENT : COLOR_PANEL);
        gfx_text_centered(x, TAB_TOP + 16, width, s_page_names[pages[i]], 3,
                          active ? COLOR_BLACK : COLOR_ACCENT);
    }
}

static void pill(int x, int y, int width, const char *name, bool active,
                 bool warning) {
    uint16_t color = COLOR_MUTED;
    if (active) {
        color = warning ? COLOR_RED : COLOR_GREEN;
        gfx_rect(x, y, width, 40, color);
    } else {
        gfx_outline(x, y, width, 40, 2, color);
    }
    gfx_text_centered(x, y + 10, width, name, 3, active ? COLOR_BLACK : color);
}

static void draw_route(void) {
    gfx_text(16, 66, "DESTINATION", 3, COLOR_MUTED);
    value_area(16, 94, 768, s_data->route_target, 5, COLOR_WHITE, false);
    char jumps[16] = "-";
    if (s_data->remaining_jumps >= 0)
        snprintf(jumps, sizeof(jumps), "%d", s_data->remaining_jumps);
    gfx_text_centered(0, 146, LCD_WIDTH, jumps, 16, COLOR_ACCENT);
    gfx_text_centered(0, 268, LCD_WIDTH, "JUMPS REMAINING", 3, COLOR_MUTED);
    label_value(16, 304, 372, "CURRENT", s_data->system, COLOR_DETAIL);
    label_value(412, 304, 372, "NEXT", s_data->next_system, COLOR_DETAIL);
    pill(8, 378, 190, "SHIELDS", s_data->shields_up, false);
    pill(206, 378, 190, "MASS LOCK", s_data->mass_locked, true);
    pill(404, 378, 190, "LOW FUEL", s_data->low_fuel, true);
    pill(602, 378, 190, "DANGER", s_data->danger || s_data->interdicted, true);
}

static void draw_ship(void) {
    value_area(16, 70, 768, s_data->ship, 5, COLOR_WHITE, true);
    label_value(32, 128, 200, "FUEL", s_data->fuel, COLOR_ACCENT);
    label_value(256, 128, 270, "TANK", s_data->tank_size, COLOR_WHITE);
    label_value(548, 128, 230, "RANGE", s_data->jump_range, COLOR_DETAIL);
    label_value(32, 212, 200, "CARGO", s_data->cargo, COLOR_WHITE);
    label_value(256, 212, 270, "MODE", s_data->mode, COLOR_WHITE);
    label_value(548, 212, 230, "LEGAL", s_data->legal_state, COLOR_WHITE);
    char pips[48];
    snprintf(pips, sizeof(pips), "SYS %d  ENG %d  WEP %d", s_data->pips[0],
             s_data->pips[1], s_data->pips[2]);
    gfx_text_centered(0, 310, LCD_WIDTH, pips, 5, COLOR_ACCENT);
    pill(80, 378, 300, "OVERHEAT", s_data->overheat, true);
    pill(420, 378, 300, "INTERDICT", s_data->interdicted, true);
}

static void draw_system(void) {
    value_area(16, 74, 768, s_data->system, 6, COLOR_ACCENT, true);
    label_value(32, 144, 350, "BODY", s_data->body, COLOR_WHITE);
    label_value(416, 144, 352, "STATION", s_data->station, COLOR_WHITE);
    label_value(32, 238, 350, "ALLEGIANCE", s_data->allegiance, COLOR_DETAIL);
    label_value(416, 238, 352, "ECONOMY", s_data->economy, COLOR_DETAIL);
    label_value(32, 332, 350, "SECURITY", s_data->security, COLOR_WHITE);
    label_value(416, 332, 352, "SOL DIST", s_data->sol_dist, COLOR_WHITE);
}

static void draw_info(void) {
    gfx_text(32, 70, "COMMANDER", 3, COLOR_MUTED);
    value_area(32, 98, 736, s_data->commander, 5, COLOR_ACCENT, false);
    label_value(32, 158, 350, "GAME MODE", s_data->game_mode, COLOR_DETAIL);
    label_value(416, 158, 352, "FLIGHT STATE", s_data->mode, COLOR_DETAIL);
    label_value(32, 248, 350, "CREDITS", s_data->credits, COLOR_WHITE);
    label_value(416, 248, 352, "SOL DIST", s_data->sol_dist, COLOR_WHITE);
    label_value(32, 338, 736, "CURRENT SYSTEM", s_data->system, COLOR_WHITE);
}

void dashboard_set_connection(bool wifi, websocket_state_t websocket) {
    s_wifi = wifi;
    s_websocket = websocket;
}

void dashboard_select_page(page_t page) {
    if (page < PAGE_COUNT) s_page = page;
}

void dashboard_touch(int x, int y) {
    if (setup_ui_dialog_open()) {
        setup_ui_touch_dialog(x, y);
    } else if (y >= TAB_TOP) {
        page_t pages[PAGE_COUNT];
        int count = visible_pages(pages);
        int tab = x / (LCD_WIDTH / count);
        if (tab < count) dashboard_select_page(pages[tab]);
    } else if (s_page == PAGE_KEYS) {
        keys_page_touch(x, y);
    } else if (s_page == PAGE_SETUP) {
        setup_ui_touch_page(x, y);
    } else {
        /* As on the Pico: a touch anywhere shows the next telemetry page. */
        s_page = (page_t)((s_page + 1) % PAGE_KEYS);
    }
}

bool dashboard_draw(const edd_state_t *state, uint64_t now_ms) {
    s_data = state;
    s_now_ms = now_ms;
    s_scrolling = false;
    if (setup_ui_dialog_open()) {
        setup_ui_draw_dialog();
        return false;
    }
    if (s_page == PAGE_KEYS) {
        /* No header: the buttons use the space. */
        bool again = keys_page_draw(s_websocket == WS_OPEN, now_ms);
        tabs();
        return again;
    }
    switch (s_page) {
    case PAGE_ROUTE: draw_route(); break;
    case PAGE_SHIP: draw_ship(); break;
    case PAGE_SYSTEM: draw_system(); break;
    case PAGE_INFO: draw_info(); break;
    default: setup_ui_draw_page(); break;
    }
    header();
    tabs();
    return s_scrolling;
}
