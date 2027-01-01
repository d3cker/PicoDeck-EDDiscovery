#include "net_usb.h"

#include <stdio.h>
#include <string.h>

#include "class/net/ncm.h"
#include "dhserver.h"
#include "lwip/etharp.h"
#include "lwip/init.h"
#include "lwip/ip.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/timeouts.h"
#include "pico/unique_id.h"
#include "tusb.h"

uint8_t tud_network_mac_address[6] = {0x02, 0x50, 0x44, 0x43, 0x4d, 0x01};

static net_usb_config_t s_config;
static struct netif s_netif;
static struct pbuf *s_received_frame;
static bool s_initialized;
static ip4_addr_t s_device_address;
static ip4_addr_t s_host_address;
static ip4_addr_t s_netmask;
static ip4_addr_t s_gateway;
static dhcp_entry_t s_dhcp_entry;
static dhcp_config_t s_dhcp_config;
static char s_device_ip[16] = "0.0.0.0";
static char s_host_ip[16] = "0.0.0.0";

static void set_ip4(ip4_addr_t *address, const uint8_t octets[4]) {
    IP4_ADDR(address, octets[0], octets[1], octets[2], octets[3]);
}

void net_usb_prepare_identity(void) {
    pico_unique_board_id_t id;
    pico_get_unique_board_id(&id);
    tud_network_mac_address[0] = 0x02;
    for (size_t i = 0; i < 5; ++i)
        tud_network_mac_address[i + 1] = id.id[i + 3];
}

static err_t linkoutput_cb(struct netif *netif, struct pbuf *p) {
    (void)netif;
    if (!tud_ready()) return ERR_USE;
    if (!tud_network_can_xmit(p->tot_len)) return ERR_MEM;
    tud_network_xmit(p, 0);
    return ERR_OK;
}

static err_t netif_init_cb(struct netif *netif) {
    netif->mtu = CFG_TUD_NET_MTU;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP |
                   NETIF_FLAG_LINK_UP | NETIF_FLAG_UP;
    netif->name[0] = s_config.interface_name[0];
    netif->name[1] = s_config.interface_name[1];
    netif->linkoutput = linkoutput_cb;
    netif->output = etharp_output;
    return ERR_OK;
}

bool net_usb_init(const net_usb_config_t *config) {
    if (!config || !config->dhcp_domain || !config->interface_name[0] ||
        !config->interface_name[1]) {
        return false;
    }

    s_config = *config;
    set_ip4(&s_device_address, s_config.device_ip);
    set_ip4(&s_host_address, s_config.host_ip);
    IP4_ADDR(&s_netmask, 255, 255, 255, 0);
    IP4_ADDR(&s_gateway, 0, 0, 0, 0);
    (void)snprintf(s_device_ip, sizeof(s_device_ip), "%u.%u.%u.%u",
                   s_config.device_ip[0], s_config.device_ip[1],
                   s_config.device_ip[2], s_config.device_ip[3]);
    (void)snprintf(s_host_ip, sizeof(s_host_ip), "%u.%u.%u.%u",
                   s_config.host_ip[0], s_config.host_ip[1],
                   s_config.host_ip[2], s_config.host_ip[3]);

    memset(&s_netif, 0, sizeof(s_netif));
    memset(&s_dhcp_entry, 0, sizeof(s_dhcp_entry));
    s_dhcp_entry.addr = s_host_address;
    s_dhcp_entry.lease = 24u * 60u * 60u;
    s_dhcp_config = (dhcp_config_t){
        .router = s_gateway,
        .port = 67,
        .dns = s_gateway,
        .domain = s_config.dhcp_domain,
        .num_entry = 1,
        .entries = &s_dhcp_entry,
    };

    lwip_init();
    s_netif.hwaddr_len = sizeof(tud_network_mac_address);
    memcpy(s_netif.hwaddr, tud_network_mac_address,
           sizeof(tud_network_mac_address));
    s_netif.hwaddr[5] ^= 1u;

    if (!netif_add(&s_netif, &s_device_address, &s_netmask, &s_gateway, NULL,
                   netif_init_cb, ip_input)) {
        return false;
    }
    netif_set_default(&s_netif);
    netif_set_up(&s_netif);
    netif_set_link_up(&s_netif);
    s_initialized = dhserv_init(&s_dhcp_config) == ERR_OK;
    return s_initialized;
}

void net_usb_task(void) {
    if (s_received_frame) {
        struct pbuf *frame = s_received_frame;
        s_received_frame = NULL;
        if (ethernet_input(frame, &s_netif) != ERR_OK) pbuf_free(frame);
        tud_network_recv_renew();
    }
    sys_check_timeouts();
}

bool net_usb_ready(void) {
    return s_initialized && tud_mounted() && netif_is_up(&s_netif) &&
           netif_is_link_up(&s_netif);
}

const char *net_usb_device_ip(void) { return s_device_ip; }
const char *net_usb_host_ip(void) { return s_host_ip; }

bool tud_network_recv_cb(const uint8_t *src, uint16_t size) {
    if (s_received_frame) return false;
    if (!size) return true;
    struct pbuf *p = pbuf_alloc(PBUF_RAW, size, PBUF_POOL);
    if (!p || pbuf_take(p, src, size) != ERR_OK) {
        if (p) pbuf_free(p);
        return false;
    }
    s_received_frame = p;
    return true;
}

uint16_t tud_network_xmit_cb(uint8_t *dst, void *ref, uint16_t arg) {
    (void)arg;
    struct pbuf *p = (struct pbuf *)ref;
    return pbuf_copy_partial(p, dst, p->tot_len, 0);
}

void tud_network_init_cb(void) {
    if (s_received_frame) {
        pbuf_free(s_received_frame);
        s_received_frame = NULL;
    }
}

/*
 * Since the Windows 11 update KB5124008 (September 2026), the network driver of
 * Windows refuses to start the adapter (code 10) if the divisors in the NTB
 * parameters are below 4. The pinned TinyUSB reports 1, although it aligns all
 * packets to 4 bytes. So it can just as well report 4, as newer versions do
 * (hathach/tinyusb#3914).
 *
 * The linker sends all calls of tud_control_xfer() here, see
 * picodeck_common.cmake.
 */
#define SMALLEST_DIVISOR 4u

bool __real_tud_control_xfer(uint8_t rhport,
                             tusb_control_request_t const *request,
                             void *buffer, uint16_t length);
bool __wrap_tud_control_xfer(uint8_t rhport,
                             tusb_control_request_t const *request,
                             void *buffer, uint16_t length);

bool __wrap_tud_control_xfer(uint8_t rhport,
                             tusb_control_request_t const *request,
                             void *buffer, uint16_t length) {
    static ntb_parameters_t parameters; /* must stay valid during the transfer */
    if (request->bmRequestType_bit.type == TUSB_REQ_TYPE_CLASS &&
        request->bmRequestType_bit.direction == TUSB_DIR_IN &&
        request->bRequest == NCM_GET_NTB_PARAMETERS &&
        length == sizeof(parameters)) {
        memcpy(&parameters, buffer, sizeof(parameters));
        /* What the Pico sends must be aligned like that. */
        if (parameters.wNdbInDivisor < SMALLEST_DIVISOR &&
            parameters.wNdbInAlignment % SMALLEST_DIVISOR == 0)
            parameters.wNdbInDivisor = SMALLEST_DIVISOR;
        if (parameters.wNdbOutDivisor < SMALLEST_DIVISOR)
            parameters.wNdbOutDivisor = SMALLEST_DIVISOR;
        buffer = &parameters;
    }
    return __real_tud_control_xfer(rhport, request, buffer, length);
}
