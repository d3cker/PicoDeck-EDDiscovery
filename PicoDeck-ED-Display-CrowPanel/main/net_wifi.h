#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    NET_WIFI_UNCONFIGURED = 0,
    NET_WIFI_CONNECTING,
    NET_WIFI_CONNECTED,
} net_wifi_state_t;

typedef struct {
    char ssid[33];
    int8_t rssi;
    bool secured;
} net_wifi_network_t;

void net_wifi_init(void);
/* (Re)connect with the credentials in g_settings. */
void net_wifi_apply_settings(void);
void net_wifi_task(uint64_t now_ms);
net_wifi_state_t net_wifi_state(void);
/* Panel address, or an empty string while disconnected. */
const char *net_wifi_ip(void);
/* Why the last attempt failed, or an empty string. */
const char *net_wifi_error(void);

/* Scan for networks. While disconnected this pauses connection attempts until
 * net_wifi_scan_end(), because the radio cannot do both. */
void net_wifi_scan_begin(void);
void net_wifi_scan_end(void);
bool net_wifi_scan_running(void);
/* Strongest first, without duplicates. */
size_t net_wifi_scan_results(const net_wifi_network_t **networks);
