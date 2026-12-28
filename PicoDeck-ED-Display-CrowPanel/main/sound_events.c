#include "sound_events.h"

#include <string.h>

#include "sound.h"

#define SETTLE_MS 3000u
/* Heat and danger can flicker around their limit. */
#define REPEAT_MS 4000u

typedef struct {
    bool active;
    uint64_t quiet_until_ms;
} alarm_t;

static const char *find(const char *text, const char *end, const char *what) {
    size_t length = strlen(what);
    for (; (size_t)(end - text) >= length; ++text)
        if (memcmp(text, what, length) == 0) return text + length;
    return NULL;
}

void sound_events_ship_type(const char *json, size_t length,
                            char ship_type[SHIP_TYPE_CAPACITY]) {
    const char *end = json + length;
    /* "indicator" and "indicatorpush"; the type is the first member. */
    const char *head = length > 64 ? json + 64 : end;
    if (!find(json, head, "\"indicator")) return;
    const char *value = find(json, end, "\"ShipType\"");
    if (!value) return;
    while (value < end && (*value == ' ' || *value == ':')) ++value;
    size_t out = 0;
    if (value < end && *value == '"')
        for (++value; value < end && *value != '"' &&
                      out + 1 < SHIP_TYPE_CAPACITY; ++value)
            ship_type[out++] = *value;
    ship_type[out] = 0;
}

static void alarm(alarm_t *alarm, bool active, sound_t sound, bool audible,
                  uint64_t now_ms) {
    if (active && !alarm->active && audible &&
        now_ms >= alarm->quiet_until_ms) {
        sound_play(sound);
        alarm->quiet_until_ms = now_ms + REPEAT_MS;
    }
    alarm->active = active;
}

static void jumps_changed(int before, int after) {
    if (after > before) {
        /* 0 without a route before it is EDDiscovery reporting "none". */
        if (after > 0) sound_play(SOUND_ROUTE);
    } else if (after > 0) {
        sound_play(SOUND_JUMP);
    } else if (before > 0) {
        sound_play(after == 0 ? SOUND_ARRIVED : SOUND_ROUTE_CLEARED);
    }
}

void sound_events_update(const edd_state_t *state, const char *ship_type,
                         bool online, uint64_t now_ms) {
    static uint64_t audible_at_ms;
    static bool was_online;
    static int jumps = -1;
    static bool shields_up;
    static char shields_of[SHIP_TYPE_CAPACITY];
    static alarm_t overheat, low_fuel, danger, interdicted;

    if (online && !was_online) audible_at_ms = now_ms + SETTLE_MS;
    was_online = online;
    bool audible = online && now_ms >= audible_at_ms;

    if (state->remaining_jumps != jumps) {
        if (audible) jumps_changed(jumps, state->remaining_jumps);
        jumps = state->remaining_jumps;
    }

    /* Leaving the ship or the game also reports "no shields". */
    bool same_ship = strcmp(shields_of, ship_type) == 0;
    if (!same_ship) strlcpy(shields_of, ship_type, sizeof(shields_of));
    if (state->shields_up != shields_up) {
        shields_up = state->shields_up;
        if (audible && same_ship)
            sound_play(shields_up ? SOUND_SHIELDS_UP : SOUND_SHIELDS_DOWN);
    }

    alarm(&overheat, state->overheat, SOUND_OVERHEAT, audible, now_ms);
    alarm(&low_fuel, state->low_fuel, SOUND_LOW_FUEL, audible, now_ms);
    alarm(&interdicted, state->interdicted, SOUND_INTERDICT, audible, now_ms);
    /* An interdiction also sets "danger"; one alarm is enough. */
    alarm(&danger, state->danger, SOUND_DANGER,
          audible && !state->interdicted, now_ms);
}
