#include <inttypes.h>

#include "board.h"
#include "canvas.h"
#include "console.h"
#include "display.h"
#include "driver/gpio.h"
#include "eddjson_client.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#ifdef WIFI_TX_LIMIT
#include "esp_wifi.h"
#include "lwip/tcpip.h"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fx.h"
#include "gfx.h"
#include "messages.h"
#include "net_wifi.h"
#include "panel_io.h"
#include "settings.h"
#include "setup_ui.h"
#include "solid.h"
#include "sound.h"
#include "theme.h"
#include "ship_ui.h"

static const char *TAG = "main";

static uint32_t s_frames;

static uint64_t now_ms(void) { return (uint64_t)esp_timer_get_time() / 1000u; }

static void draw_start(void *context) {
    (void)context;
    gfx_rect(0, 0, LCD_WIDTH, LCD_HEIGHT, COLOR_ACCENT);
}

static const char *reset_name(esp_reset_reason_t reason) {
    switch (reason) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_PWR_GLITCH: return "power glitch";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_SW: return "software";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_USB: return "USB";
    default: return "other";
    }
}

static bool handle_console(void) {
    static uint32_t frames;
    static uint64_t frames_since;
    console_event_t event;
    if (!console_poll(&event)) return false;
    switch (event.command) {
    case CONSOLE_SHOT:
        console_dump_screen();
        break;
    case CONSOLE_TAP:
        ui_touch(event.x, event.y);
        return true;
    case CONSOLE_JSON:
        ESP_LOGI(TAG, "JSON %s", messages_inject(event.json, event.json_length)
                                     ? "applied" : "ignored");
        break;
    case CONSOLE_SOUND:
        if (event.x >= 0 && event.x < SOUND_COUNT) sound_play(event.x);
        break;
    case CONSOLE_CLICK:
        sound_set_click_us(event.x);
        sound_play(SOUND_TOUCH);
        break;
    case CONSOLE_HEAP: {
        uint64_t now = now_ms();
        unsigned rate = now > frames_since
            ? (unsigned)((s_frames - frames) * 10000u / (now - frames_since)) : 0;
        ESP_LOGI(TAG, "Free internal %u (min %u, block %u), PSRAM %u, UI stack "
                 "%u, %u.%u frames/s since the last call",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(
                     MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)uxTaskGetStackHighWaterMark(NULL), rate / 10, rate % 10);
        uint32_t refreshes, missed;
        display_stats(&refreshes, &missed);
        ESP_LOGI(TAG, "LCD %" PRIu32 " refreshes, %" PRIu32
                 " without a complete frame", refreshes, missed);
        esp_reset_reason_t reason = esp_reset_reason();
        ESP_LOGI(TAG, "Reset %s (%d), brightness %u/%u", reset_name(reason),
                 (int)reason, (unsigned)g_settings.brightness,
                 (unsigned)BRIGHTNESS_LEVELS);
#ifdef WIFI_TX_LIMIT
        int8_t power;
        if (esp_wifi_get_max_tx_power(&power) == ESP_OK)
            ESP_LOGI(TAG, "Wi-Fi TX limit %.2f dBm", power / 4.0);
        LOCK_TCPIP_CORE();
        const char *state = eddjson_client_state_name();
        uint32_t messages = eddjson_client_messages();
        UNLOCK_TCPIP_CORE();
        ESP_LOGI(TAG, "EDDiscovery %s, %" PRIu32 " messages", state, messages);
#endif
#ifdef LCD_DRIVE_CAPABILITY
        ESP_LOGI(TAG, "LCD %u/20 pins at drive %d", display_pins_at_target(),
                 (int)LCD_DRIVE_CAPABILITY);
#endif
        frames = s_frames;
        frames_since = now;
        break;
    }
    default:
        break;
    }
    return false;
}

static bool read_touch(void) {
    static bool touching;
    int x = 0, y = 0;
    bool pressed = panel_touch_read(&x, &y);
    if (g_settings.upside_down) {
        x = LCD_WIDTH - 1 - x;
        y = LCD_HEIGHT - 1 - y;
    }
    bool tap = pressed && !touching;
    if (tap) ui_touch(x, y);
    touching = pressed;
    return tap;
}

static void ui_task(void *context) {
    (void)context;
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY); /* display_task() is done */
    panel_io_init();
    sound_init();
    canvas_init();
    canvas_show(draw_start, NULL, g_settings.upside_down);
    panel_backlight_set(g_settings.brightness);

    /* Reserve the depth buffer before Wi-Fi fragments internal RAM.
     * Ship does not need the tunnel and corona tables used by Info. */
    solid_init();
    net_wifi_init();
    fx_init_stars();
    messages_connect();
    setup_ui_init();
    ui_init(&g_ship, &g_loadout);
    if (net_wifi_state() == NET_WIFI_UNCONFIGURED || !g_settings.host[0])
        ui_show_setup();

    websocket_state_t last = WS_OFFLINE;
    uint64_t next_frame = 0;
    while (true) {
        uint64_t now = now_ms();
        net_wifi_task(now);
        bool connected = net_wifi_state() == NET_WIFI_CONNECTED;
        websocket_state_t websocket = messages_task(connected, now);
        if (websocket != last) {
            last = websocket;
            const char *state = websocket == WS_OFFLINE ? "OFFLINE" :
                                websocket == WS_OPEN ? "ONLINE" : "CONNECTING";
            ESP_LOGI(TAG, "EDDiscovery: %s", state);
        }
        bool redraw = setup_ui_task(websocket);
        if (setup_ui_host_changed()) messages_connect();
        if (read_touch()) redraw = true;
        if (handle_console()) redraw = true;

        ui_set_connection(connected, websocket);
        /* LCD scanout continues even when we reuse the last frame. */
        if (redraw || now >= next_frame) {
            ui_prepare(now);
            next_frame = now + ui_frame_interval_ms();
            canvas_show(ui_draw, NULL, g_settings.upside_down);
            ++s_frames;
        }
#ifdef TOUCH_POLL_MS
        /* Each poll clocks the XPT2046 on the shared touch/audio circuit.
         * Drawing and waiting for VSYNC already count towards this interval. */
        uint64_t elapsed = now_ms() - now;
        unsigned delay = elapsed < TOUCH_POLL_MS ? TOUCH_POLL_MS - elapsed : 1;
        vTaskDelay(pdMS_TO_TICKS(delay));
#else
        vTaskDelay(pdMS_TO_TICKS(3));
#endif
    }
}

/* The LCD interrupt copies the picture and takes a third of the core that
 * started it. The other core is for drawing. */
static void display_task(void *context) {
    display_init();
    xTaskNotifyGive((TaskHandle_t)context);
    vTaskDelete(NULL);
}

void app_main(void) {
    ESP_LOGI(TAG, "PicoDeck ED Ship for " PANEL_NAME ", version %s",
             esp_app_get_description()->version);
    settings_load();
    theme_select(g_settings.theme);
    console_init();
    messages_init();
    TaskHandle_t ui;
    xTaskCreatePinnedToCore(ui_task, "ui", 12288, NULL, 5, &ui, 1);
    xTaskCreatePinnedToCore(display_task, "display", 4096, ui, 6, NULL, 0);
}
