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
    SOUND_GROUP_COUNT,
} sound_group_t;

typedef struct {
    char ssid[33];
    char password[65];
    char host[16];      /* EDDiscovery PC, dotted IPv4 */
    uint8_t brightness; /* 1 (dimmest) to BRIGHTNESS_LEVELS (brightest) */
    bool sound_on;
    bool sound_speaker;   /* speaker on SPK instead of the buzzer */
    uint8_t sound_groups; /* bit per sound_group_t */
} settings_t;

extern settings_t g_settings;

void settings_load(void);
void settings_save(void);
