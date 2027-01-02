#include "setup_ui.h"

#include <stdio.h>
#include <string.h>

#include "board.h"
#include "bt_keyboard.h"
#include "esp_system.h"
#include "gfx.h"
#include "host_finder.h"
#include "lwip/inet.h"
#include "net_wifi.h"
#include "panel_io.h"
#include "settings.h"
#include "sound.h"
#if PANEL_TOUCH_RESISTIVE
#include "esp_timer.h"
#include "touch_map.h"
#endif

/* 0 for a firmware without game pages, alarms and Bluetooth keyboard */
#ifndef SETUP_FULL_PANEL
#define SETUP_FULL_PANEL 1
#endif

typedef enum {
    DIALOG_NONE = 0,
    DIALOG_NETWORKS,
    DIALOG_SSID,
    DIALOG_PASSWORD,
    DIALOG_HOST,
    DIALOG_SOUNDS,
    DIALOG_PANEL,
    DIALOG_BT_NAME,
    DIALOG_CALIBRATION,
} dialog_t;

typedef struct {
    int x, y, width, height;
} area_t;

#define ROWS_PER_PAGE 5
#define ROW_HEIGHT 66
#define ROW_TOP 60
#define KEY_TOP 130
#define KEY_HEIGHT 70

static dialog_t s_dialog;
static websocket_state_t s_websocket;
static net_wifi_state_t s_last_wifi;
static host_finder_state_t s_last_finder;
static char s_last_error[24];
static bool s_last_scanning;
static bool s_host_changed;
static bool s_auto_find_done;

static size_t s_list_page;
static char s_new_ssid[33];
static char s_text[65];
static size_t s_text_capacity;
static bool s_shift;
static bool s_symbols;
static bool s_reveal;
static const char *s_notice;

/* SETUP page buttons */
static const area_t BUTTON_NETWORK = {500, 66, 284, 52};
static const area_t BUTTON_ADDRESS = {500, 176, 284, 52};
static const area_t BUTTON_FIND = {500, 236, 284, 52};
static const area_t BUTTON_DIMMER = {500, 298, 60, 46};
static const area_t BUTTON_BRIGHTER = {724, 298, 60, 46};
static const area_t BUTTON_SOUNDS = {16, 354, 376, 46};
static const area_t BUTTON_PANEL = {408, 354, 376, 46};

/* Dialog buttons */
static const area_t BUTTON_BACK = {12, 408, 180, 60};
static const area_t BUTTON_OTHER = {204, 408, 180, 60};
static const area_t BUTTON_RESCAN = {396, 408, 180, 60};
static const area_t BUTTON_MORE = {588, 408, 200, 60};
static const area_t BUTTON_REVEAL = {660, 62, 128, 54};
static const area_t SWITCH_FLIP = {12, 146, 382, 74};
static const area_t SWITCH_PAGES = {406, 146, 382, 74};
static const area_t SWITCH_KEYBOARD = {12, 230, 382, 74};
static const area_t BUTTON_BT_NAME = {406, 230, 382, 74};
static const area_t BUTTON_BUZZER = {204, 408, 286, 60};
static const area_t BUTTON_SPEAKER = {502, 408, 286, 60};
static const area_t BUTTON_CALIBRATE = {438, 408, 350, 60};

static bool inside(const area_t *area, int x, int y) {
    return x >= area->x && x < area->x + area->width && y >= area->y &&
           y < area->y + area->height;
}

static void button(const area_t *area, const char *label, uint16_t color) {
    gfx_rect(area->x, area->y, area->width, area->height, COLOR_PANEL);
    gfx_outline(area->x, area->y, area->width, area->height, 2, color);
    gfx_text_centered(area->x, area->y + (area->height - 21) / 2, area->width,
                      label, 3, color);
}

/* ---- SETUP page --------------------------------------------------------- */

static void field(int y, const char *label, const char *value, bool exact) {
    gfx_text(16, y, label, 2, COLOR_MUTED);
    gfx_text_clipped(16, y + 20, value[0] ? value : "-", 3, COLOR_WHITE, 16,
                     470, exact);
}

