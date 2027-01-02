#include "net_wifi.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "settings.h"

#define RETRY_MS 2000u
#define SCAN_RECORDS 40
#define MAX_NETWORKS 20

static const char *TAG = "net_wifi";

/* Written by the event task, read by the UI task. */
static atomic_bool s_connected;
static atomic_bool s_attempting;
static atomic_bool s_scan_done;
static atomic_int s_reason;
static char s_ip[16];

/* UI task only. */
static bool s_scanning;
static bool s_paused;
static uint64_t s_retry_at_ms;
static net_wifi_network_t s_networks[MAX_NETWORKS];
static size_t s_network_count;
static wifi_ap_record_t s_records[SCAN_RECORDS];

static uint64_t now_ms(void) { return (uint64_t)esp_timer_get_time() / 1000u; }

static void on_event(void *context, esp_event_base_t base, int32_t id,
                     void *data) {
    (void)context;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *event = data;
        ESP_LOGI(TAG, "Disconnected, reason %d", event->reason);
        s_connected = false;
        s_reason = event->reason;
        s_attempting = false;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        s_scan_done = true;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&event->ip_info.ip));
        ESP_LOGI(TAG, "Connected, address %s", s_ip);
        s_reason = 0;
        s_attempting = false;
        s_connected = true;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        s_connected = false;
    }
}

void net_wifi_init(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID,
                                               on_event, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
#ifdef WIFI_NARROW_CHANNEL
    ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20));
#endif
#ifdef WIFI_TX_LIMIT
    ESP_ERROR_CHECK(esp_wifi_set_max_tx_power(WIFI_TX_LIMIT));
#endif
    /* The panel is mains powered; prefer latency over power saving. Bluetooth
     * uses the same radio, though, and then Wi-Fi must sleep in between. */
    ESP_ERROR_CHECK(esp_wifi_set_ps(g_settings.keyboard ? WIFI_PS_MIN_MODEM
                                                        : WIFI_PS_NONE));
    net_wifi_apply_settings();
}

void net_wifi_apply_settings(void) {
    (void)esp_wifi_disconnect();
    s_connected = false;
    s_attempting = false;
    s_reason = 0;
    s_paused = false;
    s_retry_at_ms = now_ms() + 200;
    if (!g_settings.ssid[0]) return;

    wifi_config_t config = {0};
    /* Both fields may use their full length without a terminator. */
    memcpy(config.sta.ssid, g_settings.ssid, strlen(g_settings.ssid));
    memcpy(config.sta.password, g_settings.password,
           strlen(g_settings.password));
    config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    config.sta.threshold.authmode =
        g_settings.password[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    esp_err_t error = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (error != ESP_OK)
        ESP_LOGE(TAG, "Wi-Fi configuration: %s", esp_err_to_name(error));
}

static void collect_scan(void) {
    uint16_t count = SCAN_RECORDS;
    s_network_count = 0;
    if (esp_wifi_scan_get_ap_records(&count, s_records) != ESP_OK) return;
    /* The driver returns records sorted by signal strength. */
    for (uint16_t i = 0; i < count && s_network_count < MAX_NETWORKS; ++i) {
        const char *ssid = (const char *)s_records[i].ssid;
        if (!ssid[0]) continue;
        bool known = false;
        for (size_t j = 0; j < s_network_count && !known; ++j)
            known = strcmp(s_networks[j].ssid, ssid) == 0;
        if (known) continue;
        net_wifi_network_t *network = &s_networks[s_network_count++];
        strlcpy(network->ssid, ssid, sizeof(network->ssid));
        network->rssi = s_records[i].rssi;
        network->secured = s_records[i].authmode != WIFI_AUTH_OPEN;
    }
}

void net_wifi_task(uint64_t now) {
    if (s_scanning && s_scan_done) {
        s_scanning = false;
        collect_scan();
    }
    if (!g_settings.ssid[0] || s_connected || s_paused || s_scanning) return;
    if (s_attempting) {
        s_retry_at_ms = now + RETRY_MS;
        return;
    }
    if (now < s_retry_at_ms) return;
    s_attempting = true;
    s_retry_at_ms = now + RETRY_MS;
    if (esp_wifi_connect() != ESP_OK) s_attempting = false;
}

net_wifi_state_t net_wifi_state(void) {
    if (!g_settings.ssid[0]) return NET_WIFI_UNCONFIGURED;
    return s_connected ? NET_WIFI_CONNECTED : NET_WIFI_CONNECTING;
}

const char *net_wifi_ip(void) { return s_connected ? s_ip : ""; }

const char *net_wifi_error(void) {
    switch ((int)s_reason) {
    case 0:
    case WIFI_REASON_ASSOC_LEAVE:
        return "";
    case WIFI_REASON_NO_AP_FOUND:
        return "NETWORK NOT FOUND";
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        return "UNSUPPORTED SECURITY";
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
        return "CHECK PASSWORD";
    default:
        return "CONNECTION FAILED";
    }
}

void net_wifi_scan_begin(void) {
    if (s_scanning) return;
    if (!s_connected) {
        s_paused = true;
        (void)esp_wifi_disconnect();
        s_attempting = false;
    }
    s_scan_done = false;
    esp_err_t error = esp_wifi_scan_start(NULL, false);
    s_scanning = error == ESP_OK;
    if (error != ESP_OK)
        ESP_LOGW(TAG, "Scan not started: %s", esp_err_to_name(error));
}

void net_wifi_scan_end(void) {
    if (s_scanning) {
        (void)esp_wifi_scan_stop();
        s_scanning = false;
    }
    s_paused = false;
}

bool net_wifi_scan_running(void) { return s_scanning; }

size_t net_wifi_scan_results(const net_wifi_network_t **networks) {
    *networks = s_networks;
    return s_network_count;
}
