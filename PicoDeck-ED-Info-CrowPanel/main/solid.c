#include "solid.h"

#include <math.h>
#include <string.h>

#include "board.h"
#include "fx.h"
#include "fx_memory.h"

#define STRIP_ROWS 24
#define CAMERA 4.6f        /* distance in model units */
#define DEPTH_SCALE 170000.0f
/* Pictures for lists are painted larger, see make_picture(). */
#define LARGE_PIXELS (ICON_WIDTH * ICON_HEIGHT * 4)
_Static_assert(MATERIAL_WIDTH * MATERIAL_HEIGHT * 16 <= LARGE_PIXELS, "too large");

typedef struct {
    float x, y, depth; /* depth: larger is closer */
} point_t;

typedef struct {
    point_t p[3];
    float dx, dy; /* change of the depth per pixel */
    uint16_t color;
} flat_t;

typedef struct {
    uint16_t *pixels;
    int width, top, bottom;
} target_t;

typedef struct {
    float m[3][3];
} matrix_t;

static mesh_t *s_mesh;
static int s_model = -1;
static flat_t *s_flats;
static int s_flat_count;
/* For every strip, the triangles in it: s_rows[strip] is the first link. Without
 * this, all of them would be read from the slow PSRAM for every strip. */
#define MAX_STRIPS (LCD_HEIGHT / STRIP_ROWS)
#define MAX_LINKS (MESH_TRIANGLES * 3)
typedef struct {
    uint16_t flat, next; /* 0: the last one */
} link_t;
static link_t *s_links;
static int s_link_count;
static uint16_t s_rows[MAX_STRIPS];
static uint16_t *s_depth; /* LCD_WIDTH x STRIP_ROWS */
static struct {
    point_t at;
    float radius;
    uint16_t color;
} s_lamps[MESH_LAMPS];
static int s_lamp_count;
static struct {
    point_t from, to;
    uint16_t color;
    unsigned light;
} s_beams[MESH_BEAMS];
static int s_beam_count;
static int s_left, s_right, s_first, s_last; /* area of the model */
static uint16_t *s_icons[MODEL_COUNT];
static uint16_t *s_materials[MATERIAL_SLOTS];

void solid_init(void) {
    s_mesh = fx_allocate(sizeof(*s_mesh), false);
    s_flats = fx_allocate(MESH_TRIANGLES * sizeof(*s_flats), false);
    s_links = fx_allocate((MAX_LINKS + 1) * sizeof(*s_links), false);
    s_depth = fx_allocate(LCD_WIDTH * STRIP_ROWS * sizeof(*s_depth), true);
}

static matrix_t multiply(const matrix_t *a, const matrix_t *b) {
    matrix_t r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] +
                        a->m[i][2] * b->m[2][j];
    return r;
}

static matrix_t rotation(int axis, float angle) {
    float s = sinf(angle), c = cosf(angle);
    if (axis == 0) return (matrix_t){{{1, 0, 0}, {0, c, -s}, {0, s, c}}};
    if (axis == 1) return (matrix_t){{{c, 0, s}, {0, 1, 0}, {-s, 0, c}}};
    return (matrix_t){{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}};
}

static vec_t turn(const matrix_t *m, vec_t v) {
    return (vec_t){m->m[0][0] * v.x + m->m[0][1] * v.y + m->m[0][2] * v.z,
                   m->m[1][0] * v.x + m->m[1][1] * v.y + m->m[1][2] * v.z,
                   m->m[2][0] * v.x + m->m[2][1] * v.y + m->m[2][2] * v.z};
}

static uint16_t light_color(rgb_t color, vec_t n, bool glows) {
    float r = color.r, g = color.g, b = color.b;
    if (!glows) {
        /* A sun at the upper left, and a weak blue one from behind */
        float sun = -0.52f * n.x + 0.62f * n.y + 0.59f * n.z;
        float back = 0.80f * n.x - 0.25f * n.y + 0.10f * n.z;
        /* Half way between the sun and the eye */
        float shine = -0.29f * n.x + 0.35f * n.y + 0.89f * n.z;
        if (sun < 0) sun = 0;
        if (back < 0) back = 0;
        shine = shine > 0 ? shine * shine : 0;
        shine *= shine;
        shine *= shine;
        shine = shine * shine * 60.0f * sun;
        float light = 0.17f + 0.92f * sun;
        r = r * (light + 0.10f * back) + shine;
        g = g * (light + 0.15f * back) + shine;
        b = b * (light + 0.26f * back) + shine;
    }
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return RGB565((int)r, (int)g, (int)b);
}

static void load(model_t model) {
    if (s_model == (int)model) return;
    model_build(s_mesh, model);
    s_model = (int)model;
}