void setup_ui_draw_page(void) {
    const char *status;
    uint16_t color = COLOR_ACCENT;
    net_wifi_state_t wifi = net_wifi_state();

    field(66, "WI-FI NETWORK", g_settings.ssid, true);
    if (wifi == NET_WIFI_CONNECTED) {
        status = "CONNECTED";
        color = COLOR_GOOD;
    } else if (wifi == NET_WIFI_UNCONFIGURED) {
        status = "CHOOSE A NETWORK";
    } else {
        status = net_wifi_error()[0] ? net_wifi_error() : "CONNECTING";
        if (net_wifi_error()[0]) color = COLOR_BAD;
    }
    gfx_text(16, 116, status, 2, color);
    button(&BUTTON_NETWORK, "WI-FI NETWORK", COLOR_ACCENT);

    char host[32] = "";
    if (g_settings.host[0])
        snprintf(host, sizeof(host), "%s:%u", g_settings.host,
                 (unsigned)EDDISCOVERY_PORT);
    field(176, "EDDISCOVERY PC", host, true);
    color = COLOR_ACCENT;
    if (host_finder_state() == HOST_FINDER_RUNNING) {
        status = "SEARCHING THE NETWORK";
    } else if (s_websocket == WS_OPEN) {
        status = "CONNECTED";
        color = COLOR_GOOD;
    } else if (host_finder_state() == HOST_FINDER_NOT_FOUND) {
        status = "NO PC FOUND WITH PORT 6502 OPEN";
        color = COLOR_BAD;
    } else if (wifi != NET_WIFI_CONNECTED) {
        status = "WAITING FOR WI-FI";
    } else if (!g_settings.host[0]) {
        status = "FIND THE PC OR ENTER ITS ADDRESS";
    } else {
        status = "CONNECTING";
    }
    gfx_text(16, 226, status, 2, color);
    button(&BUTTON_ADDRESS, "PC ADDRESS", COLOR_ACCENT);
    button(&BUTTON_FIND, "FIND PC",
           wifi == NET_WIFI_CONNECTED ? COLOR_ACCENT : COLOR_MUTED);

    field(262, "PANEL ADDRESS", net_wifi_ip(), true);

    gfx_text(16, 318, "BRIGHTNESS", 2, COLOR_MUTED);
    button(&BUTTON_DIMMER, "-", COLOR_ACCENT);
    button(&BUTTON_BRIGHTER, "+", COLOR_ACCENT);
    for (int i = 0; i < BRIGHTNESS_LEVELS; ++i)
        gfx_rect(572 + i * 29, 307, 24, 28,
                 i < g_settings.brightness ? COLOR_ACCENT : COLOR_PANEL);

    button(&BUTTON_SOUNDS, "SOUNDS", COLOR_ACCENT);
    button(&BUTTON_PANEL, SETUP_FULL_PANEL ? "SCREEN AND KEYBOARD"
                                           : "SCREEN AND THEMES", COLOR_ACCENT);

    gfx_text(16, 407, "ENABLE THE EDDISCOVERY WEB SERVER AND ALLOW TCP 6502 IN "
             "WINDOWS", 2, COLOR_MUTED);
}

static void set_brightness(int level) {
    if (level < 1 || level > BRIGHTNESS_LEVELS ||
        level == g_settings.brightness) return;
    g_settings.brightness = (uint8_t)level;
    panel_backlight_set(g_settings.brightness);
    settings_save();
}

static void open_text(dialog_t dialog, const char *initial, size_t capacity) {
    s_dialog = dialog;
    s_text_capacity = capacity;
    strlcpy(s_text, initial, capacity);
    s_shift = s_symbols = s_reveal = false;
}

static void open_networks(void) {
    s_dialog = DIALOG_NETWORKS;
    s_list_page = 0;
    net_wifi_scan_begin();
}

void setup_ui_touch_page(int x, int y) {
    if (inside(&BUTTON_NETWORK, x, y)) {
        open_networks();
    } else if (inside(&BUTTON_ADDRESS, x, y)) {
        open_text(DIALOG_HOST, g_settings.host, sizeof(g_settings.host));
    } else if (inside(&BUTTON_FIND, x, y)) {
        host_finder_start(net_wifi_ip());
    } else if (inside(&BUTTON_DIMMER, x, y)) {
        set_brightness(g_settings.brightness - 1);
    } else if (inside(&BUTTON_BRIGHTER, x, y)) {
        set_brightness(g_settings.brightness + 1);
    } else if (inside(&BUTTON_SOUNDS, x, y)) {
        s_dialog = DIALOG_SOUNDS;
    } else if (inside(&BUTTON_PANEL, x, y)) {
        s_dialog = DIALOG_PANEL;
        s_notice = NULL;
    }
}

/* ---- Dialogs ------------------------------------------------------------ */

bool setup_ui_dialog_open(void) { return s_dialog != DIALOG_NONE; }

static void dialog_title(const char *title) {
    gfx_rect(0, 0, LCD_WIDTH, 48, COLOR_PANEL);
    gfx_text(16, 14, title, 3, COLOR_ACCENT);
    gfx_rect(0, 48, LCD_WIDTH, 3, COLOR_ACCENT);
}

