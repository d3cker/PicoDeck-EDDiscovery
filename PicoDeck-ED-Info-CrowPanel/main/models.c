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

/* ---- Stations ----------------------------------------------------------- */

/* A twelve-cornered Coriolis: eight triangles and six squares, one of them with
 * the slot. */
static void build_station(void) {
    s_mesh->sways = true;
    begin_part(v(0, 0, 0), 0, 1.6f); /* turns around the slot */
    const float r = 0.70f;
    for (int axis = 0; axis < 3; ++axis) {
        for (int side = -1; side <= 1; side += 2) {
            bool front = axis == 0 && side == 1;
            float d = side * r;
            vec_t c[4], n = on_axis(axis, side, 0, 0);
            for (int i = 0; i < 4; ++i)
                c[i] = on_axis(axis, d, i == 0 ? r : i == 2 ? -r : 0,
                               i == 1 ? r : i == 3 ? -r : 0);
            quad(c[0], c[1], c[2], c[3], v(0, 0, 0), STEEL);
            /* Raised plates in a grid with gaps */
            int cells = front ? 5 : 4;
            for (int i = 0; i < cells; ++i) {
                for (int k = 0; k < cells; ++k) {
                    if (front && i >= 1 && i <= 3 && k >= 1 && k <= 3) continue;
                    vec_t p[4];
                    for (int m = 0; m < 4; ++m) {
                        float a = (i + (m == 1 || m == 2 ? 0.94f : 0.06f)) / cells;
                        float b = (k + (m >= 2 ? 0.94f : 0.06f)) / cells;
                        a = 0.04f + a * 0.92f, b = 0.04f + b * 0.92f;
                        p[m] = add(add(c[0], times(subtract(c[1], c[0]), a)),
                                   add(times(subtract(c[3], c[0]), b), times(n, 0.012f)));
                    }
                    bool deep = random_part() < 0.25f;
                    quad(p[0], p[1], p[2], p[3], v(0, 0, 0), deep ? DARK : HULL);
                    if (!deep && random_part() < 0.55f)
                        windows(add(times(p[0], 0.7f), times(p[2], 0.3f)),
                                add(times(p[1], 0.7f), times(p[3], 0.3f)), n, 4, 0.018f);
                }
            }
        }
    }
    for (int i = 0; i < 8; ++i) {
        float x = i & 1 ? r : -r, y = i & 2 ? r : -r, z = i & 4 ? r : -r;
        const vec_t p[3] = {v(x, y, 0), v(0, y, z), v(x, 0, z)};
        plate(p, 3, v(0, 0, 0), DARK);
        vec_t middle = times(add(add(p[0], p[1]), p[2]), 1 / 3.0f);
        vec_t n = times(unit(middle), 0.012f), q[3];
        for (int ring = 0; ring < 2; ++ring) {
            float k = ring ? 0.42f : 0.80f;
            for (int m = 0; m < 3; ++m)
                q[m] = add(add(times(p[m], k), times(middle, 1 - k)), times(n, ring + 1));
            plate(q, 3, v(0, 0, 0), ring ? STEEL : shade(SOLAR, 1.2f));
        }
    }
    /* The dock: a frame around the slot, light inside, and lamps: green is on the
     * right of a ship that comes in */
    vec_t at = v(r + 0.035f, 0, 0);
    box(add(at, v(0, 0.17f, 0)), v(0.05f, 0.075f, 0.37f), PALE);
    box(add(at, v(0, -0.17f, 0)), v(0.05f, 0.075f, 0.37f), PALE);
    box(add(at, v(0, 0, 0.32f)), v(0.05f, 0.10f, 0.05f), PALE);
    box(add(at, v(0, 0, -0.32f)), v(0.05f, 0.10f, 0.05f), PALE);
    s_glows = true;
    float x = r + 0.022f;
    for (int i = 0; i < 6; ++i) {
        float z0 = -0.27f + i * 0.09f, z1 = z0 + 0.09f;
        quad(v(x, 0.095f, z0), v(x, 0.095f, z1), v(x, 0.03f, z1), v(x, 0.03f, z0),
             v(0, 0, 0), i % 2 ? (rgb_t){70, 150, 190} : (rgb_t){50, 118, 158});
        quad(v(x, 0.03f, z0), v(x, 0.03f, z1), v(x, -0.095f, z1), v(x, -0.095f, z0),
             v(0, 0, 0), i % 2 ? (rgb_t){22, 62, 92} : (rgb_t){14, 44, 70});
    }
    s_glows = false;
    for (int i = -1; i <= 1; ++i) {
        lamp(v(r + 0.09f, i * 0.06f, 0.32f), RED, 0.05f, 0);
        lamp(v(r + 0.09f, i * 0.06f, -0.32f), GREEN, 0.05f, 0);
    }
    for (int i = -2; i <= 2; ++i) {
        lamp(v(r + 0.09f, 0.17f, i * 0.13f), WHITE, 0.03f, 0);
        lamp(v(r + 0.09f, -0.17f, i * 0.13f), WHITE, 0.03f, 0);
    }
    /* Mast at the back, warning lamps at the corners */
    tube(v(0, 0, 0), 0, -r - 0.24f, -r, 0.02f, 0.09f, 8, STEEL);
    lamp(v(-r - 0.25f, 0, 0), RED, 0.07f, 1800);
    for (int i = 0; i < 4; ++i) {
        lamp(v(0, i & 1 ? r : -r, i & 2 ? r : -r), ORANGE, 0.05f, 2400);
        lamp(v(i & 1 ? r : -r, i & 2 ? r : -r, 0), ORANGE, 0.05f, 2400);
    }
    end_part();
}

