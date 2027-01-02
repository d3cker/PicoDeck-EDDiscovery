#pragma once

#include <stdint.h>
#include "sound.h"

/* One voice on the sound task. Each section is a finite sound, in stereo
 * with the same samples in both channels for the mono speaker. */
#define SHIP_SFX_RATE 22050
void ship_sfx_start(sound_t sound, uint32_t seed);
int ship_sfx_render(int16_t *stereo, int frames, bool fade_out);
