#include "messages.h"

#include <stdio.h>
#include <string.h>

#include "board.h"
#include "eddjson_client.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/tcpip.h"
#include "settings.h"

/* The HTTP GET triggers a broadcast to every WebSocket. Request it only
 * after connecting, on equipment changes and after a failed transfer. */
#define MAP_GAP_MS 10000u
#define MAP_RETRY_MS 30000u
#define STATUS_MS 10000u

static const char *const s_requests[] = {
    EDDJSON_REQUEST_STATUS,
    EDDJSON_REQUEST_INDICATOR,
    "{\"requesttype\":\"journal\",\"start\":-1,\"length\":400}"
};

ship_t g_ship;
loadout_t g_loadout;
map_image_t g_labels;

/* The TCP/IP task and UI use the lwIP lock. The worker only touches the
 * PNG and its request parameters between its wake-up and completion. */
static char s_host[sizeof(g_settings.host)];
static ship_t s_live;
static loadout_t s_pending;
static bool s_wanted, s_clear, s_receiving, s_ready;
static uint32_t s_epoch, s_request_epoch;
static uint64_t s_next_map, s_next_indicator, s_opened;
static websocket_state_t s_last;
static TaskHandle_t s_worker;
static char s_request_host[sizeof(g_settings.host)];
static uint8_t s_png[192 * 1024];
static map_image_t s_image;
static bool s_busy, s_complete;
static const char *TAG = "loadout";

static bool fetch(void) {
    char url[144];
    snprintf(url, sizeof(url), "http://%s:%u/modulemap/image.png?"
             "textcolor=white&font=Arial&width=1280", s_request_host,
             EDDISCOVERY_PORT);
    esp_http_client_config_t config = {
        .url = url, .timeout_ms = 5000, .disable_auto_redirect = true,
    };
    esp_http_client_handle_t http = esp_http_client_init(&config);
    if (!http) return false;
    size_t bytes = 0;
    bool ok = false;
    if (esp_http_client_open(http, 0) == ESP_OK &&
        esp_http_client_fetch_headers(http) >= 0 &&
        esp_http_client_get_status_code(http) == 200) {
        while (bytes < sizeof(s_png)) {
            int n = esp_http_client_read(http, (char *)s_png + bytes,
                                         sizeof(s_png) - bytes);
            if (n <= 0) break;
            bytes += n;
            if (esp_http_client_is_complete_data_received(http)) break;
        }
        ok = esp_http_client_is_complete_data_received(http);
    }
    esp_http_client_cleanup(http);
    return ok && map_decode(&s_image, s_png, bytes);
}

static void worker(void *context) {
    (void)context;
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        s_image.width = s_image.height = 0;
        bool decoded = fetch();
        /* EDD sends the objects first but the two TCP streams can race. */
        for (int i = 0; i < 40; ++i) {
            LOCK_TCPIP_CORE();
            bool done = s_ready || s_epoch != s_request_epoch;
            UNLOCK_TCPIP_CORE();
            if (done) break;
            vTaskDelay(pdMS_TO_TICKS(50));
        }
        ESP_LOGI(TAG, "Map %dx%d, labels %s", s_image.width, s_image.height,
                 decoded ? "ready" : "unavailable");
        LOCK_TCPIP_CORE();
        s_complete = true;
        s_receiving = false;
        UNLOCK_TCPIP_CORE();
    }
}

static void changed(void) {
    ++s_epoch;
    s_clear = true;
    s_wanted = true;
    s_receiving = false;
}

static event_t apply(const char *text, size_t length, bool console) {
    loadout_t *map = (s_receiving && !s_ready) || (console && !s_busy)
                         ? &s_pending : NULL;
    event_t event = ship_message(&s_live, map, text, length);
    if (event == MAP) {
        s_ready = true;
    } else if (event == NEW_SHIP || event == REFIT) {
        changed();
    }
    return event;
}

static void on_message(const char *text, size_t length) {
    (void)apply(text, length, false);
}

void messages_init(void) {
    ship_init(&g_ship);
    ship_init(&s_live);
    BaseType_t ok = xTaskCreatePinnedToCore(worker, "map", 8192, NULL, 3,
                                           &s_worker, 0);
    ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}

void messages_connect(void) {
    LOCK_TCPIP_CORE();
    eddjson_client_task(false);
    strlcpy(s_host, g_settings.host, sizeof(s_host));
    ship_init(&s_live);
    changed();
    s_last = WS_OFFLINE;
    s_next_map = 0;
    const eddjson_client_config_t config = {
        .host = s_host, .port = EDDISCOVERY_PORT,
        .websocket_key = "UGljb0RlY2tFRFNoaXAhIQ==", .ping_payload = "ED",
        .initial_requests = s_requests,
        .initial_request_count = sizeof(s_requests) / sizeof(s_requests[0]),
        .periodic_request = EDDJSON_REQUEST_STATUS,
        .periodic_interval_ms = STATUS_MS,
    };
    eddjson_client_init(&config, on_message);
    UNLOCK_TCPIP_CORE();
}

static void clear_map(void) {
    g_loadout.count = 0;
    g_labels.width = g_labels.height = 0;
    s_clear = false;
}

websocket_state_t messages_task(bool connected, uint64_t now) {
    bool report = false;
    LOCK_TCPIP_CORE();
    eddjson_client_task(connected && s_host[0]);
    websocket_state_t state = eddjson_client_state();
    if (state == WS_OPEN && s_last != WS_OPEN) {
        s_opened = now;
        s_next_indicator = now + STATUS_MS;
        s_wanted = true;
    } else if (state != WS_OPEN && s_last == WS_OPEN) {
        ++s_epoch;
        s_receiving = false;
    }
    s_last = state;
    if (state == WS_OPEN && now >= s_next_indicator) {
        s_next_indicator = now + STATUS_MS;
        (void)websocket_client_send_text(EDDJSON_REQUEST_INDICATOR);
    }
    g_ship = s_live;
    if (s_clear) clear_map();
    if (s_complete) {
        s_busy = s_complete = false;
        if (s_request_epoch == s_epoch) {
            if (s_ready && (!s_image.width || map_matches(&s_image, &s_pending))) {
                g_loadout = s_pending;
                g_labels = s_image;
                report = true;
            } else {
                s_wanted = true;
                s_next_map = now + MAP_RETRY_MS;
            }
        }
        s_ready = false;
    }
    if (state == WS_OPEN && s_wanted && g_ship.name[0] && !s_busy &&
        now >= s_next_map && now - s_opened > 300) {
        s_busy = s_receiving = true;
        s_wanted = s_ready = false;
        s_request_epoch = s_epoch;
        s_next_map = now + MAP_GAP_MS;
        strlcpy(s_request_host, s_host, sizeof(s_request_host));
        xTaskNotifyGive(s_worker);
    }
    UNLOCK_TCPIP_CORE();

    if (report)
        ESP_LOGI(TAG, "%d modules, %d racks, %d cabins, %d seats",
                 g_loadout.count, g_loadout.racks, g_loadout.cabins,
                 g_loadout.seats);
    return state;
}

bool messages_inject(const char *text, size_t length) {
    LOCK_TCPIP_CORE();
    event_t event = apply(text, length, true);
    if (event == MAP && !s_busy) {
        clear_map();
        g_loadout = s_pending;
        s_ready = false;
    }
    UNLOCK_TCPIP_CORE();
    return event != IGNORE;
}
