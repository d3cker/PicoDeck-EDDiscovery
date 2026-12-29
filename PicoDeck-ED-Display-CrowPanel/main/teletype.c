#include "teletype.h"

#include <math.h>

#define LETTER_FRAMES 384 /* 17.4 ms */
#define RATCHET_TEETH 3
#define TOOTH_FRAMES 256 /* 11.6 ms */

static uint32_t s_random = 0x2545f491u;

static float noise(void) { /* -1 to 1 */
    s_random ^= s_random << 13;
    s_random ^= s_random >> 17;
    s_random ^= s_random << 5;
    return (float)(int32_t)s_random / 2147483648.0f;
}

static float vary(float value, float part) {
    return value * (1.0f + part * noise());
}

/* A piece of metal that rings for a moment after a hit */
typedef struct {
    float a, b, y1, y2;
} ring_t;

static ring_t ring(float hz, float decay_ms) {
    float r = expf(-1000.0f / (decay_ms * TELETYPE_RATE));
    return (ring_t){.a = 2 * r * cosf(6.2831853f * hz / TELETYPE_RATE),
                    .b = -r * r};
}

static float ring_next(ring_t *metal, float hit) {
    float y = hit + metal->a * metal->y1 + metal->b * metal->y2;
    metal->y2 = metal->y1;
    metal->y1 = y;
    return y;
}

/* A hit, and a softer one when the lever falls back (0: none). */
static void strike(float *out, int frames, float peak, float pitch,
                   int fall_back) {
    ring_t lever = ring(vary(1900 * pitch, 0.12f), 2.6f);
    ring_t type = ring(vary(4300 * pitch, 0.10f), 1.2f);
    ring_t frame = ring(vary(620 * pitch, 0.08f), 5.0f);
    float highest = 1e-6f, hit = 1;
    const float fade = expf(-1000.0f / (0.7f * TELETYPE_RATE));
    for (int i = 0; i < frames; ++i) {
        if (fall_back && i == fall_back) hit += 0.45f;
        float push = hit * noise();
        hit *= fade;
        out[i] = 0.5f * push + ring_next(&lever, 0.55f * push) +
                 ring_next(&type, 0.40f * push) +
                 ring_next(&frame, 0.30f * push);
        /* Ends without a step */
        if (frames - i < 32) out[i] *= (float)(frames - i) / 32.0f;
        if (fabsf(out[i]) > highest) highest = fabsf(out[i]);
    }
    for (int i = 0; i < frames; ++i) out[i] *= peak / highest;
}

int teletype_render(teletype_t noise_kind, int part, float *out) {
    if (noise_kind == TELETYPE_LETTER) {
        if (part) return 0;
        strike(out, LETTER_FRAMES, vary(0.50f, 0.20f), 1.0f, 0);
        return LETTER_FRAMES;
    }
    if (part < RATCHET_TEETH) {
        strike(out, TOOTH_FRAMES, vary(0.30f, 0.15f), 1.25f + 0.03f * part, 0);
        return TOOTH_FRAMES;
    }
    if (part > RATCHET_TEETH) return 0;
    strike(out, TELETYPE_PART_FRAMES, 0.62f, 0.72f, 260);
    return TELETYPE_PART_FRAMES;
}
