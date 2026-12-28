#pragma once

/* Pico SDK random source used by the shared sources, mapped to ESP-IDF. */

#include <stdint.h>

#include "esp_random.h"

static inline uint32_t get_rand_32(void) { return esp_random(); }
