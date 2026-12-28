#include <inttypes.h>
#include <string.h>

#include "board.h"
#include "bt_keyboard.h"
#include "console.h"
#include "dashboard.h"
#include "display.h"
#include "edd_buttons.h"
#include "edd_state.h"
#include "eddjson_client.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gfx.h"
#include "lwip/tcpip.h"
#include "net_wifi.h"
#include "panel_io.h"
#include "settings.h"
#include "setup_ui.h"
#include "sound.h"
#include "sound_events.h"

#define TOUCH_POLL_MS 15u
#define SCROLL_FRAME_MS 30u
/* Like the Pico keyboard: repairs the button states if a push was missed. */
#define INDICATOR_REQUEST_MS 10000u

static const char *TAG = "main";

static const char *const s_initial_requests[] = {
    EDDJSON_REQUEST_STATUS,
    EDDJSON_REQUEST_INDICATOR,
    EDDJSON_REQUEST_RECENT_JOURNAL,
};

/* Owned by the lwIP core lock: messages arrive in the TCP/IP task. */
static edd_state_t s_live;
static char s_live_ship_type[SHIP_TYPE_CAPACITY];
/* Copy used for drawing, owned by the UI task. */
static edd_state_t s_shown;
static char s_ship_type[SHIP_TYPE_CAPACITY];
/* The client keeps a pointer to the host name, so it needs its own copy. */
static char s_host[sizeof(g_settings.host)];

static uint64_t now_ms(void) { return (uint64_t)esp_timer_get_time() / 1000u; }

static bool apply_message(const char *json, size_t length) {
    sound_events_ship_type(json, length, s_live_ship_type);
    (void)edd_buttons_handle_json(json, length);
    return edd_state_handle_json(&s_live, json, length);
}

static void on_websocket_message(const char *json, size_t length) {
    (void)apply_message(json, length);
}

static void start_client(void) {
    LOCK_TCPIP_CORE();
    /* Drops the connection to the previous address, if any. */
    eddjson_client_task(false);
    strlcpy(s_host, g_settings.host, sizeof(s_host));
    const eddjson_client_config_t config = {
        .host = s_host,
        .port = EDDISCOVERY_PORT,
        .websocket_key = "UGljb0RlY2tFRERpc3BsYQ==",
        .ping_payload = "ED",
        .initial_requests = s_initial_requests,
        .initial_request_count = sizeof(s_initial_requests) /
                                 sizeof(s_initial_requests[0]),
        .periodic_request = EDDJSON_REQUEST_RECENT_JOURNAL,
        .periodic_interval_ms = 10000u,
    };
    eddjson_client_init(&config, on_websocket_message);
    UNLOCK_TCPIP_CORE();
}

static void handle_console(bool *redraw) {
    console_event_t event;
    if (!console_poll(&event)) return;
    switch (event.command) {
    case CONSOLE_SHOT:
        console_dump_screen();
        break;
    case CONSOLE_TAP:
        sound_play(SOUND_TOUCH);
        dashboard_touch(event.x, event.y);
        *redraw = true;
        break;
    case CONSOLE_JSON:
        LOCK_TCPIP_CORE();
        bool recognized =
            apply_message(event.json, event.json_length);
        UNLOCK_TCPIP_CORE();
        ESP_LOGI(TAG, "JSON %s", recognized ? "applied" : "ignored");
        break;
    case CONSOLE_SOUND:
        if (event.x >= 0 && event.x < SOUND_COUNT) sound_play(event.x);
        break;
    case CONSOLE_CLICK:
        sound_set_click_us(event.x);
        sound_play(SOUND_TOUCH);
        break;
    case CONSOLE_KEY:
        ESP_LOGI(TAG, "Key %s", bt_keyboard_press((uint8_t)event.x, now_ms())
                                   ? "sent" : "not sent");
        break;
    case CONSOLE_BT_DROP:
        bt_keyboard_drop();
        break;
    case CONSOLE_BT:
        bt_keyboard_log();
        break;
    case CONSOLE_HEAP:
        ESP_LOGI(TAG, "Free internal %u (min %u, block %u), PSRAM %u, UI stack %u",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(
                     MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)uxTaskGetStackHighWaterMark(NULL));
        break;
    default:
        break;
    }
}