/* The first switch is for all sounds, the others are sound groups. */
static const struct {
    const char *name;
    int group;
    sound_t sample;
} SOUND_SWITCHES[] = {
#if defined(SHIP_PANEL)
    {"ALL SOUNDS", -1, SOUND_FLIGHT},
    {"TOUCH", SOUND_GROUP_TOUCH, SOUND_TOUCH},
    {"SHIP", SOUND_GROUP_FLIGHT, SOUND_FLIGHT},
    {"DRIVE", SOUND_GROUP_DRIVE, SOUND_DRIVE},
    {"POWER", SOUND_GROUP_POWER, SOUND_POWER},
    {"CORE", SOUND_GROUP_CORE, SOUND_CORE},
    {"BAYS", SOUND_GROUP_BAYS, SOUND_BAYS},
    {"GUNS / UTILITY", SOUND_GROUP_GUNS, SOUND_GUNS},
#else
    {"ALL SOUNDS", -1, SOUND_ROUTE},
    {"TOUCH", SOUND_GROUP_TOUCH, SOUND_TOUCH},
#if !SETUP_FULL_PANEL
    {"JUMPS", SOUND_GROUP_JUMPS, SOUND_JUMP},
    {"NEW FINDS", SOUND_GROUP_SCAN, SOUND_SCAN},
    {"TELETYPE", SOUND_GROUP_LETTERS, SOUND_LINE},
#else
    {"JUMPS LEFT", SOUND_GROUP_JUMPS, SOUND_JUMP},
    {"SHIELDS", SOUND_GROUP_SHIELDS, SOUND_SHIELDS_DOWN},
    {"LOW FUEL", SOUND_GROUP_LOW_FUEL, SOUND_LOW_FUEL},
    {"OVERHEAT", SOUND_GROUP_OVERHEAT, SOUND_OVERHEAT},
    {"DANGER", SOUND_GROUP_DANGER, SOUND_DANGER},
    {"INTERDICT", SOUND_GROUP_INTERDICT, SOUND_INTERDICT},
#endif
#endif
};
#define SOUND_SWITCH_COUNT \
    ((int)(sizeof(SOUND_SWITCHES) / sizeof(SOUND_SWITCHES[0])))

static area_t sound_switch_area(int index) {
    return (area_t){12 + (index % 2) * 394, 64 + (index / 2) * 84, 382, 74};
}

static void draw_switch(const area_t *area, const char *name, bool on,
                        bool effective) {
    gfx_rect(area->x, area->y, area->width, area->height, COLOR_PANEL);
    gfx_text(area->x + 20, area->y + 26, name, 3,
             effective ? COLOR_WHITE : COLOR_MUTED);
    int x = area->x + area->width - 90;
    if (effective)
        gfx_rect(x, area->y + 15, 74, 44, COLOR_GOOD);
    else
        gfx_outline(x, area->y + 15, 74, 44, 2, COLOR_MUTED);
    gfx_text_centered(x, area->y + 27, 74, on ? "ON" : "OFF", 3,
                      effective ? COLOR_BLACK : COLOR_MUTED);
}

static void draw_sounds(void) {
    dialog_title("SOUNDS");
    for (int i = 0; i < SOUND_SWITCH_COUNT; ++i) {
        area_t area = sound_switch_area(i);
        int group = SOUND_SWITCHES[i].group;
        bool on = group < 0 ? g_settings.sound_on
                            : (g_settings.sound_groups >> group) & 1u;
        draw_switch(&area, SOUND_SWITCHES[i].name, on,
                    on && g_settings.sound_on);
    }
    button(&BUTTON_BACK, "DONE", COLOR_WHITE);
    if (!PANEL_HAS_BUZZER) return;
    button(&BUTTON_BUZZER, "BUZZER",
           g_settings.sound_speaker ? COLOR_MUTED : COLOR_GOOD);
    button(&BUTTON_SPEAKER, "SPEAKER",
           g_settings.sound_speaker ? COLOR_GOOD : COLOR_MUTED);
}

/* Plays a sample of whatever was turned on. */
static void touch_sounds(int x, int y) {
    if (inside(&BUTTON_BACK, x, y)) {
        s_dialog = DIALOG_NONE;
        return;
    }
    if (PANEL_HAS_BUZZER &&
        (inside(&BUTTON_BUZZER, x, y) || inside(&BUTTON_SPEAKER, x, y))) {
        g_settings.sound_speaker = inside(&BUTTON_SPEAKER, x, y);
        settings_save();
#ifdef SHIP_PANEL
        sound_play(SOUND_BAYS);
#else
        sound_play(SOUND_ARRIVED);
#endif
        return;
    }
    for (int i = 0; i < SOUND_SWITCH_COUNT; ++i) {
        area_t area = sound_switch_area(i);
        if (!inside(&area, x, y)) continue;
        if (SOUND_SWITCHES[i].group < 0)
            g_settings.sound_on = !g_settings.sound_on;
        else
            g_settings.sound_groups ^= 1u << SOUND_SWITCHES[i].group;
        settings_save();
        sound_play(SOUND_SWITCHES[i].sample);
        return;
    }
}