static void solar_wing(vec_t root, float side) {
    box(add(root, v(0, 0, side * 0.36f)), v(0.018f, 0.018f, 0.36f), STEEL);
    for (int i = 0; i < 3; ++i) {
        float z = side * (0.17f + i * 0.21f);
        for (int k = -1; k <= 1; k += 2) {
            vec_t a = add(root, v(k * 0.03f, 0.01f, z));
            vec_t w = v(k * 0.21f, 0, 0), l = v(0, 0, side * 0.18f);
            sheet(a, add(a, w), add(add(a, w), l), add(a, l), SOLAR);
            s_glows = true; /* grid */
            for (int m = 1; m < 3; ++m) {
                vec_t s = add(a, add(times(w, m / 3.0f), v(0, 0.004f, 0)));
                quad(s, add(s, v(0.006f, 0, 0)), add(add(s, v(0.006f, 0, 0)), l), add(s, l),
                     subtract(s, v(0, 1, 0)), (rgb_t){86, 116, 176});
            }
            s_glows = false;
        }
    }
}

static void build_installation(void) {
    tube(v(0, 0, 0), 0, -0.62f, 0.50f, 0.12f, 0.12f, 10, HULL);
    tube(v(0, 0, 0), 0, 0.50f, 0.66f, 0.12f, 0.06f, 10, STEEL);
    tube(v(0, 0, 0), 0, -0.74f, -0.62f, 0.07f, 0.17f, 10, DARK);
    begin_part(v(0.24f, 0, 0), 0, 3);
    wheel(v(0.24f, 0, 0), 0.40f, 0.10f, 0.15f, 20, 4, PALE);
    end_part();
    /* Modules around the core */
    for (int i = 0; i < 4; ++i) {
        float a = (i + 0.5f) * TURN / 4, y = cosf(a) * 0.20f, z = sinf(a) * 0.20f;
        box(v(-0.14f, y, z), v(0.13f, 0.075f, 0.075f), i % 2 ? STEEL : HULL);
        windows(v(-0.25f, y, z + 0.075f), v(-0.03f, y, z + 0.075f), v(0, 0, 1), 5, 0.02f);
        windows(v(-0.25f, y, z - 0.075f), v(-0.03f, y, z - 0.075f), v(0, 0, -1), 5, 0.02f);
    }
    solar_wing(v(-0.48f, 0, 0), 1);
    solar_wing(v(-0.48f, 0, 0), -1);
    /* Landing pad and dish */
    box(v(0.02f, -0.36f, 0), v(0.15f, 0.015f, 0.12f), DARK);
    box(v(0.02f, -0.24f, 0), v(0.02f, 0.12f, 0.02f), STEEL);
    for (int i = 0; i < 4; ++i)
        lamp(v(0.02f + (i & 1 ? 0.14f : -0.14f), -0.34f, i & 2 ? 0.11f : -0.11f),
             GREEN, 0.03f, 1500);
    box(v(-0.48f, 0.20f, 0), v(0.012f, 0.12f, 0.012f), STEEL);
    tube(v(-0.48f, 0, 0), 1, 0.32f, 0.40f, 0.03f, 0.15f, 12, PALE);
    lamp(v(-0.48f, 0.46f, 0), RED, 0.05f, 1500);
    lamp(v(0.68f, 0, 0), WHITE, 0.05f, 2100);
}

/* ---- Large ships -------------------------------------------------------- */