static void ui_task(void *context) {
    (void)context;
    /* Created here so that the LCD interrupt runs on this core and Wi-Fi keeps
     * the other one. */
    display_init();
    panel_io_init();
    sound_init();
    gfx_begin(display_back_buffer(), g_settings.upside_down);
    gfx_rect(0, 0, LCD_WIDTH, LCD_HEIGHT, COLOR_ACCENT);
    display_flip();
    panel_backlight_set(g_settings.brightness);
    /* Visible proof that the LCD works before Wi-Fi can fail. */
    vTaskDelay(pdMS_TO_TICKS(350));

    net_wifi_init();
    if (g_settings.keyboard) bt_keyboard_init();
    start_client();
    setup_ui_init();
    if (!g_settings.pages)
        dashboard_select_page(PAGE_KEYS); /* works without a network */
    else if (net_wifi_state() == NET_WIFI_UNCONFIGURED || !g_settings.host[0])
        dashboard_select_page(PAGE_SETUP);

    bool redraw = true;
    bool scrolling = false;
    bool touching = false;
    uint64_t next_touch_ms = 0;
    uint64_t next_scroll_ms = 0;
    uint64_t next_indicator_ms = 0;
    bool last_connected = false;
    websocket_state_t last_websocket = WS_OFFLINE;
    bt_keyboard_state_t last_keyboard = BT_KEYBOARD_OFF;

    while (true) {
        uint64_t now = now_ms();
        net_wifi_task(now);
        if (bt_keyboard_state() != last_keyboard) {
            last_keyboard = bt_keyboard_state();
            redraw = true;
        }
        bool connected = net_wifi_state() == NET_WIFI_CONNECTED;
        bt_keyboard_task(connected ||
                         net_wifi_state() == NET_WIFI_UNCONFIGURED, now);

        LOCK_TCPIP_CORE();
        eddjson_client_task(connected && s_host[0]);
        websocket_state_t websocket = eddjson_client_state();
        /* The client itself repeats only one request, the journal. */
        if (websocket != WS_OPEN) {
            next_indicator_ms = now + INDICATOR_REQUEST_MS;
        } else if (now >= next_indicator_ms) {
            next_indicator_ms = now + INDICATOR_REQUEST_MS;
            (void)websocket_client_send_text(EDDJSON_REQUEST_INDICATOR);
        }
        if (s_live.generation != s_shown.generation) {
            s_shown = s_live;
            memcpy(s_ship_type, s_live_ship_type, sizeof(s_ship_type));
            redraw = true;
        }
        UNLOCK_TCPIP_CORE();

        if (websocket != last_websocket) {
            ESP_LOGI(TAG, "EDDiscovery: %s",
                     websocket == WS_OFFLINE ? "OFFLINE"
                                             : eddjson_client_state_name());
        }
        if (connected != last_connected || websocket != last_websocket) {
            last_connected = connected;
            last_websocket = websocket;
            dashboard_set_connection(connected, websocket);
            redraw = true;
        }
        sound_events_update(&s_shown, s_ship_type, websocket == WS_OPEN, now);
        if (setup_ui_task(websocket)) redraw = true;
        if (setup_ui_host_changed()) start_client();

        if (now >= next_touch_ms) {
            next_touch_ms = now + TOUCH_POLL_MS;
            int x = 0, y = 0;
            bool pressed = panel_touch_read(&x, &y);
            if (g_settings.upside_down) {
                x = LCD_WIDTH - 1 - x;
                y = LCD_HEIGHT - 1 - y;
            }
            if (pressed && !touching) {
                sound_play(SOUND_TOUCH);
                dashboard_touch(x, y);
                redraw = true;
            }
            touching = pressed;
        }
        handle_console(&redraw);

        if (redraw || (scrolling && now >= next_scroll_ms)) {
            redraw = false;
            next_scroll_ms = now + SCROLL_FRAME_MS;
            gfx_begin(display_back_buffer(), g_settings.upside_down);
            scrolling = dashboard_draw(&s_shown, now);
            display_flip();
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

void app_main(void) {
    ESP_LOGI(TAG, "PicoDeck ED Display for CrowPanel Advance 5.0, version %s",
             esp_app_get_description()->version);
    settings_load();
    theme_select(g_settings.theme);
    console_init();
    edd_buttons_init();
    edd_state_init(&s_live);
    edd_state_init(&s_shown);
    xTaskCreatePinnedToCore(ui_task, "ui", 8192, NULL, 5, NULL, 1);
}
