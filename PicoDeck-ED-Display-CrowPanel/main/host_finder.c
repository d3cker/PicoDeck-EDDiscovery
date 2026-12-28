#include "host_finder.h"

#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/etharp.h"
#include "lwip/inet.h"
#include "lwip/netif.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"

#define BATCH 8
/* Answers take up to 0.4 s while Bluetooth shares the radio. */
#define TIMEOUT_MS 600
#define PASSES 2

static const char *TAG = "host_finder";

static atomic_int s_state;
static uint32_t s_own; /* host byte order */
static char s_result[16];

static int open_probe(uint32_t address) {
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return -1;
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    const struct sockaddr_in target = {
        .sin_family = AF_INET,
        .sin_port = htons(EDDISCOVERY_PORT),
        .sin_addr.s_addr = htonl(address),
    };
    if (connect(fd, (const struct sockaddr *)&target, sizeof(target)) != 0 &&
        errno != EINPROGRESS) {
        close(fd);
        return -1;
    }
    return fd;
}

/*
 * lwIP keeps only ARP_TABLE_SIZE (10) neighbours. Most probed addresses do not
 * exist and stay in the table as pending for seconds. Once it is full, the
 * entries of one batch evict each other together with their queued SYN, and a
 * PC that is there is missed. Start every batch with an empty table; addresses
 * still in use are simply resolved again.
 */
_Static_assert(BATCH < ARP_TABLE_SIZE, "a batch must fit in the ARP table");

static void clear_arp_table(void) {
    LOCK_TCPIP_CORE();
    if (netif_default) etharp_cleanup_netif(netif_default);
    UNLOCK_TCPIP_CORE();
}

/* Returns the first address in the batch that accepted, or 0. */
static uint32_t probe_batch(const uint32_t *addresses, int count) {
    int sockets[BATCH];
    uint32_t found = 0;
    clear_arp_table();
    for (int i = 0; i < count; ++i) sockets[i] = open_probe(addresses[i]);

    TickType_t start = xTaskGetTickCount();
    while (!found) {
        int elapsed = (int)pdTICKS_TO_MS(xTaskGetTickCount() - start);
        if (elapsed >= TIMEOUT_MS) break;
        fd_set writable;
        FD_ZERO(&writable);
        int highest = -1;
        for (int i = 0; i < count; ++i) {
            if (sockets[i] < 0) continue;
            FD_SET(sockets[i], &writable);
            if (sockets[i] > highest) highest = sockets[i];
        }
        if (highest < 0) break;
        struct timeval timeout = {
            .tv_usec = (TIMEOUT_MS - elapsed) * 1000,
        };
        if (select(highest + 1, NULL, &writable, NULL, &timeout) <= 0) break;
        for (int i = 0; i < count; ++i) {
            if (sockets[i] < 0 || !FD_ISSET(sockets[i], &writable)) continue;
            int error = 0;
            socklen_t length = sizeof(error);
            getsockopt(sockets[i], SOL_SOCKET, SO_ERROR, &error, &length);
            if (!error && !found) found = addresses[i];
            close(sockets[i]);
            sockets[i] = -1;
        }
    }
    for (int i = 0; i < count; ++i)
        if (sockets[i] >= 0) close(sockets[i]);
    return found;
}

static void finder_task(void *context) {
    (void)context;
    uint32_t found = 0;
    uint32_t batch[BATCH];
    int count = 0;
    /* The second pass covers packets lost on the air. */
    for (int pass = 0; pass < PASSES && !found; ++pass) {
        for (uint32_t host = 1; host <= 254 && !found; ++host) {
            uint32_t address = (s_own & 0xFFFFFF00u) | host;
            if (address != s_own) batch[count++] = address;
            if (count == BATCH || (host == 254 && count)) {
                found = probe_batch(batch, count);
                count = 0;
            }
        }
    }
    if (found) {
        struct in_addr address = {.s_addr = htonl(found)};
        inet_ntoa_r(address, s_result, sizeof(s_result));
        ESP_LOGI(TAG, "EDDiscovery port open on %s", s_result);
    } else {
        ESP_LOGI(TAG, "No host with port %u open", EDDISCOVERY_PORT);
    }
    s_state = found ? HOST_FINDER_FOUND : HOST_FINDER_NOT_FOUND;
    vTaskDelete(NULL);
}

void host_finder_start(const char *own_ip) {
    struct in_addr own;
    if (s_state == HOST_FINDER_RUNNING || !own_ip ||
        !inet_aton(own_ip, &own)) return;
    s_own = ntohl(own.s_addr);
    s_state = HOST_FINDER_RUNNING;
    if (xTaskCreatePinnedToCore(finder_task, "host_finder", 4096, NULL, 3,
                                NULL, 0) != pdPASS)
        s_state = HOST_FINDER_NOT_FOUND;
}

host_finder_state_t host_finder_state(void) {
    return (host_finder_state_t)s_state;
}

const char *host_finder_result(void) { return s_result; }

void host_finder_reset(void) {
    if (s_state != HOST_FINDER_RUNNING) s_state = HOST_FINDER_IDLE;
}