/* Turns the mesh and makes the lists of what is visible. */
static void project(float cx, float cy, float size, uint32_t time_ms) {
    static const float TURN = 6.2831853f;
    float yaw = s_mesh->sways
                    ? 1.93f + 0.40f * sinf((time_ms % 24000u) * TURN / 24000.0f)
                    : 0.7f + (time_ms % 40000u) * TURN / 40000.0f;
    matrix_t tilt = rotation(0, 0.36f), around = rotation(1, -yaw);
    matrix_t view = multiply(&tilt, &around), parts[MESH_PARTS];
    for (int i = 0; i < s_mesh->part_count; ++i) {
        const part_t *part = &s_mesh->parts[i];
        float period = part->turns_per_minute
                           ? 60000.0f / fabsf(part->turns_per_minute) : 1;
        float angle = part->turns_per_minute
                          ? fmodf((float)time_ms, period) / period * TURN : 0;
        if (part->turns_per_minute < 0) angle = -angle;
        matrix_t own = rotation(part->axis, angle);
        parts[i] = multiply(&view, &own);
    }
    vec_t centers[MESH_PARTS], moved[MESH_PARTS];
    for (int i = 0; i < s_mesh->part_count; ++i) {
        centers[i] = s_mesh->parts[i].center;
        moved[i] = turn(&view, centers[i]);
    }
#define PROJECT(result, v, part) do { \
        vec_t local = {(v).x - centers[part].x, (v).y - centers[part].y, \
                       (v).z - centers[part].z}; \
        vec_t p_ = turn(&parts[part], local); \
        float depth_ = 1.0f / (CAMERA - (p_.z + moved[part].z)); \
        (result).x = cx + (p_.x + moved[part].x) * size * CAMERA * depth_; \
        (result).y = cy - (p_.y + moved[part].y) * size * CAMERA * depth_; \
        (result).depth = depth_ * DEPTH_SCALE; \
    } while (0)

    float left = 1e9f, right = -1e9f, first = 1e9f, last = -1e9f;
    s_flat_count = 0;
    s_link_count = 0;
    memset(s_rows, 0, sizeof(s_rows));
    /* The eye as seen from each part, to skip what is turned away */
    vec_t eye[MESH_PARTS];
    for (int i = 0; i < s_mesh->part_count; ++i) {
        const matrix_t *m = &parts[i];
        vec_t e = {-moved[i].x, -moved[i].y, CAMERA - moved[i].z};
        eye[i] = (vec_t){
            m->m[0][0] * e.x + m->m[1][0] * e.y + m->m[2][0] * e.z + centers[i].x,
            m->m[0][1] * e.x + m->m[1][1] * e.y + m->m[2][1] * e.z + centers[i].y,
            m->m[0][2] * e.x + m->m[1][2] * e.y + m->m[2][2] * e.z + centers[i].z};
    }
    for (int i = 0; i < s_mesh->triangle_count; ++i) {
        const triangle_t *t = &s_mesh->triangles[i];
        flat_t *f = &s_flats[s_flat_count];
        const vec_t *corner = &s_mesh->vertices[t->a], *e = &eye[t->part];
        if (t->normal.x * (e->x - corner->x) + t->normal.y * (e->y - corner->y) +
                t->normal.z * (e->z - corner->z) <= 0) continue;
        PROJECT(f->p[0], *corner, t->part);
        PROJECT(f->p[1], s_mesh->vertices[t->b], t->part);
        PROJECT(f->p[2], s_mesh->vertices[t->c], t->part);
        float ax = f->p[1].x - f->p[0].x, ay = f->p[1].y - f->p[0].y;
        float bx = f->p[2].x - f->p[0].x, by = f->p[2].y - f->p[0].y;
        float area = ax * by - ay * bx;
        if (area > -0.02f) continue; /* turned away, or nothing to see */
        float ad = f->p[1].depth - f->p[0].depth;
        float bd = f->p[2].depth - f->p[0].depth;
        f->dx = (ad * by - bd * ay) / area;
        f->dy = (bd * ax - ad * bx) / area;
        f->color = light_color(t->color, turn(&parts[t->part], t->normal),
                               t->glows);
        float low = 1e9f, high = -1e9f;
        for (int k = 0; k < 3; ++k) {
            if (f->p[k].x < left) left = f->p[k].x;
            if (f->p[k].x > right) right = f->p[k].x;
            if (f->p[k].y < low) low = f->p[k].y;
            if (f->p[k].y > high) high = f->p[k].y;
        }
        if (low < first) first = low;
        if (high > last) last = high;
        if (high <= 0) continue;
        int strip = low > 0 ? (int)low / STRIP_ROWS : 0;
        int end = (int)high / STRIP_ROWS;
        if (end >= MAX_STRIPS) end = MAX_STRIPS - 1;
        for (; strip <= end && s_link_count < MAX_LINKS; ++strip) {
            s_links[++s_link_count] = (link_t){(uint16_t)s_flat_count, s_rows[strip]};
            s_rows[strip] = (uint16_t)s_link_count;
        }
        ++s_flat_count;
    }
    s_lamp_count = 0;
    for (int i = 0; i < s_mesh->lamp_count; ++i) {
        const lamp_t *lamp = &s_mesh->lamps[i];
        if (lamp->blink_ms &&
            (time_ms + (uint32_t)i * 170u) % lamp->blink_ms > lamp->blink_ms / 3u)
            continue;
        PROJECT(s_lamps[s_lamp_count].at, lamp->at, lamp->part);
        s_lamps[s_lamp_count].radius = lamp->radius * size;
        s_lamps[s_lamp_count].color =
            RGB565(lamp->color.r, lamp->color.g, lamp->color.b);
        ++s_lamp_count;
    }
    s_beam_count = 0;
    for (int i = 0; i < s_mesh->beam_count; ++i) {
        const beam_t *beam = &s_mesh->beams[i];
        unsigned phase = (time_ms + beam->phase_ms) % 1900u;
        if (phase > 420u) continue;
        PROJECT(s_beams[s_beam_count].from, beam->from, 0);
        PROJECT(s_beams[s_beam_count].to, beam->to, 0);
        s_beams[s_beam_count].color =
            RGB565(beam->color.r, beam->color.g, beam->color.b);
        s_beams[s_beam_count].light = 32u - phase * 20u / 420u;
        ++s_beam_count;
    }
