#include "bt_keyboard.h"

#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/hci_common.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "settings.h"

#define APPEARANCE_KEYBOARD 0x03C1
/*
 * Longer than on the Pico (60 ms): next to Wi-Fi each report arrives up to
 * 100 ms late, and the game must still see the key down. Shorter than the
 * keyboard repeat delay of Windows (250 ms or more).
 */
#define KEY_DOWN_MS 150u
/* Between two keys, so that the same key twice is not seen as one. */
#define KEY_GAP_MS 80u
#define KEY_QUEUE 6u
/*
 * Windows encrypts a known connection by itself. Asking at the same moment, or
 * changing the connection parameters meanwhile, broke the encryption (MIC
 * failure) and the link, so both wait.
 */
#define ASK_ENCRYPTION_MS 3000u
#define ASK_PARAMETERS_MS 8000u
/* New connections fail easily while Wi-Fi is still looking for its network. */
#define WAIT_FOR_WIFI_MS 20000u
#define ADVERTISE_RETRY_MS 500u
#define STUCK_ATTEMPTS 5u /* 2.5 s */

#define UUID_HID_SERVICE 0x1812
#define UUID_REPORT 0x2A4D
#define UUID_REPORT_REFERENCE 0x2908

static const char *TAG = "bt_keyboard";

/* Not declared by any NimBLE header. */
void ble_store_config_init(void);

static const uint8_t REPORT_MAP[] = {
    0x05, 0x01,       /* Usage Page (Generic Desktop) */
    0x09, 0x06,       /* Usage (Keyboard) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, 0x01,       /*   Report ID (1) */
    0x05, 0x07,       /*   Usage Page (Keyboard) */
    0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x08, 0x81, 0x02, /* 8 modifier bits */
    0x75, 0x08, 0x95, 0x01, 0x81, 0x01, /* reserved byte */
    0x05, 0x08, 0x19, 0x01, 0x29, 0x05, /* LEDs, required by some hosts */
    0x75, 0x01, 0x95, 0x05, 0x91, 0x02,
    0x75, 0x03, 0x95, 0x01, 0x91, 0x01,
    0x05, 0x07, 0x19, 0x00, 0x2A, 0xFF, 0x00,
    0x15, 0x00, 0x26, 0xFF, 0x00,
    0x75, 0x08, 0x95, 0x06, 0x81, 0x00, /* 6 keys */
    0xC0,
};
static const uint8_t HID_INFORMATION[] = {0x11, 0x01, 0x00, 0x02};
/* Report ID, then type: 1 input, 2 output. */
static const uint8_t INPUT_REFERENCE[] = {1, 1};
static const uint8_t OUTPUT_REFERENCE[] = {1, 2};
/* Vendor source USB, Espressif 0x303A, product 0x4004, version 1. */
static const uint8_t PNP_ID[] = {0x02, 0x3A, 0x30, 0x04, 0x40, 0x01, 0x00};
static const uint8_t BATTERY_LEVEL[] = {100};
static const uint8_t PROTOCOL_REPORT[] = {1};

typedef struct {
    const uint8_t *data;
    uint8_t length;
} blob_t;

static const blob_t VALUE_REPORT_MAP = {REPORT_MAP, sizeof(REPORT_MAP)};
static const blob_t VALUE_INFORMATION = {HID_INFORMATION,
                                         sizeof(HID_INFORMATION)};
static const blob_t VALUE_INPUT_REFERENCE = {INPUT_REFERENCE,
                                             sizeof(INPUT_REFERENCE)};
static const blob_t VALUE_OUTPUT_REFERENCE = {OUTPUT_REFERENCE,
                                              sizeof(OUTPUT_REFERENCE)};
static const blob_t VALUE_PNP_ID = {PNP_ID, sizeof(PNP_ID)};
static const blob_t VALUE_BATTERY = {BATTERY_LEVEL, sizeof(BATTERY_LEVEL)};
static const blob_t VALUE_PROTOCOL = {PROTOCOL_REPORT,
                                      sizeof(PROTOCOL_REPORT)};

