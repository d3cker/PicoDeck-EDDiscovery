#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Low-poly models in the style of Elite Dangerous, built from code. x points
 * forward, y up, and z to the right; they fit into a ball with radius 1. */

typedef enum {
#ifdef SHIP_PANEL
    MODEL_VESSEL = 0,
    MODEL_FSD,
    MODEL_REACTOR,
    MODEL_BULKHEAD,
    MODEL_CABIN,
    MODEL_RACK,
    MODEL_GUN,
    MODEL_THRUSTER,
    MODEL_SCANNER,
    MODEL_SHIELD,
    MODEL_UNIT,
#else
    MODEL_STATION = 0,  /* Coriolis starport with its docking slot */
    MODEL_INSTALLATION,
    MODEL_HAULER,       /* megaship with cargo containers */
    MODEL_TANKER,       /* megaship with tanks */
    MODEL_LINER,        /* megaship with decks and two habitat rings */
    MODEL_BEACON,
    MODEL_CARRIER,
    MODEL_ASTEROIDS,
    MODEL_BATTLE,
    MODEL_FEDERATION,   /* a ship of each superpower */
    MODEL_EMPIRE,
    MODEL_ALLIANCE,
    MODEL_INDEPENDENT,
#endif
    MODEL_COUNT,
} model_t;

/* Samples of raw materials */
typedef enum {
    SHAPE_NUGGET = 0,
    SHAPE_CRYSTALS,
    SHAPE_CUBES,
    SHAPE_GEM,
    SHAPE_DROPS,
} shape_t;

typedef struct {
    float x, y, z;
} vec_t;

typedef struct {
    uint8_t r, g, b;
} rgb_t;

typedef struct {
    uint16_t a, b, c;
    rgb_t color;
    uint8_t glows; /* shines by itself */
    uint8_t part;
    vec_t normal;
} triangle_t;

typedef struct {
    vec_t at;
    rgb_t color;
    float radius;
    uint16_t blink_ms; /* 0: always on */
    uint8_t part;
} lamp_t;

typedef struct {
    vec_t from, to;
    rgb_t color;
    uint16_t phase_ms;
} beam_t;

/* A part turns around an axis (0 to 2 for x to z) through its center. Part 0 is
 * the model itself and does not turn. */
typedef struct {
    vec_t center;
    uint8_t axis;
    float turns_per_minute;
} part_t;

#define MESH_VERTICES 7000
#define MESH_TRIANGLES 3000
#define MESH_LAMPS 48
#define MESH_BEAMS 6
#define MESH_PARTS 9

typedef struct {
    int vertex_count, triangle_count, lamp_count, beam_count, part_count;
    bool sways; /* shows its front and does not turn around */
    vec_t vertices[MESH_VERTICES];
    uint8_t vertex_part[MESH_VERTICES];
    triangle_t triangles[MESH_TRIANGLES];
    lamp_t lamps[MESH_LAMPS];
    beam_t beams[MESH_BEAMS];
    part_t parts[MESH_PARTS];
} mesh_t;

void model_build(mesh_t *mesh, model_t model);
void model_build_material(mesh_t *mesh, shape_t shape, rgb_t color);
