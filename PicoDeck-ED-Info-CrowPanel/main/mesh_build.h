#pragma once

/* One builder per firmware. Info and Ship supply their own model sets. */
#include "models.h"

#include <math.h>
#include <string.h>

#include "fx.h"

#define TURN 6.2831853f

/* ---- Building blocks ---------------------------------------------------- */

static mesh_t *s_mesh;
static uint8_t s_part;
static bool s_glows;
static bool s_plain; /* no variation of the color between plates */
/* Every point is scaled, turned around y, and moved. */
static float s_scale, s_sine, s_cosine;
static vec_t s_move;
static uint32_t s_seed;

static const rgb_t HULL = {150, 156, 166};
static const rgb_t PALE = {196, 200, 206};
static const rgb_t STEEL = {104, 111, 122};
static const rgb_t DARK = {52, 56, 64};
static const rgb_t BLACK = {20, 22, 27};
static const rgb_t WINDOW = {255, 224, 150};
static const rgb_t RED = {255, 50, 40};
static const rgb_t GREEN = {60, 255, 110};
static const rgb_t WHITE = {240, 246, 255};
static const rgb_t ORANGE = {255, 140, 30};
static const rgb_t ENGINE = {90, 190, 255};
static const rgb_t SOLAR = {30, 52, 110};