#undef PROJECT
    /* Lamps shine a little beyond the edge. */
    s_left = (int)left - 24;
    s_right = (int)right + 25;
    s_first = (int)first - 24;
    s_last = (int)last + 25;
}

static int round_up(float f) {
    int i = (int)f;
    return i + ((float)i < f);
}

static void fill(const flat_t *f, const target_t *to) {
    /* From top to bottom */
    const point_t *a = &f->p[0], *b = &f->p[1], *c = &f->p[2], *t;
    if (b->y < a->y) t = a, a = b, b = t;
    if (c->y < b->y) t = b, b = c, c = t;
    if (b->y < a->y) t = a, a = b, b = t;
    int y = round_up(a->y - 0.5f), middle = round_up(b->y - 0.5f);
    int end = round_up(c->y - 0.5f);
    if (y < to->top) y = to->top;
    if (end > to->bottom) end = to->bottom;
    if (y >= end) return;
    /* x in 16.16 fixed point, along the long edge and one of the short ones */
    float slope = (c->x - a->x) / (c->y - a->y);
    int along = (int)((a->x + (y + 0.5f - a->y) * slope) * 65536.0f);
    int along_step = (int)(slope * 65536.0f);
    int other = 0, other_step = 0;
    bool lower = y >= middle;
#define SHORT_EDGE(from, to_) do { \
        float slope_ = ((to_)->x - (from)->x) / ((to_)->y - (from)->y); \
        other = (int)(((from)->x + (y + 0.5f - (from)->y) * slope_) * 65536.0f); \
        other_step = (int)(slope_ * 65536.0f); \
    } while (0)
    if (lower) SHORT_EDGE(b, c);
    else SHORT_EDGE(a, b);
    const int step = (int)(f->dx * 256.0f);
    const uint16_t color = f->color;
    for (; y < end; ++y, along += along_step, other += other_step) {
        if (!lower && y >= middle) {
            lower = true;
            SHORT_EDGE(b, c);
        }
        int left = along < other ? along : other;
        int right = along < other ? other : along;
        int x = (left + 0x7fff) >> 16, stop = (right + 0x7fff) >> 16;
        if (x < 0) x = 0;
        if (stop > to->width) stop = to->width;
        if (x >= stop) continue;
        /* 24.8 fixed point; the depth stays far below the limit. */
        int d = (int)((f->p[0].depth + (x + 0.5f - f->p[0].x) * f->dx +
                       (y + 0.5f - f->p[0].y) * f->dy) * 256.0f);
        int offset = (y - to->top) * to->width;
        uint16_t *near = s_depth + offset + x, *last = s_depth + offset + stop;
        uint16_t *pixel = to->pixels + offset + x;
        for (; near < last; d += step, ++near, ++pixel) {
            int value = d >> 8;
            if (value <= *near) continue;
            *near = (uint16_t)value;
            *pixel = color;
        }
    }
#undef SHORT_EDGE
}

