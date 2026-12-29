#pragma once

#include <stdbool.h>

/*
 * Sound effects on the on-board buzzer or on a speaker connected to SPK.
 * Ordered by priority: a sound interrupts the ones above it in this list.
 */
typedef enum {
    SOUND_LETTER = 0,  /* letters appear; rattles on while it is repeated */
    SOUND_LINE,        /* the end of a line of them */
    SOUND_TOUCH,
    SOUND_SCAN,        /* new body or station; only on the info panel */
    SOUND_ROUTE_CLEARED,
    SOUND_ROUTE,       /* new or longer route */
    SOUND_JUMP,        /* fewer jumps left */
    SOUND_ARRIVED,     /* no jumps left */
    SOUND_SHIELDS_UP,
    SOUND_LOW_FUEL,
    SOUND_DANGER,
    SOUND_OVERHEAT,
    SOUND_SHIELDS_DOWN,
    SOUND_INTERDICT,
    SOUND_COUNT,
} sound_t;

/* Call after settings_load() and panel_io_init(). */
void sound_init(void);
/* Returns at once. Does nothing if this sound is turned off in the settings. */
void sound_play(sound_t sound);
/* Length of the buzzer pulse for a touch, for tuning; not saved. */
void sound_set_click_us(int us);