static vec_t v(float x, float y, float z) { return (vec_t){x, y, z}; }
static vec_t add(vec_t a, vec_t b) { return v(a.x + b.x, a.y + b.y, a.z + b.z); }
static vec_t subtract(vec_t a, vec_t b) {
    return v(a.x - b.x, a.y - b.y, a.z - b.z);
}
static vec_t times(vec_t a, float f) { return v(a.x * f, a.y * f, a.z * f); }
static float dot(vec_t a, vec_t b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static vec_t cross(vec_t a, vec_t b) {
    return v(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static vec_t unit(vec_t a) {
    float length = sqrtf(dot(a, a));
    return length > 0 ? times(a, 1 / length) : a;
}

static void place(float scale, float angle, vec_t move) {
    s_scale = scale;
    s_sine = sinf(angle);
    s_cosine = cosf(angle);
    s_move = move;
}

static vec_t placed(vec_t p) {
    p = times(p, s_scale);
    return add(v(p.x * s_cosine + p.z * s_sine, p.y,
                 p.z * s_cosine - p.x * s_sine), s_move);
}

/* Starts a turning part; its points still have model coordinates. */
static void begin_part(vec_t center, int axis, float turns_per_minute) {
    if (s_mesh->part_count >= MESH_PARTS) return;
    s_part = (uint8_t)s_mesh->part_count;
    s_mesh->parts[s_mesh->part_count++] =
        (part_t){placed(center), (uint8_t)axis, turns_per_minute};
}

static void end_part(void) { s_part = 0; }

static rgb_t shade(rgb_t color, float f) {
    float r = color.r * f, g = color.g * f, b = color.b * f;
    return (rgb_t){(uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g),
                   (uint8_t)(b > 255 ? 255 : b)};
}

static float random_part(void) {
    return (float)(fx_hash(s_seed++) & 1023u) / 1023.0f;
}

/* A flat plate with 3 or 4 corners, seen from the side that looks away from
 * the inner point. */
static void plate(const vec_t *corners, int count, vec_t inner, rgb_t color) {
    if (s_mesh->vertex_count + count > MESH_VERTICES ||
        s_mesh->triangle_count + count - 2 > MESH_TRIANGLES) return;
    vec_t p[4], middle = v(0, 0, 0);
    for (int i = 0; i < count; ++i) {
        p[i] = placed(corners[i]);
        middle = add(middle, times(p[i], 1.0f / count));
    }
    /* From the longer pair of edges, as two corners may be the same */
    vec_t n = cross(subtract(p[1], p[0]), subtract(p[2], p[0]));
    if (count == 4) {
        vec_t other = cross(subtract(p[2], p[0]), subtract(p[3], p[0]));
        n = add(n, other);
    }
    if (dot(n, n) < 1e-14f) return;
    n = unit(n);
    bool flip = dot(n, subtract(middle, placed(inner))) < 0;
    if (flip) n = times(n, -1);
    if (!s_glows && !s_plain) color = shade(color, 0.90f + 0.20f * random_part());
    int base = s_mesh->vertex_count;
    for (int i = 0; i < count; ++i) {
        s_mesh->vertex_part[base + i] = s_part;
        s_mesh->vertices[base + i] = p[i];
    }
    s_mesh->vertex_count += count;
    for (int i = 1; i + 1 < count; ++i) {
        triangle_t *t = &s_mesh->triangles[s_mesh->triangle_count++];
        t->a = (uint16_t)base;
        t->b = (uint16_t)(base + (flip ? i + 1 : i));
        t->c = (uint16_t)(base + (flip ? i : i + 1));
        t->color = color;
        t->glows = s_glows;
        t->part = s_part;
        t->normal = n;
    }
}

static void quad(vec_t a, vec_t b, vec_t c, vec_t d, vec_t inner, rgb_t color) {
    const vec_t corners[4] = {a, b, c, d};
    plate(corners, 4, inner, color);
}

/* Both sides, for thin things */
static void sheet(vec_t a, vec_t b, vec_t c, vec_t d, rgb_t color) {
    vec_t n = unit(cross(subtract(b, a), subtract(c, a)));
    quad(a, b, c, d, subtract(a, n), color);
    quad(a, b, c, d, add(a, n), color);
}

static void box(vec_t at, vec_t half, rgb_t color) {
    for (int axis = 0; axis < 3; ++axis) {
        for (int side = -1; side <= 1; side += 2) {
            vec_t c[4];
            for (int i = 0; i < 4; ++i) {
                float s = side, t = i == 0 || i == 3 ? -1 : 1, u = i < 2 ? -1 : 1;
                float f[3];
                f[axis] = s;
                f[(axis + 1) % 3] = t;
                f[(axis + 2) % 3] = u;
                c[i] = add(at, v(f[0] * half.x, f[1] * half.y, f[2] * half.z));
            }
            quad(c[0], c[1], c[2], c[3], at, color);
        }
    }
}

static vec_t on_axis(int axis, float along, float a, float b) {
    return axis == 0 ? v(along, a, b) : axis == 1 ? v(b, along, a) : v(a, b, along);
}

/* A tube along an axis with two radii, closed at both ends. */
static void tube(vec_t at, int axis, float from, float to, float radius_from,
                 float radius_to, int sides, rgb_t color) {
    vec_t middle = add(at, on_axis(axis, (from + to) / 2, 0, 0));
    for (int i = 0; i < sides; ++i) {
        float a = (i + 0.5f) * TURN / sides, b = (i + 1.5f) * TURN / sides;
        vec_t p = add(at, on_axis(axis, from, cosf(a) * radius_from, sinf(a) * radius_from));
        vec_t q = add(at, on_axis(axis, from, cosf(b) * radius_from, sinf(b) * radius_from));
        vec_t r = add(at, on_axis(axis, to, cosf(b) * radius_to, sinf(b) * radius_to));
        vec_t s = add(at, on_axis(axis, to, cosf(a) * radius_to, sinf(a) * radius_to));
        quad(p, q, r, s, middle, color);
        const vec_t start[3] = {p, q, add(at, on_axis(axis, from, 0, 0))};
        const vec_t end[3] = {s, r, add(at, on_axis(axis, to, 0, 0))};
        if (radius_from > 0) plate(start, 3, middle, color);
        if (radius_to > 0) plate(end, 3, middle, color);
    }
}

/* A wheel around the x axis with a rectangular rim and lit windows */
static void wheel(vec_t at, float radius, float thick, float wide, int sides,
                  int spokes, rgb_t color) {
    float in = radius - thick;
    for (int i = 0; i < sides; ++i) {
        float a = i * TURN / sides, b = (i + 1) * TURN / sides;
        vec_t o0 = v(0, cosf(a) * radius, sinf(a) * radius);
        vec_t o1 = v(0, cosf(b) * radius, sinf(b) * radius);
        vec_t i0 = times(o0, in / radius), i1 = times(o1, in / radius);
        vec_t inner = add(at, times(add(o0, i1), 0.5f));
        vec_t w = v(wide / 2, 0, 0);
        vec_t p[8] = {add(at, add(o0, w)), add(at, add(o1, w)),
                      add(at, subtract(o1, w)), add(at, subtract(o0, w)),
                      add(at, add(i0, w)), add(at, add(i1, w)),
                      add(at, subtract(i1, w)), add(at, subtract(i0, w))};
        quad(p[0], p[1], p[2], p[3], inner, color);
        quad(p[4], p[5], p[6], p[7], inner, shade(color, 0.7f));
        quad(p[0], p[1], p[5], p[4], inner, shade(color, 0.85f));
        quad(p[3], p[2], p[6], p[7], inner, shade(color, 0.85f));
        if (i % 2) continue;
        s_glows = true;
        for (int side = -1; side <= 1; side += 2) {
            float x = side * (wide / 2 + 0.004f), k = 0.40f, m = 0.60f;
            vec_t c[4] = {add(times(o0, m), times(i0, k)), add(times(o1, m), times(i1, k)),
                          add(times(o1, k), times(i1, m)), add(times(o0, k), times(i0, m))};
            for (int n = 0; n < 4; ++n) c[n] = add(at, add(c[n], v(x, 0, 0)));
            quad(c[0], c[1], c[2], c[3], at, WINDOW);
        }
        s_glows = false;
    }
    for (int i = 0; i < spokes; ++i) {
        float a = i * TURN / spokes, s = sinf(a), c = cosf(a), r = thick * 0.22f;
        vec_t out = v(0, c * in, s * in), side = v(0, -s * r, c * r), w = v(r, 0, 0);
        vec_t p[4] = {add(side, w), subtract(side, w), times(add(side, w), -1),
                      subtract(w, side)};
        for (int k = 0; k < 4; ++k)
            quad(add(at, p[k]), add(at, p[(k + 1) % 4]), add(at, add(out, p[(k + 1) % 4])),
                 add(at, add(out, p[k])), add(at, times(out, 0.5f)), STEEL);
    }
}

static void lamp(vec_t at, rgb_t color, float radius, int blink_ms) {
    if (s_mesh->lamp_count >= MESH_LAMPS) return;
    s_mesh->lamps[s_mesh->lamp_count++] = (lamp_t){
        placed(at), color, radius * s_scale, (uint16_t)blink_ms, s_part};
}

/* A nozzle that points backwards, with its fire */
static void engine(vec_t at, float radius, rgb_t fire) {
    tube(at, 0, -radius * 0.9f, radius * 1.2f, radius, radius * 0.75f, 10, DARK);
    s_glows = true;
    float x = -radius * 0.9f - 0.004f;
    for (int i = 0; i < 10; ++i) {
        float a = (i + 0.5f) * TURN / 10, b = (i + 1.5f) * TURN / 10, r = radius * 0.8f;
        const vec_t p[3] = {add(at, v(x, cosf(a) * r, sinf(a) * r)),
                            add(at, v(x, cosf(b) * r, sinf(b) * r)), add(at, v(x, 0, 0))};
        plate(p, 3, at, i % 2 ? fire : shade(fire, 0.86f));
    }
    s_glows = false;
    lamp(add(at, v(x - 0.01f, 0, 0)), fire, radius * 1.7f, 0);
}

/* A row of windows between two points, on a wall that looks along n */
static void windows(vec_t from, vec_t to, vec_t n, int count, float height) {
    vec_t step = times(subtract(to, from), 1.0f / count);
    vec_t up = times(unit(cross(n, step)), height / 2);
    s_glows = true;
    for (int i = 0; i < count; ++i) {
        if (random_part() < 0.22f) continue; /* somebody sleeps */
        vec_t a = add(add(from, times(step, i + 0.18f)), times(n, 0.004f));
        vec_t b = add(a, times(step, 0.64f));
        quad(add(a, up), add(b, up), subtract(b, up), subtract(a, up),
             subtract(a, n), shade(WINDOW, 0.65f + 0.35f * random_part()));
    }
    s_glows = false;
}

/* Hull from cross sections. Each has points from the top (z = 0) over the right
 * side to the bottom (z = 0); the left side is the mirror image. */
#define PROFILE 5
typedef struct {
    float x;
    float yz[PROFILE][2];
} section_t;

static void hull(const section_t *sections, int count, rgb_t top, rgb_t low) {
    for (int side = -1; side <= 1; side += 2) {
        for (int i = 0; i + 1 < count; ++i) {
            const section_t *a = &sections[i], *b = &sections[i + 1];
            vec_t inner = v((a->x + b->x) / 2,
                            (a->yz[0][0] + a->yz[PROFILE - 1][0] + b->yz[0][0] +
                             b->yz[PROFILE - 1][0]) / 4, 0);
            for (int k = 0; k + 1 < PROFILE; ++k)
                quad(v(a->x, a->yz[k][0], side * a->yz[k][1]),
                     v(b->x, b->yz[k][0], side * b->yz[k][1]),
                     v(b->x, b->yz[k + 1][0], side * b->yz[k + 1][1]),
                     v(a->x, a->yz[k + 1][0], side * a->yz[k + 1][1]), inner,
                     k * 2 < PROFILE - 1 ? top : low);
        }
        for (int end = 0; end < 2; ++end) {
            const section_t *s = &sections[end ? count - 1 : 0];
            const section_t *next = &sections[end ? count - 2 : 1];
            for (int k = 0; k + 1 < PROFILE; ++k) {
                const vec_t p[3] = {v(s->x, s->yz[k][0], side * s->yz[k][1]),
                                    v(s->x, s->yz[k + 1][0], side * s->yz[k + 1][1]),
                                    v(s->x, (s->yz[0][0] + s->yz[PROFILE - 1][0]) / 2, 0)};
                plate(p, 3, v(next->x, p[2].y, 0), shade(low, 0.8f));
            }
        }
    }
}

static void begin_mesh(mesh_t *mesh, uint32_t seed) {
    s_mesh = mesh;
    mesh->vertex_count = mesh->triangle_count = mesh->lamp_count = 0;
    mesh->beam_count = 0;
    mesh->part_count = 1;
    mesh->parts[0] = (part_t){{0, 0, 0}, 1, 0};
    mesh->sways = false;
    s_part = 0;
    s_glows = s_plain = false;
    s_seed = seed;
    place(1, 0, v(0, 0, 0));
}