static void shine(int i, const target_t *to) {
    float radius = s_lamps[i].radius;
    const point_t *at = &s_lamps[i].at;
    int size = (int)radius + 1, cx = (int)at->x, cy = (int)at->y;
    if (cy + size < to->top || cy - size >= to->bottom) return;
    int limit = (int)at->depth + 260; /* not hidden by its own surface */
    float square = radius * radius, part = 1 / square;
    for (int y = cy - size; y <= cy + size; ++y) {
        if (y < to->top || y >= to->bottom) continue;
        for (int x = cx - size; x <= cx + size; ++x) {
            if (x < 0 || x >= to->width) continue;
            float d = (float)((x - cx) * (x - cx) + (y - cy) * (y - cy));
            int offset = (y - to->top) * to->width + x;
            if (d >= square || s_depth[offset] > limit) continue;
            float light = 1 - d * part;
            uint16_t *pixel = to->pixels + offset;
            uint16_t color = light > 0.80f
                ? fx_mix(s_lamps[i].color, RGB565(255, 255, 255), 20)
                : s_lamps[i].color;
            *pixel = fx_mix(*pixel, color, (unsigned)(light * light * 32.0f));
        }
    }
}

static void paint(const target_t *to) {
    if (s_last < to->top || s_first >= to->bottom) return;
    int left = s_left < 0 ? 0 : s_left;
    int right = s_right > to->width ? to->width : s_right;
    if (right <= left) return;
    for (int y = 0; y < to->bottom - to->top; ++y)
        memset(s_depth + y * to->width + left, 0,
               (size_t)(right - left) * sizeof(*s_depth));
    for (int i = s_rows[to->top / STRIP_ROWS]; i; i = s_links[i].next)
        fill(&s_flats[s_links[i].flat], to);
    for (int i = 0; i < s_lamp_count; ++i) shine(i, to);
}

void solid_prepare(model_t model, int cx, int cy, int size, uint32_t time_ms) {
    load(model);
    project((float)cx, (float)cy, (float)size, time_ms);
}

void solid_draw(void) {
    const target_t strip = {fx_pixel_address(0, fx_top()), LCD_WIDTH, fx_top(),
                            fx_bottom()};
    paint(&strip);
    for (int i = 0; i < s_beam_count; ++i) {
        int x0 = (int)s_beams[i].from.x, y0 = (int)s_beams[i].from.y;
        int x1 = (int)s_beams[i].to.x, y1 = (int)s_beams[i].to.y;
        fx_line(x0, y0, x1, y1, s_beams[i].color, s_beams[i].light);
        fx_line(x0, y0 + 1, x1, y1 + 1, s_beams[i].color, s_beams[i].light / 2);
        fx_line(x0, y0 - 1, x1, y1 - 1, s_beams[i].color, s_beams[i].light / 2);
        fx_glow(x1, y1, 12, s_beams[i].color, s_beams[i].light);
    }
}

/* Paints the mesh once and makes it smaller, which gives smooth edges. */
static uint16_t *make_picture(int width, int height, int factor, float size,
                              uint32_t time_ms) {
    static uint16_t *large;
    const int wide = width * factor, high = height * factor;
    if (!large) large = fx_allocate(LARGE_PIXELS * sizeof(*large), false);
    uint16_t *picture = fx_allocate((size_t)(width * height) * sizeof(*picture), false);
    for (int i = 0; i < wide * high; ++i) large[i] = ICON_EMPTY;
    project(wide / 2.0f, high / 2.0f, wide * size, time_ms);
    for (int top = 0; top < high; top += STRIP_ROWS) {
        const target_t part = {large + top * wide, wide, top,
                               top + STRIP_ROWS < high ? top + STRIP_ROWS : high};
        paint(&part);
    }
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int r = 0, g = 0, b = 0, count = 0;
            for (int k = 0; k < factor * factor; ++k) {
                uint16_t c = large[(y * factor + k / factor) * wide + x * factor +
                                   k % factor];
                if (c == ICON_EMPTY) continue;
                r += c >> 11;
                g += c >> 5 & 63;
                b += c & 31;
                ++count;
            }
            picture[y * width + x] =
                count * 2 < factor * factor
                    ? ICON_EMPTY
                    : (uint16_t)(r / count << 11 | g / count << 5 | b / count);
        }
    }
    return picture;
}

const uint16_t *solid_icon(model_t model) { return s_icons[model]; }

void solid_make_icon(model_t model) {
    if (s_icons[model]) return;
    load(model);
    s_icons[model] = make_picture(ICON_WIDTH, ICON_HEIGHT, 2, 0.47f, 2600);
}

const uint16_t *solid_material(int slot) { return s_materials[slot]; }

void solid_make_material(int slot, shape_t shape, rgb_t color) {
    if (s_materials[slot]) return;
    model_build_material(s_mesh, shape, color);
    s_model = -1;
    s_materials[slot] = make_picture(MATERIAL_WIDTH, MATERIAL_HEIGHT, 4, 0.49f, 1500);
}