static void build_megaship(model_t kind) {
    static const rgb_t cargo[] = {
        {168, 98, 44}, {120, 128, 138}, {62, 100, 128}, {150, 60, 44}, {146, 132, 78}};
    /* Command section */
    static const section_t bow[] = {
        {0.60f, {{0.12f, 0}, {0.12f, 0.09f}, {0.02f, 0.15f}, {-0.10f, 0.10f}, {-0.10f, 0}}},
        {0.80f, {{0.11f, 0}, {0.11f, 0.08f}, {0.01f, 0.13f}, {-0.09f, 0.08f}, {-0.09f, 0}}},
        {0.98f, {{0.03f, 0}, {0.03f, 0.04f}, {0.00f, 0.06f}, {-0.04f, 0.04f}, {-0.04f, 0}}},
    };
    hull(bow, 3, PALE, STEEL);
    box(v(0.68f, 0.16f, 0), v(0.05f, 0.05f, 0.06f), HULL);
    windows(v(0.73f, 0.17f, -0.05f), v(0.73f, 0.17f, 0.05f), v(1, 0, 0), 4, 0.025f);
    windows(v(0.62f, 0.07f, 0.125f), v(0.78f, 0.06f, 0.11f), unit(v(0, 0.5f, 0.9f)), 7, 0.02f);
    windows(v(0.62f, 0.07f, -0.125f), v(0.78f, 0.06f, -0.11f), unit(v(0, 0.5f, -0.9f)), 7, 0.02f);
    lamp(v(0.68f, 0.23f, 0), RED, 0.05f, 1700);
    /* Spine and engines */
    box(v(-0.10f, 0, 0), v(0.72f, 0.045f, 0.045f), DARK);
    box(v(-0.80f, 0, 0), v(0.09f, 0.16f, 0.20f), STEEL);
    box(v(-0.80f, 0.17f, 0), v(0.06f, 0.03f, 0.12f), HULL);
    for (int i = 0; i < 4; ++i)
        engine(v(-0.92f, i & 1 ? 0.085f : -0.085f, i & 2 ? 0.115f : -0.115f), 0.07f, ENGINE);
    /* Turning habitat */
    begin_part(v(0.50f, 0, 0), 0, kind == MODEL_LINER ? 4 : 5);
    wheel(v(0.50f, 0, 0), kind == MODEL_LINER ? 0.36f : 0.30f, 0.07f, 0.10f, 20, 4, PALE);
    end_part();

    if (kind == MODEL_HAULER) {
        for (int i = 0; i < 6; ++i) {
            float x = 0.29f - i * 0.17f;
            box(v(x + 0.085f, 0, 0), v(0.008f, 0.21f, 0.21f), DARK);
            for (int k = 0; k < 4; ++k) {
                float y = k & 1 ? 0.105f : -0.105f, z = k & 2 ? 0.105f : -0.105f;
                rgb_t color = cargo[(int)(random_part() * 4.99f)];
                if (random_part() < 0.08f) continue; /* sold */
                box(v(x, y, z), v(0.070f, 0.088f, 0.088f), color);
                for (int m = -1; m <= 1; ++m) /* ribs */
                    box(v(x + m * 0.045f, y, z), v(0.006f, 0.094f, 0.094f), shade(color, 0.72f));
            }
        }
    } else if (kind == MODEL_TANKER) {
        for (int i = 0; i < 3; ++i) {
            float x = 0.20f - i * 0.33f;
            box(v(x + 0.165f, 0, 0), v(0.012f, 0.16f, 0.16f), DARK);
            for (int k = 0; k < 4; ++k) {
                vec_t at = v(x, k & 1 ? 0.125f : -0.125f, k & 2 ? 0.125f : -0.125f);
                tube(at, 0, -0.10f, 0.10f, 0.112f, 0.112f, 10, PALE);
                tube(at, 0, 0.10f, 0.145f, 0.112f, 0.05f, 10, HULL);
                tube(at, 0, -0.145f, -0.10f, 0.05f, 0.112f, 10, HULL);
                tube(at, 0, -0.02f, 0.02f, 0.116f, 0.116f, 10, k % 3 ? ORANGE : STEEL);
            }
        }
    } else {
        static const section_t body[] = {
            {-0.70f, {{0.13f, 0}, {0.13f, 0.08f}, {0.00f, 0.16f}, {-0.13f, 0.08f}, {-0.13f, 0}}},
            {-0.20f, {{0.17f, 0}, {0.17f, 0.10f}, {0.00f, 0.20f}, {-0.15f, 0.10f}, {-0.15f, 0}}},
            {0.32f, {{0.12f, 0}, {0.12f, 0.07f}, {0.00f, 0.13f}, {-0.11f, 0.07f}, {-0.11f, 0}}},
        };
        hull(body, 3, PALE, HULL);
        for (int side = -1; side <= 1; side += 2)
            for (int row = 0; row < 3; ++row) {
                float k = 0.24f + row * 0.26f;
                float z0 = 0.10f + 0.10f * k, y0 = 0.17f * (1 - k);
                float z1 = 0.08f + 0.08f * k, y1 = 0.13f * (1 - k);
                float z2 = 0.07f + 0.06f * k, y2 = 0.12f * (1 - k);
                vec_t n = unit(v(0, 0.55f, side * 0.84f));
                windows(v(-0.68f, y1, side * z1), v(-0.20f, y0, side * z0), n, 14, 0.018f);
                windows(v(-0.20f, y0, side * z0), v(0.30f, y2, side * z2), n, 14, 0.018f);
            }
        box(v(-0.35f, 0.21f, 0), v(0.12f, 0.05f, 0.05f), HULL);
        begin_part(v(-0.55f, 0, 0), 0, -4);
        wheel(v(-0.55f, 0, 0), 0.36f, 0.07f, 0.10f, 20, 4, PALE);
        end_part();
    }
}

/* A fleet carrier: a long deck with landing pads between a bow and a stern
 * block with towers. */
static void build_carrier(void) {
    static const section_t keel[] = {
        {-0.92f, {{-0.02f, 0}, {-0.02f, 0.20f}, {-0.10f, 0.22f}, {-0.20f, 0.12f}, {-0.20f, 0}}},
        {-0.55f, {{0.00f, 0}, {0.00f, 0.25f}, {-0.10f, 0.27f}, {-0.24f, 0.14f}, {-0.24f, 0}}},
        {0.55f, {{0.00f, 0}, {0.00f, 0.25f}, {-0.09f, 0.26f}, {-0.20f, 0.12f}, {-0.20f, 0}}},
        {0.98f, {{-0.03f, 0}, {-0.03f, 0.08f}, {-0.07f, 0.09f}, {-0.12f, 0.05f}, {-0.12f, 0}}},
    };
    hull(keel, 4, HULL, STEEL);
    /* Pads: a dark square with a bright frame */
    for (int i = 0; i < 4; ++i) {
        for (int side = -1; side <= 1; side += 2) {
            vec_t at = v(-0.36f + i * 0.235f, 0.006f, side * 0.125f);
            float w = 0.100f, d = 0.105f;
            s_glows = true;
            quad(add(at, v(-w, 0, -d)), add(at, v(w, 0, -d)), add(at, v(w, 0, d)),
                 add(at, v(-w, 0, d)), v(at.x, -1, 0), i == 1 && side > 0 ? ORANGE
                                                                       : (rgb_t){70, 160, 200});
            s_glows = false;
            w -= 0.012f, d -= 0.012f;
            quad(add(at, v(-w, 0.006f, -d)), add(at, v(w, 0.006f, -d)),
                 add(at, v(w, 0.006f, d)), add(at, v(-w, 0.006f, d)), v(at.x, -1, 0), BLACK);
            lamp(add(at, v(-w, 0.02f, side * d)), side > 0 ? GREEN : RED, 0.022f, 1600);
        }
    }
    /* A parked ship */
    box(v(-0.125f, 0.035f, 0.125f), v(0.055f, 0.018f, 0.030f), PALE);
    box(v(-0.150f, 0.035f, 0.125f), v(0.025f, 0.014f, 0.055f), HULL);
    /* Stern block with the command tower */
    box(v(-0.70f, 0.10f, 0), v(0.17f, 0.11f, 0.21f), HULL);
    box(v(-0.74f, 0.27f, 0), v(0.10f, 0.08f, 0.13f), PALE);
    box(v(-0.76f, 0.40f, 0), v(0.05f, 0.06f, 0.17f), HULL);
    windows(v(-0.71f, 0.41f, -0.16f), v(-0.71f, 0.41f, 0.16f), v(1, 0, 0), 9, 0.03f);
    windows(v(-0.64f, 0.29f, -0.12f), v(-0.64f, 0.29f, 0.12f), v(1, 0, 0), 7, 0.025f);
    windows(v(-0.53f, 0.14f, -0.19f), v(-0.53f, 0.14f, 0.19f), v(1, 0, 0), 11, 0.025f);
    box(v(-0.78f, 0.53f, 0.09f), v(0.008f, 0.08f, 0.008f), STEEL);
    box(v(-0.78f, 0.50f, -0.07f), v(0.008f, 0.05f, 0.008f), STEEL);
    lamp(v(-0.78f, 0.62f, 0.09f), RED, 0.05f, 1700);
    /* Bow block and the beams that hold it */
    box(v(0.66f, 0.06f, 0), v(0.10f, 0.07f, 0.17f), HULL);
    box(v(0.64f, 0.17f, 0), v(0.06f, 0.05f, 0.09f), PALE);
    windows(v(0.76f, 0.07f, -0.14f), v(0.76f, 0.07f, 0.14f), v(1, 0, 0), 8, 0.025f);
    for (int side = -1; side <= 1; side += 2) {
        box(v(0.02f, 0.20f, side * 0.275f), v(0.62f, 0.018f, 0.018f), STEEL);
        for (int i = 0; i < 5; ++i)
            box(v(-0.48f + i * 0.25f, 0.09f, side * 0.275f), v(0.010f, 0.11f, 0.010f), STEEL);
        windows(v(-0.86f, 0.10f, side * 0.21f), v(-0.55f, 0.10f, side * 0.21f),
                v(0, 0, side), 10, 0.022f);
        windows(v(-0.50f, -0.045f, side * 0.262f), v(0.50f, -0.045f, side * 0.257f),
                unit(v(0, 0.1f, side)), 26, 0.018f);
        engine(v(-0.97f, 0.12f, side * 0.12f), 0.075f, ENGINE);
        engine(v(-0.97f, -0.10f, side * 0.10f), 0.065f, ENGINE);
        lamp(v(0.66f, 0.03f, side * 0.18f), side > 0 ? GREEN : RED, 0.04f, 0);
    }
}

