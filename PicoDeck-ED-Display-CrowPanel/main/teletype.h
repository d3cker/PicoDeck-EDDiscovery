#pragma once

#include <stdint.h>

/*
 * The noises of a teletype or an old adding machine, for the speaker: type bars
 * that hit the paper and the ratchet of the carriage. Plain C without ESP-IDF,
 * so it can also be rendered and listened to on a PC.
 */

#define TELETYPE_RATE 22050
#define TELETYPE_PART_FRAMES 768

typedef enum {
    TELETYPE_LETTER = 0, /* one type bar, 17 ms; many in a row are a rattle */
    TELETYPE_LINE,       /* short ratchet and stop of the carriage, 70 ms */
} teletype_t;

/* Renders one part of the noise into out, up to TELETYPE_PART_FRAMES values from
 * -1 to 1. Start with part 0. Returns the number of frames, 0 after the last part. */
int teletype_render(teletype_t noise, int part, float *out);
