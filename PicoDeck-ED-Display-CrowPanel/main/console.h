#pragma once

#include <stdbool.h>
#include <stddef.h>

/*
 * Line-based test console on the USB-C serial port (115200 baud):
 *   shot        dump the screen (decode with tools/screenshot.py)
 *   tap X Y     simulate a touch
 *   json {...}  feed one EDDJSON message to the parser
 *   sound N     play effect N (order of sound_t)
 *   click US    set the length of the touch click and play it
 *   key N       press the key with HID usage N on the Bluetooth keyboard
 *   bt          print the Bluetooth state
 *   btdrop      end the Bluetooth connection
 *   heap        print free memory
 */

typedef enum {
    CONSOLE_NONE = 0,
    CONSOLE_SHOT,
    CONSOLE_TAP,
    CONSOLE_JSON,
    CONSOLE_HEAP,
    CONSOLE_SOUND,
    CONSOLE_CLICK,
    CONSOLE_KEY,
    CONSOLE_BT,
    CONSOLE_BT_DROP,
} console_command_t;

typedef struct {
    console_command_t command;
    int x, y; /* the number of other commands is in x */
    const char *json; /* valid until the next console_poll() */
    size_t json_length;
} console_event_t;

void console_init(void);
bool console_poll(console_event_t *event);
void console_dump_screen(void);
