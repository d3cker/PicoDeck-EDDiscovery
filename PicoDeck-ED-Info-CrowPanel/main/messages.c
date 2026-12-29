#include "messages.h"

#include <string.h>

#include "board.h"
#include "eddjson_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lwip/tcpip.h"
#include "settings.h"

/* EDDiscovery builds the answer in its user interface thread, so do not ask
 * for every single body while a discovery scan reports dozens of them. */
#define SCAN_REQUEST_GAP_MS 1500u
#define INDICATOR_REQUEST_MS 10000u

static const char *TAG = "messages";

/* Without "edsm": only what EDDiscovery itself knows, nothing from the web. */
static const char REQUEST_SCAN[] =
    "{\"requesttype\":\"scandata\",\"entry\":-1,\"edsm\":false}";
/* Long enough to find the jump into the current system */
static const char REQUEST_JOURNAL[] =
    "{\"requesttype\":\"journal\",\"start\":-1,\"length\":400}";
static const char *const s_initial_requests[] = {
    EDDJSON_REQUEST_STATUS,
    REQUEST_JOURNAL,
    REQUEST_SCAN,
    EDDJSON_REQUEST_INDICATOR,
};

/* Owned by the lwIP core lock: messages arrive in the TCP/IP task. */
static system_info_t s_live;
static bool s_scan_wanted;
static bool s_hyperspace;
/* Owned by the UI task */
static system_info_t s_shown;
const system_info_t *const g_shown_info = &s_shown;
static uint64_t s_next_scan_ms, s_next_indicator_ms;
static char s_host[sizeof(g_settings.host)];

static bool find(const char *json, size_t length, const char *text) {
    size_t size = strlen(text);
    for (size_t i = 0; i + size <= length; ++i)
        if (json[i] == text[0] && memcmp(json + i, text, size) == 0) return true;
    return false;
}

static bool apply(const char *json, size_t length) {
    /* "indicator" and "indicatorpush"; the type is the first member. */
    if (find(json, length < 64 ? length : 64, "\"indicator")) {
        s_hyperspace = find(json, length, "\"FsdJump\":true");
        return true;
    }
    int64_t start = esp_timer_get_time();
    message_result_t result = system_info_handle_json(&s_live, json, length);
    if (length > 16384)
        ESP_LOGI(TAG, "%u bytes, %d bodies, read in %d ms", (unsigned)length,
                 s_live.body_count, (int)((esp_timer_get_time() - start) / 1000));
    if (result == MESSAGE_NEW_SYSTEM || result == MESSAGE_SCAN_CHANGED)
        s_scan_wanted = true;
    return result != MESSAGE_OTHER;
}

static void on_message(const char *json, size_t length) {
    (void)apply(json, length);
}

void messages_init(void) {
    system_info_init(&s_live);
    system_info_init(&s_shown);
}

void messages_connect(void) {
    LOCK_TCPIP_CORE();
    /* Drops the connection to the previous address, if any. */
    eddjson_client_task(false);
    strlcpy(s_host, g_settings.host, sizeof(s_host));
    const eddjson_client_config_t config = {
        .host = s_host,
        .port = EDDISCOVERY_PORT,
        .websocket_key = "UGljb0RlY2tFREluZm9QYQ==",
        .ping_payload = "ED",
        .initial_requests = s_initial_requests,
        .initial_request_count =
            sizeof(s_initial_requests) / sizeof(s_initial_requests[0]),
        .periodic_request = EDDJSON_REQUEST_STATUS,
        .periodic_interval_ms = 10000u,
    };
    eddjson_client_init(&config, on_message);
    UNLOCK_TCPIP_CORE();
}

websocket_state_t messages_task(bool network_ready, uint64_t now_ms) {
    LOCK_TCPIP_CORE();
    eddjson_client_task(network_ready && s_host[0]);
    websocket_state_t state = eddjson_client_state();
    if (state != WS_OPEN) {
        s_next_indicator_ms = now_ms + INDICATOR_REQUEST_MS;
        s_scan_wanted = s_hyperspace = false;
    } else {
        if (now_ms >= s_next_indicator_ms) {
            s_next_indicator_ms = now_ms + INDICATOR_REQUEST_MS;
            (void)websocket_client_send_text(EDDJSON_REQUEST_INDICATOR);
        }
        if (s_scan_wanted && now_ms >= s_next_scan_ms) {
            s_next_scan_ms = now_ms + SCAN_REQUEST_GAP_MS;
            s_scan_wanted = !websocket_client_send_text(REQUEST_SCAN);
        }
    }
    if (s_live.generation != s_shown.generation) {
        /* The bodies are the large part and rarely change. */
        if (s_live.scan_generation != s_shown.scan_generation)
            s_shown = s_live;
        else
            memcpy(&s_shown, &s_live, offsetof(system_info_t, scan_generation));
    }
    UNLOCK_TCPIP_CORE();
    return state;
}

bool messages_hyperspace(void) { return s_hyperspace; }

bool messages_inject(const char *json, size_t length) {
    LOCK_TCPIP_CORE();
    bool applied = apply(json, length);
    UNLOCK_TCPIP_CORE();
    return applied;
}