/* ---- Signals ------------------------------------------------------------ */

static void build_beacon(void) {
    begin_part(v(0, 0, 0), 1, 2);
    tube(v(0, 0, 0), 1, -0.42f, 0.34f, 0.10f, 0.13f, 8, HULL);
    tube(v(0, 0, 0), 1, 0.34f, 0.46f, 0.13f, 0.05f, 8, STEEL);
    tube(v(0, 0, 0), 1, -0.60f, -0.42f, 0.03f, 0.10f, 8, STEEL);
    box(v(0, 0.62f, 0), v(0.012f, 0.18f, 0.012f), PALE);
    box(v(0, -0.72f, 0), v(0.010f, 0.14f, 0.010f), PALE);
    for (int i = 0; i < 4; ++i) {
        float a = i * TURN / 4, s = sinf(a), c = cosf(a);
        vec_t out = v(c, 0, s), side = v(-s, 0, c);
        /* Arm with a solar panel */
        quad(add(times(out, 0.1f), v(0, 0.015f, 0)), add(times(out, 0.36f), v(0, 0.015f, 0)),
             add(times(out, 0.36f), v(0, -0.015f, 0)), add(times(out, 0.1f), v(0, -0.015f, 0)),
             times(side, -1), STEEL);
        quad(add(times(out, 0.1f), v(0, 0.015f, 0)), add(times(out, 0.36f), v(0, 0.015f, 0)),
             add(times(out, 0.36f), v(0, -0.015f, 0)), add(times(out, 0.1f), v(0, -0.015f, 0)),
             side, STEEL);
        for (int k = 0; k < 2; ++k) {
            float in = 0.34f + k * 0.24f, end = in + 0.22f;
            sheet(add(times(out, in), v(0, 0.17f, 0)), add(times(out, end), v(0, 0.17f, 0)),
                  add(times(out, end), v(0, -0.17f, 0)), add(times(out, in), v(0, -0.17f, 0)),
                  SOLAR);
            for (int m = -1; m <= 1; ++m)
                sheet(add(times(out, in), add(times(side, 0.004f), v(0, m * 0.08f + 0.004f, 0))),
                      add(times(out, end), add(times(side, 0.004f), v(0, m * 0.08f + 0.004f, 0))),
                      add(times(out, end), add(times(side, 0.004f), v(0, m * 0.08f - 0.004f, 0))),
                      add(times(out, in), add(times(side, 0.004f), v(0, m * 0.08f - 0.004f, 0))),
                      (rgb_t){110, 140, 200});
        }
        lamp(times(out, 0.82f), ORANGE, 0.05f, 1400);
        vec_t face = v(cosf(a + TURN / 8), 0, sinf(a + TURN / 8));
        windows(add(times(face, 0.118f), v(0, 0.02f, 0)), add(times(face, 0.122f), v(0, 0.22f, 0)),
                face, 3, 0.05f);
    }
    lamp(v(0, 0.82f, 0), WHITE, 0.16f, 1200);
    lamp(v(0, -0.88f, 0), RED, 0.07f, 1200);
    end_part();
}