/* ---- Touch calibration -------------------------------------------------- */

#if PANEL_TOUCH_RESISTIVE
#define CALIBRATION_TIMEOUT_US (25 * 1000000ll)
#define CALIBRATION_TOLERANCE 16

/* Four corners, and the middle as a check */
static const struct {
    int x, y;
} TARGETS[] = {{60, 60}, {740, 60}, {740, 420}, {60, 420}, {400, 240}};
#define TARGET_COUNT ((int)(sizeof(TARGETS) / sizeof(TARGETS[0])))

static touch_point_t s_points[TARGET_COUNT];
static int s_point_count;
static bool s_calibration_failed;
static int64_t s_calibration_end;

static void start_calibration(void) {
    s_dialog = DIALOG_CALIBRATION;
    s_point_count = 0;
    s_calibration_failed = false;
    s_calibration_end = esp_timer_get_time() + CALIBRATION_TIMEOUT_US;
}

static void draw_calibration(void) {
    int x = TARGETS[s_point_count].x, y = TARGETS[s_point_count].y;
    int text = s_point_count == TARGET_COUNT - 1 ? 300 : 200;
    gfx_text_centered(0, text, LCD_WIDTH, "TOUCH THE CROSS", 4, COLOR_WHITE);
    gfx_text_centered(0, text + 44, LCD_WIDTH,
                      s_calibration_failed ? "NOT PRECISE ENOUGH, ONCE MORE"
                                           : "BEST WITH A PEN OR A FINGERNAIL",
                      2, s_calibration_failed ? COLOR_BAD : COLOR_MUTED);
    gfx_text_centered(0, text + 72, LCD_WIDTH,
                      "WAIT 25 SECONDS TO CHANGE NOTHING", 2, COLOR_MUTED);
    gfx_rect(x - 24, y - 1, 49, 3, COLOR_ACCENT);
    gfx_rect(x - 1, y - 24, 3, 49, COLOR_ACCENT);
    gfx_outline(x - 12, y - 12, 25, 25, 2, COLOR_ACCENT);
}

/* The position is not reliable yet, only the reading behind it counts. */
static void touch_calibration(void) {
    touch_point_t *point = &s_points[s_point_count];
    if (!panel_touch_raw(&point->raw_x, &point->raw_y)) return;
    s_calibration_end = esp_timer_get_time() + CALIBRATION_TIMEOUT_US;
    point->x = TARGETS[s_point_count].x;
    point->y = TARGETS[s_point_count].y;
    if (g_settings.upside_down) {
        point->x = LCD_WIDTH - 1 - point->x;
        point->y = LCD_HEIGHT - 1 - point->y;
    }
    if (++s_point_count < TARGET_COUNT) return;
    s_point_count = 0;
    if (touch_map_fit(s_points, TARGET_COUNT, CALIBRATION_TOLERANCE,
                      g_settings.touch_map)) {
        g_settings.touch_calibrated = true;
        settings_save();
        s_dialog = DIALOG_NONE;
    } else {
        s_calibration_failed = true;
    }
}

static bool calibration_timeout(void) {
    if (s_dialog != DIALOG_CALIBRATION ||
        esp_timer_get_time() < s_calibration_end) return false;
    s_dialog = DIALOG_NONE;
    return true;
}
#else
static void start_calibration(void) {}
static void draw_calibration(void) {}
static void touch_calibration(void) {}
static bool calibration_timeout(void) { return false; }
#endif

/* ---- Screen dialog ------------------------------------------------------ */

static area_t theme_area(int index) {
    return (area_t){12 + index * 156, 62, 150, 74};
}

static bool restart_needed(void) {
    return g_settings.keyboard != bt_keyboard_started();
}