static uint8_t s_address_type;
static uint16_t s_input_handle;
static volatile uint16_t s_connection = BLE_HS_CONN_HANDLE_NONE;
static volatile bool s_encrypted;
static volatile bool s_subscribed;
static bool s_requested;
static volatile bool s_started;
static volatile uint32_t s_connected_ms;
static volatile bool s_ask_encryption;
static volatile bool s_ask_parameters;
static uint8_t s_report[8];
static bool s_key_down;
/* End of the current key or gap. */
static uint64_t s_next_step_ms;
static uint8_t s_queue[KEY_QUEUE];
static unsigned s_queued;

/*
 * NimBLE asks a new peer for its version, its features and longer packets. A
 * Bluetooth 4.0 adapter (tested: CSR8510) does not know the last two, and if it
 * starts the encryption at the same moment, the link hangs before NimBLE has
 * reported it. A keyboard needs none of this. Refusing the commands makes
 * NimBLE report the connection at once. Linked with --wrap, see CMakeLists.txt.
 */
int __real_ble_hs_hci_cmd_tx(uint16_t opcode, const void *command,
                             uint8_t command_length, void *response,
                             uint8_t response_length);
int __wrap_ble_hs_hci_cmd_tx(uint16_t opcode, const void *command,
                             uint8_t command_length, void *response,
                             uint8_t response_length);

int __wrap_ble_hs_hci_cmd_tx(uint16_t opcode, const void *command,
                             uint8_t command_length, void *response,
                             uint8_t response_length) {
    switch (opcode) {
    case BLE_HCI_OP(BLE_HCI_OGF_LINK_CTRL, BLE_HCI_OCF_RD_REM_VER_INFO):
    case BLE_HCI_OP(BLE_HCI_OGF_LE, BLE_HCI_OCF_LE_RD_REM_FEAT):
    case BLE_HCI_OP(BLE_HCI_OGF_LE, BLE_HCI_OCF_LE_SET_DATA_LEN):
        return BLE_HS_ENOTSUP;
    default:
        return __real_ble_hs_hci_cmd_tx(opcode, command, command_length,
                                        response, response_length);
    }
}

static int read_blob(uint16_t connection, uint16_t attribute,
                     struct ble_gatt_access_ctxt *context, void *argument) {
    (void)connection;
    (void)attribute;
    const blob_t *value = argument;
    if (context->op != BLE_GATT_ACCESS_OP_READ_CHR &&
        context->op != BLE_GATT_ACCESS_OP_READ_DSC)
        return 0; /* protocol mode: only report mode exists */
    return os_mbuf_append(context->om, value->data, value->length)
               ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
}

static int access_input(uint16_t connection, uint16_t attribute,
                        struct ble_gatt_access_ctxt *context, void *argument) {
    (void)connection;
    (void)attribute;
    (void)argument;
    return os_mbuf_append(context->om, s_report, sizeof(s_report))
               ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
}

/* LED state and suspend: accepted, not used. */
static int access_ignored(uint16_t connection, uint16_t attribute,
                          struct ble_gatt_access_ctxt *context,
                          void *argument) {
    (void)connection;
    (void)attribute;
    (void)argument;
    static const uint8_t zero;
    if (context->op != BLE_GATT_ACCESS_OP_READ_CHR) return 0;
    return os_mbuf_append(context->om, &zero, 1) ? BLE_ATT_ERR_INSUFFICIENT_RES
                                                 : 0;
}

#define READ_ENCRYPTED (BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC)

