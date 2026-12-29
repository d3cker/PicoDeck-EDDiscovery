#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Rotating planet or star. globe_build() paints the surface from the style and
 * takes a moment (about a second on the panel); globe_draw() is fast.
 */

typedef enum {
    GLOBE_ROCKY = 0,
    GLOBE_METAL,      /* high metal content */
    GLOBE_METAL_RICH,
    GLOBE_ICY,
    GLOBE_ROCKY_ICE,
    GLOBE_EARTH,
    GLOBE_WATER,
    GLOBE_AMMONIA,
    GLOBE_GAS_1,
    GLOBE_GAS_2,
    GLOBE_GAS_3,
    GLOBE_GAS_4,
    GLOBE_GAS_5,
    GLOBE_GAS_WATER_LIFE,
    GLOBE_GAS_AMMONIA_LIFE,
    GLOBE_GAS_HELIUM,
    GLOBE_WATER_GIANT,
    GLOBE_STAR,
    GLOBE_BLACK_HOLE,
    GLOBE_KIND_COUNT,
} globe_kind_t;

typedef struct {
    globe_kind_t kind;
    uint32_t seed;
    int radius;            /* pixels, up to GLOBE_MAX_RADIUS */
    uint16_t color;        /* of a star */
    uint16_t atmosphere;   /* color of the haze */
    uint8_t haze;          /* 0 (none) to 32 */
    bool lava;
    float roll;            /* axial tilt in radians */
    float ring_inner;      /* in planet radii, 0 without rings */
    float ring_outer;
    uint8_t ring_kind;     /* 0 rocky, 1 icy, 2 metallic */
} globe_style_t;

#define GLOBE_MAX_RADIUS 150

typedef struct globe globe_t;

globe_t *globe_create(void);
void globe_build(globe_t *globe, const globe_style_t *style);
/* spin: 1024 steps per turn. reveal: 0 to 256, the part that is no longer
 * shown as a wire frame in the grid color. */
void globe_draw(const globe_t *globe, int cx, int cy, int spin, int reveal,
                uint16_t grid);
/* Average color, for maps and lists. */
uint16_t globe_kind_color(globe_kind_t kind);
