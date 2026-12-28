#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Bluetooth LE keyboard (HID over GATT). Runs next to Wi-Fi. */

typedef enum {
    BT_KEYBOARD_OFF = 0,
    BT_KEYBOARD_WAITING,   /* visible to PCs, not connected */
    BT_KEYBOARD_CONNECTED, /* connected, not usable yet */
    BT_KEYBOARD_READY,
} bt_keyboard_state_t;

/* Call after net_wifi_init(). Without this call Bluetooth stays off and uses
 * no radio time. It cannot be stopped again without a restart. */
void bt_keyboard_init(void);
bool bt_keyboard_started(void);
/* Takes the name from the settings. */
void bt_keyboard_name_changed(void);
bt_keyboard_state_t bt_keyboard_state(void);
/* Presses a key (HID usage, keyboard page) for a short time, after the keys
 * that are still waiting. Returns false if no PC is ready or too many wait. */
bool bt_keyboard_press(uint8_t usage, uint64_t now_ms);
/* Releases the key in time and keeps the panel visible; call regularly. */
void bt_keyboard_task(bool wifi_settled, uint64_t now_ms);
/* Ends the connection, to test that it comes back. */
void bt_keyboard_drop(void);
/* Logs the connection parameters. */
void bt_keyboard_log(void);
