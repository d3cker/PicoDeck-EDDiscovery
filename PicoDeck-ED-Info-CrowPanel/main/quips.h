#pragma once

#include "system_info.h"

/* Comments of the ship's computer. The same body always gets the same one. */
const char *quip_for_body(const body_t *body);
const char *quip_for_system(const system_info_t *info);