static void draw_panel(void) {
    dialog_title(SETUP_FULL_PANEL ? "SCREEN AND KEYBOARD"
                                  : "SCREEN AND THEMES");
    for (int i = 0; i < THEME_COUNT; ++i) {
        area_t area = theme_area(i);
        gfx_rect(area.x, area.y, area.width, area.height, g_themes[i].accent);
        gfx_text_centered(area.x, area.y + 26, area.width, g_themes[i].name, 3,
                          COLOR_BLACK);
        if (i == g_settings.theme)
            gfx_outline(area.x, area.y, area.width, area.height, 5,
                        COLOR_WHITE);
    }
    draw_switch(&SWITCH_FLIP, "UPSIDE DOWN", g_settings.upside_down,
                g_settings.upside_down);
#if SETUP_FULL_PANEL
    draw_switch(&SWITCH_PAGES, "GAME PAGES", g_settings.pages,
                g_settings.pages);
    draw_switch(&SWITCH_KEYBOARD, "KEYBOARD", g_settings.keyboard,
                g_settings.keyboard);

    const area_t *area = &BUTTON_BT_NAME;
    uint16_t color = g_settings.keyboard ? COLOR_ACCENT : COLOR_MUTED;
    gfx_rect(area->x, area->y, area->width, area->height, COLOR_PANEL);
    gfx_outline(area->x, area->y, area->width, area->height, 2, color);
    gfx_text(area->x + 20, area->y + 12, "BLUETOOTH NAME", 2, COLOR_MUTED);
    gfx_text_exact(area->x + 20, area->y + 38, g_settings.bt_name, 3,
                   g_settings.keyboard ? COLOR_WHITE : COLOR_MUTED);

    gfx_text(16, 322, "GAME PAGES: ROUTE, SHIP, SYSTEM, INFO", 2, COLOR_MUTED);
    gfx_text(16, 346, "KEYBOARD OFF ALSO TURNS BLUETOOTH OFF", 2, COLOR_MUTED);
#endif
    if (s_notice) gfx_text(16, 374, s_notice, 2, COLOR_ACCENT);
    button(&BUTTON_BACK, restart_needed() ? "RESTART" : "DONE", COLOR_WHITE);
    if (PANEL_TOUCH_RESISTIVE)
        button(&BUTTON_CALIBRATE, "CALIBRATE TOUCH", COLOR_ACCENT);
}

static void touch_panel(int x, int y) {
    s_notice = NULL;
    for (int i = 0; i < THEME_COUNT; ++i) {
        area_t area = theme_area(i);
        if (!inside(&area, x, y)) continue;
        g_settings.theme = (uint8_t)i;
        theme_select(g_settings.theme);
        settings_save();
        return;
    }
    if (inside(&BUTTON_BACK, x, y)) {
        /* Bluetooth can only be added or removed at start-up. */
        if (restart_needed()) esp_restart();
        s_dialog = DIALOG_NONE;
    } else if (PANEL_TOUCH_RESISTIVE && inside(&BUTTON_CALIBRATE, x, y)) {
        start_calibration();
    } else if (inside(&SWITCH_FLIP, x, y)) {
        g_settings.upside_down = !g_settings.upside_down;
        settings_save();
#if SETUP_FULL_PANEL
    } else if (inside(&SWITCH_PAGES, x, y) ||
               inside(&SWITCH_KEYBOARD, x, y)) {
        bool pages = inside(&SWITCH_PAGES, x, y);
        bool *changed = pages ? &g_settings.pages : &g_settings.keyboard;
        bool other = pages ? g_settings.keyboard : g_settings.pages;
        if (*changed && !other) {
            s_notice = "GAME PAGES OR KEYBOARD MUST STAY ON";
            return;
        }
        *changed = !*changed;
        settings_save();
    } else if (inside(&BUTTON_BT_NAME, x, y) && g_settings.keyboard) {
        open_text(DIALOG_BT_NAME, g_settings.bt_name,
                  sizeof(g_settings.bt_name));
#endif
    }
}

static void draw_networks(void) {
    const net_wifi_network_t *networks;
    size_t count = net_wifi_scan_results(&networks);
    dialog_title("CHOOSE WI-FI NETWORK");
    if (net_wifi_scan_running()) {
        gfx_text_centered(0, 210, LCD_WIDTH, "SCANNING", 4, COLOR_WHITE);
    } else if (!count) {
        gfx_text_centered(0, 210, LCD_WIDTH, "NO NETWORKS FOUND", 4,
                          COLOR_WHITE);
    } else {
        for (size_t row = 0; row < ROWS_PER_PAGE; ++row) {
            size_t index = s_list_page * ROWS_PER_PAGE + row;
            if (index >= count) break;
            const net_wifi_network_t *network = &networks[index];
            int y = ROW_TOP + (int)row * ROW_HEIGHT;
            gfx_rect(12, y, 776, ROW_HEIGHT - 6, COLOR_PANEL);
            gfx_text_clipped(28, y + 19, network->ssid, 3, COLOR_WHITE, 28,
                             580, true);
            if (!network->secured)
                gfx_text(630, y + 23, "OPEN", 2, COLOR_DETAIL);
            int bars = network->rssi >= -55 ? 4 : network->rssi >= -67 ? 3
                       : network->rssi >= -78 ? 2 : 1;
            for (int bar = 0; bar < 4; ++bar) {
                int height = 8 + bar * 8;
                gfx_rect(710 + bar * 16, y + 46 - height, 11, height,
                         bar < bars ? COLOR_ACCENT : COLOR_MUTED);
            }
        }
    }
    button(&BUTTON_BACK, "CANCEL", COLOR_WHITE);
    button(&BUTTON_OTHER, "OTHER", COLOR_ACCENT);
    button(&BUTTON_RESCAN, "RESCAN", COLOR_ACCENT);
    button(&BUTTON_MORE, "MORE",
           count > ROWS_PER_PAGE ? COLOR_ACCENT : COLOR_MUTED);
}