/* A ball with bumps */
static void rock(vec_t at, float radius, rgb_t color, uint32_t seed) {
    enum { RINGS = 6, SIDES = 9 };
    vec_t p[RINGS + 1][SIDES + 1];
    for (int i = 0; i <= RINGS; ++i) {
        for (int k = 0; k < SIDES; ++k) {
            float a = i * TURN / 2 / RINGS, b = (k + (i & 1) * 0.5f) * TURN / SIDES;
            uint32_t h = fx_hash(seed + (uint32_t)(i == 0 ? 900 : i == RINGS ? 901 : i * 16 + k));
            float r = radius * (0.72f + 0.42f * (float)(h & 255u) / 255.0f);
            p[i][k] = add(at, v(cosf(a) * r, sinf(a) * cosf(b) * r * 0.8f,
                                sinf(a) * sinf(b) * r * 0.9f));
        }
        p[i][SIDES] = p[i][0];
    }
    for (int i = 0; i < RINGS; ++i)
        for (int k = 0; k < SIDES; ++k) {
            const vec_t a[3] = {p[i][k], p[i + 1][k], p[i + 1][k + 1]};
            const vec_t b[3] = {p[i][k], p[i + 1][k + 1], p[i][k + 1]};
            plate(a, 3, at, color);
            plate(b, 3, at, color);
        }
}

static void build_cobra(rgb_t trim);

static void build_asteroids(void) {
    static const struct {
        vec_t at;
        float radius, turns;
        rgb_t color;
    } rocks[] = {
        {{-0.22f, 0.00f, 0.00f}, 0.50f, 1.0f, {128, 112, 96}},
        {{0.52f, 0.30f, -0.30f}, 0.25f, -1.7f, {112, 104, 100}},
        {{0.45f, -0.38f, 0.34f}, 0.20f, 2.2f, {142, 116, 88}},
        {{-0.62f, 0.48f, 0.42f}, 0.15f, 2.6f, {118, 110, 104}},
        {{-0.70f, -0.46f, -0.36f}, 0.18f, -2.0f, {132, 108, 86}},
        {{0.10f, 0.62f, 0.20f}, 0.10f, 3.4f, {120, 112, 104}},
    };
    for (unsigned i = 0; i < sizeof(rocks) / sizeof(rocks[0]); ++i) {
        begin_part(rocks[i].at, (int)(i % 3), rocks[i].turns);
        rock(rocks[i].at, rocks[i].radius, rocks[i].color, 4000u + i * 977u);
        end_part();
    }
    /* A miner at work */
    place(0.17f, 0.5f, v(0.62f, 0.02f, 0.42f));
    build_cobra(ORANGE);
    place(1, 0, v(0, 0, 0));
    s_mesh->beams[s_mesh->beam_count++] =
        (beam_t){{0.52f, 0.02f, 0.40f}, {0.14f, 0.06f, 0.27f}, {255, 120, 40}, 0};
}

/* ---- Ships of the superpowers ------------------------------------------- */

/* Independent: flat and wide, like the ship that everybody started with */
static void build_cobra(rgb_t trim) {
    const rgb_t sand = {176, 166, 146}, brown = {112, 100, 84};
    static const section_t body[] = {
        {-0.62f, {{0.15f, 0}, {0.13f, 0.42f}, {0.00f, 0.92f}, {-0.12f, 0.42f}, {-0.13f, 0}}},
        {-0.30f, {{0.21f, 0}, {0.17f, 0.42f}, {0.00f, 0.98f}, {-0.13f, 0.40f}, {-0.14f, 0}}},
        {0.10f, {{0.17f, 0}, {0.13f, 0.36f}, {0.00f, 0.70f}, {-0.10f, 0.34f}, {-0.11f, 0}}},
        {0.66f, {{0.03f, 0}, {0.03f, 0.24f}, {0.00f, 0.30f}, {-0.04f, 0.24f}, {-0.04f, 0}}},
    };
    hull(body, 4, sand, brown);
    /* Canopy */
    static const section_t glass[] = {
        {0.02f, {{0.26f, 0}, {0.24f, 0.07f}, {0.18f, 0.12f}, {0.12f, 0.12f}, {0.12f, 0}}},
        {0.20f, {{0.21f, 0}, {0.20f, 0.06f}, {0.14f, 0.11f}, {0.09f, 0.11f}, {0.09f, 0}}},
        {0.40f, {{0.10f, 0}, {0.10f, 0.03f}, {0.09f, 0.06f}, {0.06f, 0.06f}, {0.06f, 0}}},
    };
    hull(glass, 3, (rgb_t){44, 82, 104}, DARK);
    for (int side = -1; side <= 1; side += 2) {
        /* Stripe over the wing */
        s_plain = true;
        quad(v(-0.60f, 0.105f, side * 0.56f), v(-0.32f, 0.135f, side * 0.60f),
             v(-0.32f, 0.105f, side * 0.70f), v(-0.60f, 0.075f, side * 0.66f),
             v(-0.4f, -1, 0), trim);
        s_plain = false;
        box(v(-0.60f, 0.02f, side * 0.24f), v(0.08f, 0.09f, 0.15f), STEEL);
        engine(v(-0.70f, 0.02f, side * 0.24f), 0.10f, ENGINE);
        box(v(0.30f, -0.02f, side * 0.42f), v(0.16f, 0.022f, 0.022f), DARK); /* gun */
        lamp(v(-0.30f, 0.0f, side * 0.99f), side > 0 ? GREEN : RED, 0.06f, 0);
    }
    lamp(v(-0.45f, 0.21f, 0), WHITE, 0.05f, 1500);
}