static const struct ble_gatt_svc_def SERVICES[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(UUID_HID_SERVICE),
        .characteristics = (struct ble_gatt_chr_def[]) {
            {.uuid = BLE_UUID16_DECLARE(0x2A4A), /* HID information */
             .access_cb = read_blob, .arg = (void *)&VALUE_INFORMATION,
             .flags = READ_ENCRYPTED},
            {.uuid = BLE_UUID16_DECLARE(0x2A4B), /* report map */
             .access_cb = read_blob, .arg = (void *)&VALUE_REPORT_MAP,
             .flags = READ_ENCRYPTED},
            {.uuid = BLE_UUID16_DECLARE(0x2A4C), /* control point */
             .access_cb = access_ignored,
             .flags = BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC},
            {.uuid = BLE_UUID16_DECLARE(0x2A4E), /* protocol mode */
             .access_cb = read_blob, .arg = (void *)&VALUE_PROTOCOL,
             .flags = READ_ENCRYPTED | BLE_GATT_CHR_F_WRITE_NO_RSP |
                      BLE_GATT_CHR_F_WRITE_ENC},
            {.uuid = BLE_UUID16_DECLARE(UUID_REPORT), /* keys */
             .access_cb = access_input, .val_handle = &s_input_handle,
             .flags = READ_ENCRYPTED | BLE_GATT_CHR_F_NOTIFY,
             .descriptors = (struct ble_gatt_dsc_def[]) {
                 {.uuid = BLE_UUID16_DECLARE(UUID_REPORT_REFERENCE),
                  .access_cb = read_blob,
                  .arg = (void *)&VALUE_INPUT_REFERENCE,
                  .att_flags = BLE_ATT_F_READ | BLE_ATT_F_READ_ENC},
                 {0},
             }},
            {.uuid = BLE_UUID16_DECLARE(UUID_REPORT), /* LEDs */
             .access_cb = access_ignored,
             .flags = READ_ENCRYPTED | BLE_GATT_CHR_F_WRITE |
                      BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC,
             .descriptors = (struct ble_gatt_dsc_def[]) {
                 {.uuid = BLE_UUID16_DECLARE(UUID_REPORT_REFERENCE),
                  .access_cb = read_blob,
                  .arg = (void *)&VALUE_OUTPUT_REFERENCE,
                  .att_flags = BLE_ATT_F_READ | BLE_ATT_F_READ_ENC},
                 {0},
             }},
            {0},
        },
    },
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x180A), /* device information */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {.uuid = BLE_UUID16_DECLARE(0x2A50), .access_cb = read_blob,
             .arg = (void *)&VALUE_PNP_ID, .flags = BLE_GATT_CHR_F_READ},
            {0},
        },
    },
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x180F), /* battery, mandatory for HID */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {.uuid = BLE_UUID16_DECLARE(0x2A19), .access_cb = read_blob,
             .arg = (void *)&VALUE_BATTERY, .flags = BLE_GATT_CHR_F_READ},
            {0},
        },
    },
    {0},
};

static int on_gap_event(struct ble_gap_event *event, void *argument);

/* Last resort: a connection that occupies the only slot but was never reported.
 */
static void end_stuck_connection(void) {
    /* The controller numbers its few connections from 0 or 1. */
    for (uint16_t handle = 0; handle < 8; ++handle) {
        struct ble_gap_conn_desc connection;
        if (ble_gap_conn_find(handle, &connection) != 0) continue;
        int error = ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM);
        ESP_LOGW(TAG, "Ending stuck connection %u, encrypted %d, result %d",
                 handle, connection.sec_state.encrypted, error);
    }
}

static void advertise(void) {
    static unsigned no_slot;
    const ble_uuid16_t service = BLE_UUID16_INIT(UUID_HID_SERVICE);
    const struct ble_hs_adv_fields fields = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .uuids16 = &service,
        .num_uuids16 = 1,
        .uuids16_is_complete = 1,
        .appearance = APPEARANCE_KEYBOARD,
        .appearance_is_present = 1,
        .name = (const uint8_t *)g_settings.bt_name,
        .name_len = strlen(g_settings.bt_name),
        .name_is_complete = 1,
    };
    const struct ble_gap_adv_params parameters = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
        .itvl_min = BLE_GAP_ADV_ITVL_MS(60),
        .itvl_max = BLE_GAP_ADV_ITVL_MS(100),
    };
    int error = ble_gap_adv_set_fields(&fields);
    if (!error)
        error = ble_gap_adv_start(s_address_type, NULL, BLE_HS_FOREVER,
                                  &parameters, on_gap_event, NULL);
    if (!error) ESP_LOGI(TAG, "Visible as \"%s\"", g_settings.bt_name);
    else if (error != BLE_HS_ENOMEM && error != BLE_HS_EALREADY)
        ESP_LOGW(TAG, "Advertising failed: %d", error);
    /* No free slot is normal for a moment while a PC connects. */
    no_slot = error == BLE_HS_ENOMEM ? no_slot + 1 : 0;
    if (no_slot >= STUCK_ATTEMPTS) {
        no_slot = 0;
        end_stuck_connection();
    }
}