static void connect_to(const char *ssid, const char *password) {
    strlcpy(g_settings.ssid, ssid, sizeof(g_settings.ssid));
    strlcpy(g_settings.password, password, sizeof(g_settings.password));
    settings_save();
    net_wifi_scan_end();
    net_wifi_apply_settings();
    s_auto_find_done = false;
    s_dialog = DIALOG_NONE;
}

static void touch_networks(int x, int y) {
    const net_wifi_network_t *networks;
    size_t count = net_wifi_scan_results(&networks);
    if (inside(&BUTTON_BACK, x, y)) {
        net_wifi_scan_end();
        s_dialog = DIALOG_NONE;
    } else if (inside(&BUTTON_OTHER, x, y)) {
        open_text(DIALOG_SSID, "", sizeof(s_new_ssid));
    } else if (inside(&BUTTON_RESCAN, x, y)) {
        s_list_page = 0;
        net_wifi_scan_begin();
    } else if (inside(&BUTTON_MORE, x, y)) {
        if (++s_list_page * ROWS_PER_PAGE >= count) s_list_page = 0;
    } else if (!net_wifi_scan_running() && y >= ROW_TOP &&
               y < ROW_TOP + ROWS_PER_PAGE * ROW_HEIGHT) {
        size_t index = s_list_page * ROWS_PER_PAGE +
                       (size_t)(y - ROW_TOP) / ROW_HEIGHT;
        if (index >= count) return;
        strlcpy(s_new_ssid, networks[index].ssid, sizeof(s_new_ssid));
        if (networks[index].secured)
            open_text(DIALOG_PASSWORD, "", sizeof(s_text));
        else
            connect_to(s_new_ssid, "");
    }
}

/* Keyboard. Control characters mark the special keys. */
#define KEY_SHIFT '\1'
#define KEY_DELETE '\2'
#define KEY_SYMBOLS '\3'
#define KEY_CANCEL '\4'
#define KEY_ACCEPT '\5'

typedef struct {
    char code;
    area_t area;
} keyboard_key_t;

static size_t build_keys(keyboard_key_t *keys) {
    static const char *const lower[] = {"1234567890", "qwertyuiop",
                                        "asdfghjkl", "zxcvbnm"};
    static const char *const upper[] = {"1234567890", "QWERTYUIOP",
                                        "ASDFGHJKL", "ZXCVBNM"};
    static const char *const symbols[] = {"1234567890", "!@#$%^&*()",
                                          "-_=+[]{};", ":'\",.?/"};
    static const char *const more[] = {"1234567890", "!@#$%^&*()",
                                       "-_=+[]{};", "\\|<>~`&"};
    const char *const *rows = s_symbols ? (s_shift ? more : symbols)
                                        : (s_shift ? upper : lower);
    size_t count = 0;
    for (int row = 0; row < 4; ++row) {
        int length = (int)strlen(rows[row]);
        int left = (LCD_WIDTH - length * 80) / 2;
        int y = KEY_TOP + row * KEY_HEIGHT;
        for (int i = 0; i < length; ++i)
            keys[count++] = (keyboard_key_t){rows[row][i],
                {left + i * 80 + 2, y + 2, 76, KEY_HEIGHT - 4}};
    }
    int y = KEY_TOP + 3 * KEY_HEIGHT + 2;
    keys[count++] = (keyboard_key_t){KEY_SHIFT, {2, y, 116, KEY_HEIGHT - 4}};
    keys[count++] = (keyboard_key_t){KEY_DELETE, {682, y, 116, KEY_HEIGHT - 4}};
    y += KEY_HEIGHT;
    keys[count++] = (keyboard_key_t){KEY_CANCEL, {2, y, 156, KEY_HEIGHT - 4}};
    keys[count++] = (keyboard_key_t){KEY_SYMBOLS, {162, y, 116, KEY_HEIGHT - 4}};
    keys[count++] = (keyboard_key_t){' ', {282, y, 356, KEY_HEIGHT - 4}};
    keys[count++] = (keyboard_key_t){KEY_ACCEPT, {642, y, 156, KEY_HEIGHT - 4}};
    return count;
}