/* Federation: a gray block with a deck, like a warship */
static void build_federation(void) {
    const rgb_t gray = {140, 150, 166}, blue = {66, 80, 106};
    static const section_t body[] = {
        {-0.90f, {{0.16f, 0}, {0.16f, 0.22f}, {0.02f, 0.30f}, {-0.16f, 0.20f}, {-0.16f, 0}}},
        {-0.35f, {{0.20f, 0}, {0.20f, 0.20f}, {0.03f, 0.32f}, {-0.18f, 0.18f}, {-0.18f, 0}}},
        {0.25f, {{0.12f, 0}, {0.12f, 0.13f}, {0.01f, 0.20f}, {-0.13f, 0.12f}, {-0.13f, 0}}},
        {0.72f, {{0.05f, 0}, {0.05f, 0.09f}, {0.00f, 0.13f}, {-0.08f, 0.08f}, {-0.08f, 0}}},
        {0.98f, {{0.00f, 0}, {0.00f, 0.05f}, {-0.02f, 0.06f}, {-0.06f, 0.04f}, {-0.06f, 0}}},
    };
    hull(body, 5, gray, blue);
    /* Bridge */
    box(v(-0.42f, 0.27f, 0), v(0.16f, 0.08f, 0.10f), gray);
    box(v(-0.38f, 0.38f, 0), v(0.07f, 0.035f, 0.15f), PALE);
    windows(v(-0.31f, 0.385f, -0.14f), v(-0.31f, 0.385f, 0.14f), v(1, 0, 0), 8, 0.03f);
    windows(v(-0.26f, 0.28f, -0.09f), v(-0.26f, 0.28f, 0.09f), v(1, 0, 0), 5, 0.03f);
    box(v(-0.46f, 0.48f, 0), v(0.008f, 0.07f, 0.008f), STEEL);
    lamp(v(-0.46f, 0.56f, 0), RED, 0.05f, 1600);
    for (int side = -1; side <= 1; side += 2) {
        /* Engine blocks on short arms, with a red stripe */
        box(v(-0.60f, 0.00f, side * 0.38f), v(0.10f, 0.05f, 0.10f), STEEL);
        box(v(-0.60f, 0.00f, side * 0.52f), v(0.30f, 0.11f, 0.08f), gray);
        s_plain = true;
        box(v(-0.48f, 0.00f, side * 0.525f), v(0.035f, 0.114f, 0.082f), (rgb_t){190, 36, 36});
        s_plain = false;
        engine(v(-0.92f, 0.00f, side * 0.52f), 0.085f, ENGINE);
        engine(v(-0.92f, 0.00f, side * 0.12f), 0.085f, ENGINE);
        /* Turrets */
        box(v(0.02f, 0.19f, side * 0.07f), v(0.045f, 0.025f, 0.035f), DARK);
        box(v(0.12f, 0.20f, side * 0.07f), v(0.08f, 0.009f, 0.009f), DARK);
        windows(v(-0.30f, 0.10f, side * 0.268f), v(0.22f, 0.06f, side * 0.172f),
                unit(v(0.15f, 0.55f, side * 0.8f)), 14, 0.018f);
        lamp(v(-0.30f, 0.0f, side * 0.61f), side > 0 ? GREEN : RED, 0.045f, 0);
    }
}

/* Empire: white, smooth, with two long nacelles */
static void build_empire(void) {
    const rgb_t white = {226, 230, 238}, silver = {158, 170, 190}, gold = {208, 164, 72};
    static const section_t body[] = {
        {-0.72f, {{0.06f, 0}, {0.05f, 0.06f}, {0.00f, 0.09f}, {-0.05f, 0.06f}, {-0.06f, 0}}},
        {-0.40f, {{0.14f, 0}, {0.11f, 0.11f}, {0.00f, 0.17f}, {-0.09f, 0.10f}, {-0.10f, 0}}},
        {0.05f, {{0.15f, 0}, {0.12f, 0.10f}, {0.00f, 0.15f}, {-0.08f, 0.09f}, {-0.09f, 0}}},
        {0.55f, {{0.07f, 0}, {0.06f, 0.05f}, {0.00f, 0.08f}, {-0.05f, 0.04f}, {-0.05f, 0}}},
        {0.98f, {{0.00f, 0}, {0.00f, 0.01f}, {-0.01f, 0.015f}, {-0.02f, 0.01f}, {-0.02f, 0}}},
    };
    hull(body, 5, white, silver);
    static const section_t glass[] = {
        {-0.02f, {{0.20f, 0}, {0.18f, 0.04f}, {0.14f, 0.07f}, {0.10f, 0.07f}, {0.10f, 0}}},
        {0.16f, {{0.17f, 0}, {0.16f, 0.03f}, {0.12f, 0.06f}, {0.08f, 0.06f}, {0.08f, 0}}},
        {0.36f, {{0.10f, 0}, {0.10f, 0.02f}, {0.08f, 0.04f}, {0.06f, 0.04f}, {0.06f, 0}}},
    };
    hull(glass, 3, (rgb_t){40, 70, 120}, silver);
    for (int side = -1; side <= 1; side += 2) {
        /* Wing: swept back, thin */
        vec_t a = v(0.02f, 0.02f, side * 0.13f), b = v(-0.48f, 0.02f, side * 0.14f);
        vec_t c = v(-0.62f, -0.05f, side * 0.56f), d = v(-0.28f, -0.05f, side * 0.56f);
        vec_t t = v(0, 0.022f, 0), in = v(-0.35f, -0.01f, side * 0.35f);
        quad(add(a, t), add(b, t), add(c, t), add(d, t), in, white);
        quad(subtract(a, t), subtract(b, t), subtract(c, t), subtract(d, t), in, silver);
        quad(add(a, t), add(d, t), subtract(d, t), subtract(a, t), in, gold);
        quad(add(b, t), add(c, t), subtract(c, t), subtract(b, t), in, silver);
        /* Nacelle */
        vec_t n = v(0, -0.05f, side * 0.62f);
        tube(n, 0, -0.78f, -0.30f, 0.075f, 0.105f, 12, white);
        tube(n, 0, -0.30f, 0.12f, 0.105f, 0.075f, 12, white);
        tube(n, 0, 0.12f, 0.52f, 0.075f, 0.004f, 12, silver);
        tube(n, 0, -0.33f, -0.27f, 0.109f, 0.109f, 12, gold);
        engine(add(n, v(-0.80f, 0, 0)), 0.075f, (rgb_t){120, 170, 255});
        lamp(add(n, v(0, 0, side * 0.09f)), side > 0 ? GREEN : RED, 0.045f, 0);
        windows(v(-0.38f, 0.075f, side * 0.135f), v(0.02f, 0.075f, side * 0.120f),
                unit(v(0, 0.75f, side * 0.66f)), 9, 0.016f);
    }
    engine(v(-0.74f, 0, 0), 0.06f, (rgb_t){120, 170, 255});
    /* Fin */
    sheet(v(-0.66f, 0.05f, 0), v(-0.36f, 0.13f, 0), v(-0.58f, 0.32f, 0), v(-0.72f, 0.32f, 0),
          white);
    lamp(v(-0.68f, 0.33f, 0), WHITE, 0.045f, 1500);
}

