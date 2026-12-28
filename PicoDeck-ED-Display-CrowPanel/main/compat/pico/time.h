#pragma once

/* Pico SDK clock used by the shared sources, mapped to ESP-IDF. */

#include <stdint.h>

#include "esp_timer.h"

static inline uint64_t time_us_64(void) {
    return (uint64_t)esp_timer_get_time();
}