static size_t build_keypad(keyboard_key_t *keys) {
    static const char digits[] = "123456789.0";
    size_t count = 0;
    for (int i = 0; digits[i]; ++i)
        keys[count++] = (keyboard_key_t){digits[i],
            {130 + (i % 3) * 120, KEY_TOP + (i / 3) * 85, 112, 78}};
    keys[count++] = (keyboard_key_t){KEY_DELETE, {370, KEY_TOP + 255, 112, 78}};
    keys[count++] = (keyboard_key_t){KEY_ACCEPT, {510, KEY_TOP, 160, 163}};
    keys[count++] = (keyboard_key_t){KEY_CANCEL, {510, KEY_TOP + 170, 160, 163}};
    return count;
}

static size_t current_keys(keyboard_key_t *keys) {
    return s_dialog == DIALOG_HOST ? build_keypad(keys) : build_keys(keys);
}

static bool text_acceptable(void) {
    size_t length = strlen(s_text);
    struct in_addr address;
    switch (s_dialog) {
    case DIALOG_SSID: return length >= 1;
    case DIALOG_BT_NAME: return s_text[strspn(s_text, " ")] != 0;
    /* WPA passphrases have 8 to 63 characters, a raw key has 64. Empty is
     * accepted for a manually entered open network. */
    case DIALOG_PASSWORD: return length >= 8 || length == 0;
    case DIALOG_HOST: {
        unsigned a, b, c, d;
        char rest;
        return sscanf(s_text, "%u.%u.%u.%u%c", &a, &b, &c, &d, &rest) == 4 &&
               inet_aton(s_text, &address);
    }
    default: return false;
    }
}

static void draw_text_entry(void) {
    char title[64];
    if (s_dialog == DIALOG_SSID)
        strcpy(title, "NETWORK NAME");
    else if (s_dialog == DIALOG_BT_NAME)
        strcpy(title, "BLUETOOTH NAME");
    else if (s_dialog == DIALOG_HOST)
        strcpy(title, "EDDISCOVERY PC ADDRESS");
    else
        strcpy(title, "PASSWORD FOR ");
    dialog_title(title);
    if (s_dialog == DIALOG_PASSWORD)
        gfx_text_exact(16 + gfx_text_width(title, 3) + 3, 14, s_new_ssid, 3,
                       COLOR_WHITE);

    bool hide = s_dialog == DIALOG_PASSWORD && !s_reveal;
    int field_width = s_dialog == DIALOG_PASSWORD ? 640 : 776;
    char shown[sizeof(s_text) + 1];
    size_t length = strlen(s_text);
    /* A hidden password still shows its last character while typing. */
    for (size_t i = 0; i < length; ++i)
        shown[i] = hide && i + 1 < length ? '*' : s_text[i];
    shown[length] = '_';
    shown[length + 1] = 0;
    /* Keep the end of long text visible. */
    int overflow = gfx_text_width(shown, 3) - (field_width - 28);
    gfx_outline(12, 62, field_width, 54, 2, COLOR_ACCENT);
    gfx_text_clipped(26 - (overflow > 0 ? overflow : 0), 79, shown, 3,
                     COLOR_WHITE, 26, field_width - 28, true);
    if (s_dialog == DIALOG_PASSWORD)
        button(&BUTTON_REVEAL, s_reveal ? "HIDE" : "SHOW", COLOR_ACCENT);

    keyboard_key_t keys[64];
    size_t count = current_keys(keys);
    for (size_t i = 0; i < count; ++i) {
        const area_t *area = &keys[i].area;
        const char *label = NULL;
        uint16_t color = COLOR_ACCENT;
        switch (keys[i].code) {
        case KEY_SHIFT: label = s_symbols ? "MORE" : "SHIFT"; break;
        case KEY_DELETE: label = "DEL"; break;
        case KEY_SYMBOLS: label = s_symbols ? "ABC" : "#+="; break;
        case KEY_CANCEL: label = "CANCEL"; color = COLOR_WHITE; break;
        case ' ': label = "SPACE"; break;
        case KEY_ACCEPT:
            label = "OK";
            color = text_acceptable() ? COLOR_GOOD : COLOR_MUTED;
            break;
        default: break;
        }
        if (label) {
            button(area, label, color);
            if (keys[i].code == KEY_SHIFT && s_shift)
                gfx_rect(area->x + 20, area->y + area->height - 12,
                         area->width - 40, 4, COLOR_ACCENT);
        } else {
            const char character[2] = {keys[i].code, 0};
            gfx_rect(area->x, area->y, area->width, area->height,
                     COLOR_PANEL);
            gfx_text_exact(area->x + (area->width - 20) / 2,
                           area->y + (area->height - 28) / 2, character, 4,
                           COLOR_WHITE);
        }
    }
}