/* Alliance: stout, with two forward arms and green marks */
static void build_alliance(void) {
    const rgb_t olive = {122, 134, 124}, deep = {66, 78, 74}, green = {48, 170, 90};
    static const section_t body[] = {
        {-0.70f, {{0.16f, 0}, {0.15f, 0.22f}, {0.00f, 0.36f}, {-0.14f, 0.22f}, {-0.15f, 0}}},
        {-0.25f, {{0.22f, 0}, {0.19f, 0.24f}, {0.00f, 0.42f}, {-0.16f, 0.24f}, {-0.17f, 0}}},
        {0.20f, {{0.18f, 0}, {0.14f, 0.16f}, {0.00f, 0.26f}, {-0.13f, 0.16f}, {-0.14f, 0}}},
        {0.62f, {{0.05f, 0}, {0.04f, 0.08f}, {-0.01f, 0.12f}, {-0.07f, 0.08f}, {-0.07f, 0}}},
    };
    hull(body, 4, olive, deep);
    static const section_t glass[] = {
        {0.04f, {{0.27f, 0}, {0.25f, 0.07f}, {0.20f, 0.11f}, {0.14f, 0.11f}, {0.14f, 0}}},
        {0.24f, {{0.21f, 0}, {0.20f, 0.06f}, {0.15f, 0.09f}, {0.10f, 0.09f}, {0.10f, 0}}},
        {0.44f, {{0.11f, 0}, {0.11f, 0.03f}, {0.09f, 0.05f}, {0.06f, 0.05f}, {0.06f, 0}}},
    };
    hull(glass, 3, (rgb_t){70, 110, 90}, DARK);
    for (int side = -1; side <= 1; side += 2) {
        box(v(-0.05f, -0.02f, side * 0.52f), v(0.50f, 0.08f, 0.10f), olive);
        box(v(0.52f, -0.02f, side * 0.52f), v(0.09f, 0.05f, 0.065f), deep);
        box(v(0.68f, -0.02f, side * 0.52f), v(0.09f, 0.016f, 0.016f), DARK); /* gun */
        box(v(-0.10f, 0.00f, side * 0.40f), v(0.20f, 0.05f, 0.06f), STEEL);
        s_plain = true;
        box(v(0.26f, -0.02f, side * 0.52f), v(0.045f, 0.084f, 0.104f), green);
        box(v(-0.38f, -0.02f, side * 0.52f), v(0.020f, 0.084f, 0.104f), green);
        s_plain = false;
        engine(v(-0.58f, -0.02f, side * 0.52f), 0.085f, (rgb_t){130, 255, 190});
        engine(v(-0.74f, 0.00f, side * 0.14f), 0.095f, (rgb_t){130, 255, 190});
        sheet(v(-0.62f, 0.13f, side * 0.20f), v(-0.30f, 0.18f, side * 0.22f),
              v(-0.50f, 0.38f, side * 0.34f), v(-0.66f, 0.36f, side * 0.33f), olive);
        lamp(v(-0.05f, 0.0f, side * 0.63f), side > 0 ? GREEN : RED, 0.05f, 0);
    }
    lamp(v(-0.30f, 0.24f, 0), WHITE, 0.045f, 1500);
}

static void build_battle(void) {
    place(0.40f, 0.25f, v(-0.60f, 0.24f, 0.10f));
    build_federation();
    place(0.36f, TURN / 2 + 0.25f, v(0.62f, -0.18f, -0.05f));
    build_cobra(ORANGE);
    place(0.24f, TURN / 2 - 0.35f, v(0.42f, 0.42f, -0.42f));
    build_cobra(ORANGE);
    place(1, 0, v(0, 0, 0));
    static const beam_t beams[] = {
        {{-0.24f, 0.22f, 0.02f}, {0.42f, -0.14f, 0.00f}, {255, 70, 50}, 0},
        {{-0.24f, 0.24f, 0.00f}, {0.32f, 0.40f, -0.36f}, {255, 70, 50}, 900},
        {{0.42f, -0.15f, 0.12f}, {-0.42f, 0.20f, 0.16f}, {90, 220, 255}, 500},
        {{0.30f, 0.41f, -0.34f}, {-0.52f, 0.32f, 0.02f}, {90, 220, 255}, 1400},
    };
    for (unsigned i = 0; i < sizeof(beams) / sizeof(beams[0]); ++i)
        s_mesh->beams[s_mesh->beam_count++] = beams[i];
}

/* ---- Materials ---------------------------------------------------------- */

