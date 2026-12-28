#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "edd_state.h"

/* Decides which change of the telemetry makes which sound. */

#define SHIP_TYPE_CAPACITY 24

/* Copies "ShipType" (MainShip, SRV, OnFoot, None, ...) from an indicator
 * message; the shared parser does not keep it. Other messages change nothing. */
void sound_events_ship_type(const char *json, size_t length,
                            char ship_type[SHIP_TYPE_CAPACITY]);
/* Call regularly. Nothing sounds until shortly after connecting, because the
 * first answers describe the present state, not a change. */
void sound_events_update(const edd_state_t *state, const char *ship_type,
                         bool online, uint64_t now_ms);
