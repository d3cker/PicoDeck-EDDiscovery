#pragma once

#include <stdbool.h>
#include <stdint.h>

#define BRIGHTNESS_LEVELS 5

typedef enum {
    SOUND_GROUP_TOUCH = 0,
    SOUND_GROUP_JUMPS,
    SOUND_GROUP_SHIELDS,
    SOUND_GROUP_LOW_FUEL,
    SOUND_GROUP_OVERHEAT,
    SOUND_GROUP_DANGER,
    SOUND_GROUP_INTERDICT,
    /* From here on in a second saved byte, which older versions do not have. */
    SOUND_GROUP_SCAN = 8,
    SOUND_GROUP_LETTERS,
#ifdef SHIP_PANEL
    SOUND_GROUP_FLIGHT,
    SOUND_GROUP_DRIVE,
    SOUND_GROUP_POWER,
    SOUND_GROUP_CORE,
    SOUND_GROUP_BAYS,
    SOUND_GROUP_GUNS,
#endif
    SOUND_GROUP_COUNT,
} sound_group_t;

/* With the name, the Bluetooth advertisement just fits into its 31 bytes. */
#define BT_NAME_CAPACITY 19

typedef struct {
    char ssid[33];
    char password[65];
    char host[16];      /* EDDiscovery PC, dotted IPv4 */
    uint8_t brightness; /* 1 (dimmest) to BRIGHTNESS_LEVELS (brightest) */
    bool sound_on;
    bool sound_speaker;   /* speaker on SPK instead of the buzzer */
    uint16_t sound_groups; /* bit per sound_group_t */
    bool upside_down;
    bool pages;    /* ROUTE, SHIP, SYSTEM, INFO */
    bool keyboard; /* KEYS and Bluetooth; read at start-up */
    uint8_t theme;
    char bt_name[BT_NAME_CAPACITY];
    bool touch_calibrated; /* resistive touch screen only */
    float touch_map[6];    /* see touch_map.h */
} settings_t;

extern settings_t g_settings;

void settings_load(void);
void settings_save(void);