/* A six-sided crystal with a point */
static void crystal(vec_t root, vec_t direction, float length, float radius, rgb_t color) {
    vec_t d = unit(direction);
    vec_t a = unit(cross(d, v(0.3f, 0.2f, 1))), b = cross(d, a);
    vec_t tip = add(root, times(d, length)), inner = add(root, times(d, length * 0.4f));
    for (int i = 0; i < 6; ++i) {
        float p = i * TURN / 6, q = (i + 1) * TURN / 6;
        vec_t e = add(times(a, cosf(p) * radius), times(b, sinf(p) * radius));
        vec_t f = add(times(a, cosf(q) * radius), times(b, sinf(q) * radius));
        vec_t up = add(root, times(d, length * 0.70f));
        quad(add(root, e), add(root, f), add(up, f), add(up, e), inner, color);
        const vec_t top[3] = {add(up, e), add(up, f), tip};
        plate(top, 3, inner, shade(color, 1.12f));
    }
}

static void ball(vec_t at, float radius, float flat, rgb_t color) {
    enum { RINGS = 8, SIDES = 12 };
    for (int i = 0; i < RINGS; ++i)
        for (int k = 0; k < SIDES; ++k) {
            vec_t c[4];
            for (int m = 0; m < 4; ++m) {
                float a = (i + (m == 1 || m == 2)) * TURN / 2 / RINGS;
                float b = (k + (m >= 2)) * TURN / SIDES;
                c[m] = add(at, v(sinf(a) * cosf(b) * radius, cosf(a) * radius * flat,
                                 sinf(a) * sinf(b) * radius));
            }
            quad(c[0], c[1], c[2], c[3], at, color);
        }
}

/* Cut like a jewel. It shines by itself, so that every facet has its own light
 * from all sides. */
static void gem(rgb_t color) {
    enum { SIDES = 8 };
    static const float lights[] = {1.05f, 0.62f, 0.86f, 0.50f, 1.20f, 0.70f, 0.95f, 0.56f};
    s_glows = true;
    for (int i = 0; i < SIDES; ++i) {
        float a = i * TURN / SIDES, b = (i + 1) * TURN / SIDES;
        vec_t t0 = v(cosf(a) * 0.50f, 0.62f, sinf(a) * 0.50f);
        vec_t t1 = v(cosf(b) * 0.50f, 0.62f, sinf(b) * 0.50f);
        vec_t g0 = v(cosf(a) * 0.92f, 0.22f, sinf(a) * 0.92f);
        vec_t g1 = v(cosf(b) * 0.92f, 0.22f, sinf(b) * 0.92f);
        const vec_t top[3] = {t0, t1, v(0, 0.62f, 0)}, low[3] = {g0, g1, v(0, -0.98f, 0)};
        rgb_t bright = {(uint8_t)((color.r + 255) / 2), (uint8_t)((color.g + 255) / 2),
                        (uint8_t)((color.b + 255) / 2)};
        plate(top, 3, v(0, 0, 0), bright);
        quad(t0, t1, g1, g0, v(0, 0, 0), shade(color, lights[i] * 1.15f));
        plate(low, 3, v(0, 0, 0), shade(color, lights[(i + 3) % SIDES] * 0.85f));
    }
    s_glows = false;
}

/* ------------------------------------------------------------------------- */

static void begin_mesh(mesh_t *mesh, uint32_t seed);

void model_build_material(mesh_t *mesh, shape_t shape, rgb_t color) {
    begin_mesh(mesh, color.r * 7u + color.g * 131u + color.b);
    switch (shape) {
    case SHAPE_CRYSTALS:
        crystal(v(0, -0.75f, 0), v(0.05f, 1, 0.1f), 1.70f, 0.30f, color);
        crystal(v(0.12f, -0.75f, 0.1f), v(0.75f, 1, 0.3f), 1.15f, 0.23f, color);
        crystal(v(-0.12f, -0.75f, 0.1f), v(-0.70f, 1, 0.4f), 1.25f, 0.24f, color);
        crystal(v(0, -0.75f, 0.2f), v(0.15f, 0.7f, 1), 0.85f, 0.20f, color);
        break;
    case SHAPE_CUBES:
        color = shade(color, 1.15f);
        place(1, 0.0f, v(-0.18f, -0.18f, 0.25f));
        box(v(0, 0, 0), v(0.52f, 0.52f, 0.52f), color);
        place(1, 0.5f, v(0.42f, -0.40f, -0.58f));
        box(v(0, 0, 0), v(0.32f, 0.32f, 0.32f), color);
        place(1, 0.3f, v(-0.26f, 0.58f, 0.36f));
        box(v(0, 0, 0), v(0.26f, 0.26f, 0.26f), color);
        break;
    case SHAPE_GEM: gem(color); break;
    case SHAPE_DROPS:
        s_plain = true;
        ball(v(-0.22f, -0.20f, 0), 0.60f, 0.80f, color);
        ball(v(0.60f, -0.40f, 0.25f), 0.32f, 0.85f, color);
        ball(v(0.22f, 0.55f, -0.10f), 0.20f, 1.0f, color);
        break;
    default:
        /* Side by side as seen in the small picture */
        rock(v(-0.16f, 0.02f, 0.22f), 0.74f, color, color.r * 31u + color.b);
        rock(v(0.42f, -0.36f, -0.58f), 0.36f, shade(color, 1.1f), color.g * 17u + 5u);
        break;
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

void model_build(mesh_t *mesh, model_t model) {
    begin_mesh(mesh, 1000u * (uint32_t)model + 7u);
    switch (model) {
    case MODEL_STATION: build_station(); break;
    case MODEL_INSTALLATION: build_installation(); break;
    case MODEL_HAULER: case MODEL_TANKER: case MODEL_LINER: build_megaship(model); break;
    case MODEL_CARRIER: build_carrier(); break;
    case MODEL_BEACON: build_beacon(); break;
    case MODEL_ASTEROIDS: build_asteroids(); break;
    case MODEL_BATTLE: build_battle(); break;
    case MODEL_FEDERATION: build_federation(); break;
    case MODEL_EMPIRE: build_empire(); break;
    case MODEL_ALLIANCE: build_alliance(); break;
    default: build_cobra(ORANGE); break;
    }
}