static int on_gap_event(struct ble_gap_event *event, void *argument) {
    (void)argument;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        ESP_LOGI(TAG, "Connect, status %d", event->connect.status);
        if (event->connect.status) {
            break; /* bt_keyboard_task() advertises again */
        }
        s_encrypted = s_subscribed = false;
        s_connected_ms = (uint32_t)(esp_timer_get_time() / 1000);
        s_ask_encryption = s_ask_parameters = true;
        s_connection = event->connect.conn_handle;
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "Disconnect, reason 0x%x", event->disconnect.reason);
        s_connection = BLE_HS_CONN_HANDLE_NONE;
        s_encrypted = s_subscribed = false;
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        ESP_LOGI(TAG, "Encryption, status %d", event->enc_change.status);
        s_encrypted = event->enc_change.status == 0;
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == s_input_handle) {
            s_subscribed = event->subscribe.cur_notify;
            ESP_LOGI(TAG, "Keys %s", s_subscribed ? "enabled" : "disabled");
        }
        break;
    case BLE_GAP_EVENT_CONN_UPDATE:
        bt_keyboard_log();
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        /* The PC forgot the panel: forget the PC as well and pair again. */
        struct ble_gap_conn_desc connection;
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle,
                              &connection) == 0)
            (void)ble_store_util_delete_peer(&connection.peer_id_addr);
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    default:
        break;
    }
    return 0;
}

static void on_sync(void) {
    int error = ble_hs_util_ensure_addr(0);
    if (!error) error = ble_hs_id_infer_auto(0, &s_address_type);
    if (error) {
        ESP_LOGE(TAG, "No Bluetooth address: %d", error);
        return;
    }
    s_started = true;
}

static void on_reset(int reason) {
    ESP_LOGW(TAG, "Bluetooth reset, reason %d", reason);
    s_connection = BLE_HS_CONN_HANDLE_NONE;
    s_started = s_encrypted = s_subscribed = false;
}