static void accept_text(void) {
    if (!text_acceptable()) return;
    if (s_dialog == DIALOG_SSID) {
        strlcpy(s_new_ssid, s_text, sizeof(s_new_ssid));
        open_text(DIALOG_PASSWORD, "", sizeof(s_text));
    } else if (s_dialog == DIALOG_PASSWORD) {
        connect_to(s_new_ssid, s_text);
        memset(s_text, 0, sizeof(s_text));
    } else if (s_dialog == DIALOG_HOST) {
        strlcpy(g_settings.host, s_text, sizeof(g_settings.host));
        settings_save();
        host_finder_reset();
        s_host_changed = true;
        s_dialog = DIALOG_NONE;
    } else if (s_dialog == DIALOG_BT_NAME) {
        s_dialog = DIALOG_PANEL;
        if (strcmp(g_settings.bt_name, s_text) == 0) return;
        strlcpy(g_settings.bt_name, s_text, sizeof(g_settings.bt_name));
        settings_save();
        bt_keyboard_name_changed();
        s_notice = "PAIR AGAIN IN WINDOWS TO SEE THE NEW NAME THERE";
    }
}

static void touch_text_entry(int x, int y) {
    if (s_dialog == DIALOG_PASSWORD && inside(&BUTTON_REVEAL, x, y)) {
        s_reveal = !s_reveal;
        return;
    }
    keyboard_key_t keys[64];
    size_t count = current_keys(keys);
    size_t length = strlen(s_text);
    for (size_t i = 0; i < count; ++i) {
        if (!inside(&keys[i].area, x, y)) continue;
        switch (keys[i].code) {
        case KEY_SHIFT: s_shift = !s_shift; break;
        case KEY_SYMBOLS: s_symbols = !s_symbols; s_shift = false; break;
        case KEY_DELETE: if (length) s_text[length - 1] = 0; break;
        case KEY_ACCEPT: accept_text(); break;
        case KEY_CANCEL:
            memset(s_text, 0, sizeof(s_text));
            if (s_dialog == DIALOG_HOST) s_dialog = DIALOG_NONE;
            else if (s_dialog == DIALOG_BT_NAME) s_dialog = DIALOG_PANEL;
            else open_networks();
            break;
        default:
            if (length + 1 < s_text_capacity) {
                s_text[length] = keys[i].code;
                s_text[length + 1] = 0;
            }
            if (!s_symbols) s_shift = false;
            break;
        }
        return;
    }
}

void setup_ui_draw_dialog(void) {
    if (s_dialog == DIALOG_NETWORKS) draw_networks();
    else if (s_dialog == DIALOG_SOUNDS) draw_sounds();
    else if (s_dialog == DIALOG_PANEL) draw_panel();
    else if (s_dialog == DIALOG_CALIBRATION) draw_calibration();
    else draw_text_entry();
}

void setup_ui_touch_dialog(int x, int y) {
    if (s_dialog == DIALOG_NETWORKS) touch_networks(x, y);
    else if (s_dialog == DIALOG_SOUNDS) touch_sounds(x, y);
    else if (s_dialog == DIALOG_PANEL) touch_panel(x, y);
    else if (s_dialog == DIALOG_CALIBRATION) touch_calibration();
    else touch_text_entry(x, y);
}

/* ---- Progress ----------------------------------------------------------- */

void setup_ui_init(void) {
    s_last_wifi = net_wifi_state();
    if (PANEL_TOUCH_RESISTIVE && !g_settings.touch_calibrated)
        start_calibration();
}

bool setup_ui_host_changed(void) {
    bool changed = s_host_changed;
    s_host_changed = false;
    return changed;
}

bool setup_ui_task(websocket_state_t websocket) {
    net_wifi_state_t wifi = net_wifi_state();
    host_finder_state_t finder = host_finder_state();
    bool scanning = net_wifi_scan_running();

    /* First connection without a known PC: look for it once. */
    if (wifi == NET_WIFI_CONNECTED && !g_settings.host[0] &&
        !s_auto_find_done && finder == HOST_FINDER_IDLE) {
        s_auto_find_done = true;
        host_finder_start(net_wifi_ip());
        finder = host_finder_state();
    }
    if (finder == HOST_FINDER_FOUND) {
        if (strcmp(g_settings.host, host_finder_result()) != 0) {
            strlcpy(g_settings.host, host_finder_result(),
                    sizeof(g_settings.host));
            settings_save();
            s_host_changed = true;
        }
        host_finder_reset();
        finder = HOST_FINDER_IDLE;
    }

    bool changed = wifi != s_last_wifi || finder != s_last_finder ||
                   scanning != s_last_scanning || websocket != s_websocket ||
                   strcmp(s_last_error, net_wifi_error()) != 0 ||
                   calibration_timeout();
    s_last_wifi = wifi;
    s_last_finder = finder;
    s_last_scanning = scanning;
    s_websocket = websocket;
    strlcpy(s_last_error, net_wifi_error(), sizeof(s_last_error));
    return changed;
}