static void host_task(void *context) {
    (void)context;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

bool bt_keyboard_started(void) { return s_requested; }

void bt_keyboard_name_changed(void) {
    if (!s_started) return;
    (void)ble_svc_gap_device_name_set(g_settings.bt_name);
    /* bt_keyboard_task() starts it again with the new name. */
    if (ble_gap_adv_active()) (void)ble_gap_adv_stop();
}

void bt_keyboard_init(void) {
    s_requested = true;
    esp_err_t error = nimble_port_init();
    if (error != ESP_OK) {
        /* The display works without it. */
        ESP_LOGE(TAG, "Bluetooth start failed: %s", esp_err_to_name(error));
        return;
    }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC |
                                 BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC |
                                   BLE_SM_PAIR_KEY_DIST_ID;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    int result = ble_gatts_count_cfg(SERVICES);
    if (!result) result = ble_gatts_add_svcs(SERVICES);
    if (!result) result = ble_svc_gap_device_name_set(g_settings.bt_name);
    if (!result)
        result = ble_svc_gap_device_appearance_set(APPEARANCE_KEYBOARD);
    if (result) {
        ESP_LOGE(TAG, "Bluetooth services failed: %d", result);
        return;
    }
    ble_store_config_init();
    nimble_port_freertos_init(host_task);
}

bt_keyboard_state_t bt_keyboard_state(void) {
    if (!s_started) return BT_KEYBOARD_OFF;
    if (s_connection == BLE_HS_CONN_HANDLE_NONE) return BT_KEYBOARD_WAITING;
    return s_encrypted && s_subscribed ? BT_KEYBOARD_READY
                                       : BT_KEYBOARD_CONNECTED;
}

static bool send_report(void) {
    struct os_mbuf *data = ble_hs_mbuf_from_flat(s_report, sizeof(s_report));
    /* ble_gatts_notify_custom() frees the buffer in every case. */
    return data && ble_gatts_notify_custom(s_connection, s_input_handle,
                                           data) == 0;
}

static void send_next_key(uint64_t now_ms) {
    if (s_key_down) {
        s_report[2] = 0;
        /* Repeat until it is sent, otherwise the key would stay down. The PC
         * releases it by itself if the connection is lost. */
        if (bt_keyboard_state() == BT_KEYBOARD_READY && !send_report()) return;
        s_key_down = false;
        s_next_step_ms = now_ms + KEY_GAP_MS;
    } else if (bt_keyboard_state() != BT_KEYBOARD_READY) {
        s_queued = 0; /* must not arrive much later */
    } else if (s_queued) {
        s_report[2] = s_queue[0];
        if (!send_report()) return;
        s_key_down = true;
        s_next_step_ms = now_ms + KEY_DOWN_MS;
        memmove(s_queue, s_queue + 1, --s_queued);
    }
}

bool bt_keyboard_press(uint8_t usage, uint64_t now_ms) {
    if (bt_keyboard_state() != BT_KEYBOARD_READY || s_queued >= KEY_QUEUE)
        return false;
    s_queue[s_queued++] = usage;
    if (now_ms >= s_next_step_ms) send_next_key(now_ms);
    return true;
}

static void settle_connection(uint32_t age_ms) {
    if (s_ask_encryption && age_ms >= ASK_ENCRYPTION_MS) {
        s_ask_encryption = false;
        if (!s_encrypted) (void)ble_gap_security_initiate(s_connection);
    }
    if (s_ask_parameters && age_ms >= ASK_PARAMETERS_MS && s_encrypted) {
        s_ask_parameters = false;
        /* A long timeout survives the time slices given to Wi-Fi. */
        const struct ble_gap_upd_params parameters = {
            .itvl_min = 12, /* 15 ms */
            .itvl_max = 24, /* 30 ms */
            .latency = 0,
            .supervision_timeout = 600, /* 6 s */
        };
        (void)ble_gap_update_params(s_connection, &parameters);
    }
}

void bt_keyboard_task(bool wifi_settled, uint64_t now_ms) {
    static uint64_t next_advertise_ms;
    if (s_connection != BLE_HS_CONN_HANDLE_NONE) {
        settle_connection((uint32_t)now_ms - s_connected_ms);
    } else if (s_started && now_ms >= next_advertise_ms &&
               (wifi_settled || now_ms >= WAIT_FOR_WIFI_MS)) {
        /* Advertising stops with every connection attempt, also with those
         * that are never reported as an event. */
        next_advertise_ms = now_ms + ADVERTISE_RETRY_MS;
        if (!ble_gap_adv_active()) advertise();
    }
    if (now_ms >= s_next_step_ms) send_next_key(now_ms);
}

void bt_keyboard_drop(void) {
    if (s_connection != BLE_HS_CONN_HANDLE_NONE)
        (void)ble_gap_terminate(s_connection, BLE_ERR_REM_USER_CONN_TERM);
}

void bt_keyboard_log(void) {
    struct ble_gap_conn_desc connection;
    if (s_connection == BLE_HS_CONN_HANDLE_NONE ||
        ble_gap_conn_find(s_connection, &connection) != 0) {
        ESP_LOGI(TAG, "State %d, not connected, advertising %d",
                 bt_keyboard_state(), ble_gap_adv_active());
        return;
    }
    int8_t rssi = 0;
    (void)ble_gap_conn_rssi(s_connection, &rssi);
    ESP_LOGI(TAG, "State %d, interval %u us, latency %u, timeout %u ms, "
             "encrypted %d, bonded %d, RSSI %d", bt_keyboard_state(),
             connection.conn_itvl * 1250u, connection.conn_latency,
             connection.supervision_timeout * 10u,
             connection.sec_state.encrypted, connection.sec_state.bonded,
             rssi);
}
