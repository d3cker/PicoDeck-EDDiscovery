#include "globe.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "fx.h"
#include "fx_memory.h"

#define PI_F 3.14159265f
#define MAP_WIDTH 512
#define MAP_HEIGHT 256
#define COLORS 64
#define LIGHTS 64
#define MAX_DIAMETER (2 * GLOBE_MAX_RADIUS + 1)
#define MAX_SPRINKLES 60000
#define MAX_CRATERS 46

/* One pixel of the rings or the haze outside of the disc. */
typedef struct {
    int16_t dx, dy;
    uint16_t color;
    uint8_t amount;
    uint8_t front;
} sprinkle_t;

struct globe {
    int radius;
    uint16_t haze_color;
    uint8_t *surface;  /* palette index, MAP_WIDTH x MAP_HEIGHT */
    /* Per pixel of the disc: longitude 9 bits, latitude 8, light 6, haze 5. */
    uint32_t *disc;
    int16_t half[MAX_DIAMETER]; /* half width of each row, -1 if empty */
    uint16_t (*shades)[COLORS]; /* [light][color] */
    sprinkle_t *sprinkles;
    int sprinkle_count;
    int layer_start[4]; /* haze and rings, each sorted by row */
    int layer_count;
};

typedef struct {
    uint8_t index, red, green, blue, glow; /* glow in percent */
} stop_t;

#define MAX_STOPS 9
/* A stop at 63 ends each list. */
static const stop_t PALETTES[GLOBE_KIND_COUNT][MAX_STOPS] = {
    [GLOBE_ROCKY] = {{0, 46, 40, 38}, {20, 108, 94, 82}, {42, 162, 144, 126},
                     {63, 212, 198, 180}},
    [GLOBE_METAL] = {{0, 56, 32, 24}, {22, 128, 74, 46}, {42, 180, 120, 78},
                     {63, 226, 182, 138}},
    [GLOBE_METAL_RICH] = {{0, 38, 36, 44}, {24, 100, 94, 98},
                          {44, 160, 146, 130}, {63, 236, 218, 182}},
    [GLOBE_ICY] = {{0, 70, 100, 138}, {20, 130, 166, 200}, {42, 196, 220, 238},
                   {63, 250, 253, 255}},
    [GLOBE_ROCKY_ICE] = {{0, 70, 68, 74}, {24, 126, 126, 134},
                         {44, 180, 192, 204}, {63, 240, 246, 252}},
    [GLOBE_EARTH] = {{0, 6, 24, 78}, {16, 16, 70, 150}, {21, 40, 128, 186},
                     {22, 200, 186, 128}, {26, 78, 138, 54}, {38, 38, 92, 36},
                     {48, 134, 112, 78}, {52, 214, 224, 232},
                     {63, 255, 255, 255}},
    [GLOBE_WATER] = {{0, 4, 20, 80}, {24, 10, 60, 156}, {42, 30, 112, 194},
                     {49, 96, 172, 216}, {52, 206, 222, 236},
                     {63, 255, 255, 255}},
    [GLOBE_AMMONIA] = {{0, 70, 40, 18}, {22, 150, 92, 38}, {40, 202, 150, 78},
                       {52, 234, 206, 150}, {63, 252, 242, 214}},
    [GLOBE_GAS_1] = {{0, 116, 78, 54}, {16, 176, 132, 94}, {32, 216, 184, 142},
                     {48, 238, 218, 186}, {63, 252, 244, 228}},
    [GLOBE_GAS_2] = {{0, 84, 106, 150}, {20, 146, 168, 202},
                     {40, 204, 216, 232}, {63, 253, 253, 255}},
    [GLOBE_GAS_3] = {{0, 12, 36, 108}, {24, 34, 88, 182}, {44, 80, 142, 218},
                     {63, 166, 206, 244}},
    [GLOBE_GAS_4] = {{0, 26, 18, 26}, {24, 72, 48, 50}, {44, 128, 82, 66},
                     {63, 190, 134, 96}},
    [GLOBE_GAS_5] = {{0, 62, 18, 18, 20}, {22, 146, 54, 34, 40},
                     {44, 226, 132, 70, 50}, {63, 255, 220, 166, 60}},
    [GLOBE_GAS_WATER_LIFE] = {{0, 24, 74, 88}, {22, 64, 140, 132},
                              {44, 150, 204, 164}, {63, 238, 248, 224}},
    [GLOBE_GAS_AMMONIA_LIFE] = {{0, 118, 54, 18}, {22, 194, 108, 38},
                                {44, 234, 172, 90}, {63, 255, 234, 186}},
    [GLOBE_GAS_HELIUM] = {{0, 112, 102, 92}, {30, 180, 168, 150},
                          {63, 246, 238, 220}},
    [GLOBE_WATER_GIANT] = {{0, 8, 54, 88}, {24, 28, 118, 152},
                           {44, 90, 182, 200}, {63, 206, 240, 244}},
    [GLOBE_STAR] = {{0, 0, 0, 0}, {63, 0, 0, 0}}, /* from the star color */
    [GLOBE_BLACK_HOLE] = {{0, 0, 0, 0}, {63, 0, 0, 0}},
};

uint16_t globe_kind_color(globe_kind_t kind) {
    static const uint16_t colors[GLOBE_KIND_COUNT] = {
        RGB565(170, 150, 130), RGB565(196, 128, 84), RGB565(200, 186, 160),
        RGB565(196, 224, 244), RGB565(180, 190, 204), RGB565(60, 150, 200),
        RGB565(30, 100, 220), RGB565(208, 156, 84), RGB565(226, 196, 154),
        RGB565(206, 218, 238), RGB565(70, 130, 226), RGB565(150, 100, 80),
        RGB565(236, 140, 80), RGB565(130, 200, 170), RGB565(236, 170, 90),
        RGB565(220, 206, 180), RGB565(70, 170, 196), RGB565(255, 220, 150),
        RGB565(90, 60, 120)};
    return kind < GLOBE_KIND_COUNT ? colors[kind] : colors[0];
}

globe_t *globe_create(void) {
    globe_t *globe = fx_allocate(sizeof(*globe), false);
    memset(globe, 0, sizeof(*globe));
    globe->surface = fx_allocate(MAP_WIDTH * MAP_HEIGHT, false);
    globe->disc = fx_allocate(MAX_DIAMETER * MAX_DIAMETER * sizeof(uint32_t),
                              false);
    globe->shades = fx_allocate(LIGHTS * COLORS * sizeof(uint16_t), true);
    globe->sprinkles = fx_allocate(MAX_SPRINKLES * sizeof(sprinkle_t), false);
    return globe;
}

/* ---- Surface ------------------------------------------------------------ */

typedef struct {
    float x, y, z;
} vector_t;

static float dot(vector_t a, vector_t b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static float clamp(float value, float low, float high) {
    return value < low ? low : value > high ? high : value;
}

static float random_float(uint32_t *seed) {
    *seed = fx_hash(*seed + 0x9e3779b9u);
    return (float)(*seed >> 8) / 16777216.0f;
}

static uint8_t s_shuffle[514];

static int16_t s_fade[256];

static void seed_noise(uint32_t seed) {
    for (int i = 0; i < 256; ++i) s_shuffle[i] = (uint8_t)i;
    for (int i = 255; i > 0; --i) {
        int other = (int)(random_float(&seed) * (float)(i + 1));
        uint8_t swap = s_shuffle[i];
        s_shuffle[i] = s_shuffle[other];
        s_shuffle[other] = swap;
    }
    memcpy(s_shuffle + 256, s_shuffle, 256);
    s_shuffle[512] = s_shuffle[0];
    s_shuffle[513] = s_shuffle[1];
    for (int i = 0; i < 256; ++i)
        s_fade[i] = (int16_t)(i * i * (768 - 2 * i) >> 16);
}

/* Smooth noise in space, 0 to 4080. On the sphere it has no seam. The
 * coordinates have 8 fractional bits and must be positive. */
static inline int noise(int x, int y, int z) {
    int fx = s_fade[x & 255], fy = s_fade[y & 255], fz = s_fade[z & 255];
    int ix = (x >> 8) & 255, iy = (y >> 8) & 255, iz = (z >> 8) & 255;
    int a = s_shuffle[ix] + iy, b = s_shuffle[ix + 1] + iy;
    const uint8_t *aa = s_shuffle + s_shuffle[a & 255] + iz;
    const uint8_t *ab = s_shuffle + s_shuffle[(a + 1) & 255] + iz;
    const uint8_t *ba = s_shuffle + s_shuffle[b & 255] + iz;
    const uint8_t *bb = s_shuffle + s_shuffle[(b + 1) & 255] + iz;
    int x00 = aa[0] * 16 + (((ba[0] - aa[0]) * fx) >> 4);
    int x10 = ab[0] * 16 + (((bb[0] - ab[0]) * fx) >> 4);
    int x01 = aa[1] * 16 + (((ba[1] - aa[1]) * fx) >> 4);
    int x11 = ab[1] * 16 + (((bb[1] - ab[1]) * fx) >> 4);
    int y0 = x00 + (((x10 - x00) * fy) >> 8);
    int y1 = x01 + (((x11 - x01) * fy) >> 8);
    return y0 + (((y1 - y0) * fz) >> 8);
}

/* Several sizes of noise on top of each other, 0 to 1. */
static float layered(vector_t p, float frequency, int octaves) {
    int x = (int)((p.x * frequency + 16.0f) * 256.0f);
    int y = (int)((p.y * frequency + 16.0f) * 256.0f);
    int z = (int)((p.z * frequency + 16.0f) * 256.0f);
    int value = 0, weight = 0;
    for (int i = 0; i < octaves; ++i) {
        value += noise(x, y, z) >> i;
        weight += 4080 >> i;
        x += x + 37;
        y += y + 91;
        z += z + 13;
    }
    return (float)value / (float)weight;
}

/* Values of layered() crowd around the middle. */
static float spread_out(float value) {
    return clamp((value - 0.5f) * 1.9f + 0.5f, 0, 1);
}

typedef struct {
    vector_t center;
    float size; /* 1 - cosine of the angular radius */
    float reach; /* largest angle that it changes */
} crater_t;

static float crater_height(const crater_t *const *craters, int count,
                           vector_t p) {
    float height = 0;
    for (int i = 0; i < count; ++i) {
        float distance = (1.0f - dot(craters[i]->center, p)) / craters[i]->size;
        if (distance > 1.5f) continue;
        if (distance < 0.72f)
            height += -0.20f + distance * 0.10f;
        else if (distance < 1.0f)
            height += (distance - 0.72f) * 1.1f - 0.10f;
        else
            height += 0.21f * (1.5f - distance) * 2.0f * 0.8f;
    }
    return height;
}

static bool is_gas(globe_kind_t kind) {
    return kind >= GLOBE_GAS_1 && kind <= GLOBE_WATER_GIANT;
}

static void paint_surface(globe_t *globe, const globe_style_t *style) {
    uint32_t random = fx_hash(style->seed + 17u);
    seed_noise(random);
    globe_kind_t kind = style->kind;

    crater_t craters[MAX_CRATERS];
    int crater_count = kind <= GLOBE_METAL_RICH ? MAX_CRATERS
                       : kind == GLOBE_ROCKY_ICE ? 28
                       : kind == GLOBE_ICY ? 14 : 0;
    if (style->haze > 14) crater_count /= 3; /* weather wears them down */
    for (int i = 0; i < crater_count; ++i) {
        float z = random_float(&random) * 2 - 1;
        float a = random_float(&random) * 2 * PI_F;
        float r = sqrtf(1 - z * z);
        craters[i].center = (vector_t){r * cosf(a), z, r * sinf(a)};
        float angle = 0.03f + 0.20f * powf(random_float(&random), 4.0f);
        craters[i].size = 1.0f - cosf(angle);
        craters[i].reach = acosf(1.0f - 1.5f * craters[i].size);
    }

    float sea = 0.50f + (random_float(&random) - 0.5f) * 0.14f;
    float cloud_cover = 0.56f - random_float(&random) * 0.08f;
    float bands = 7.0f + random_float(&random) * 8.0f;
    float phase = random_float(&random) * 10;
    float spot_lat = (random_float(&random) - 0.5f) * 0.9f;
    float spot_lon = random_float(&random) * 2 * PI_F;
    float cap = 0.80f + random_float(&random) * 0.12f;

    static float cos_lon[MAP_WIDTH], sin_lon[MAP_WIDTH];
    for (int u = 0; u < MAP_WIDTH; ++u) {
        cos_lon[u] = cosf(2 * PI_F * u / MAP_WIDTH);
        sin_lon[u] = sinf(2 * PI_F * u / MAP_WIDTH);
    }

    for (int v = 0; v < MAP_HEIGHT; ++v) {
        float lat = PI_F * (0.5f - (v + 0.5f) / MAP_HEIGHT);
        float sin_lat = sinf(lat), cos_lat = cosf(lat);
        uint8_t *row = globe->surface + v * MAP_WIDTH;
        if (v % 16 == 0) fx_pause();
        const crater_t *near[MAX_CRATERS];
        int near_count = 0;
        for (int i = 0; i < crater_count; ++i)
            if (fabsf(asinf(craters[i].center.y) - lat) < craters[i].reach)
                near[near_count++] = &craters[i];
        for (int u = 0; u < MAP_WIDTH; ++u) {
            float lon = 2 * PI_F * u / MAP_WIDTH;
            vector_t p = {cos_lat * cos_lon[u], sin_lat, cos_lat * sin_lon[u]};
            float index;
            if (is_gas(kind)) {
                float swirl = layered(p, 3.0f, 3) - 0.5f;
                vector_t stretched = {p.x * 1.6f, p.y * 9.0f, p.z * 1.6f};
                float fine = layered(stretched, 1.6f, 3) - 0.5f;
                float wave = sinf((lat + swirl * 0.16f) * bands + phase) * 0.5f +
                             sinf((lat + swirl * 0.10f) * bands * 2.3f) * 0.22f;
                index = 34 + wave * 30 + fine * 34;
                float dx = lon - spot_lon;
                if (dx > PI_F) dx -= 2 * PI_F;
                if (dx < -PI_F) dx += 2 * PI_F;
                float dy = (lat - spot_lat) * 2.2f;
                float d = sqrtf(dx * dx + dy * dy) / 0.36f;
                if (d < 1)
                    index += (sinf(d * 11 + swirl * 9) * 6 - 20) * (1 - d * d);
            } else if (kind == GLOBE_STAR) {
                float cells = layered(p, 11.0f, 3);
                float broad = layered(p, 2.4f, 2);
                index = 38 + (cells - 0.5f) * 62 + (broad - 0.5f) * 30;
                if (broad < 0.255f) index = 4 + cells * 12; /* spots */
            } else if (kind == GLOBE_BLACK_HOLE) {
                index = 0;
            } else if (kind == GLOBE_EARTH || kind == GLOBE_WATER) {
                float height = spread_out(layered(p, 1.9f, 5));
                float level = kind == GLOBE_EARTH ? sea : 0.93f;
                if (height < level) {
                    index = 21.4f * height / level;
                    if (kind == GLOBE_WATER) index *= 2.2f;
                } else {
                    index = kind == GLOBE_WATER ? 49
                            : 22 + (height - level) / (1 - level) * 29;
                }
                if (fabsf(sin_lat) + (height - 0.5f) * 0.16f > cap) index = 56;
                vector_t q = {p.x + 5, p.y * 1.7f + 3, p.z + 9};
                float cloud = layered(q, 2.7f, 4);
                if (cloud > cloud_cover)
                    index = clamp(52 + (cloud - cloud_cover) * 90, 52, 63);
            } else {
                float height = spread_out(layered(p, 2.2f, 5));
                height += crater_height(near, near_count, p);
                if (kind == GLOBE_ICY || kind == GLOBE_ROCKY_ICE) {
                    /* Long cracks */
                    float ridge = fabsf(layered(p, 1.7f, 3) - 0.5f);
                    if (ridge < 0.012f) height -= 0.28f;
                }
                if (kind == GLOBE_AMMONIA) {
                    vector_t q = {p.x * 1.4f, p.y * 4.0f, p.z * 1.4f};
                    height = height * 0.55f +
                             spread_out(layered(q, 1.7f, 4)) * 0.5f;
                }
                index = 6 + height * 52;
                if (style->lava) {
                    float crack = fabsf(layered(p, 3.1f, 4) - 0.5f);
                    index = clamp(index, 0, 54);
                    if (crack < 0.026f) index = 63 - crack * 270;
                } else if (style->haze &&
                           fabsf(sin_lat) + (height - 0.5f) * 0.2f > cap + 0.06f) {
                    index = 62;
                }
            }
            row[u] = (uint8_t)clamp(index, 0, COLORS - 1);
        }
    }
}

/* ---- Colors and light --------------------------------------------------- */

static uint16_t to_color(float red, float green, float blue) {
    return RGB565((int)clamp(red, 0, 255), (int)clamp(green, 0, 255),
                  (int)clamp(blue, 0, 255));
}

static void paint_shades(globe_t *globe, const globe_style_t *style) {
    float red[COLORS], green[COLORS], blue[COLORS], glow[COLORS];
    const stop_t *stops = PALETTES[style->kind];
    for (int i = 0, stop = 0; i < COLORS; ++i) {
        while (i > stops[stop + 1].index) ++stop;
        const stop_t *a = &stops[stop], *b = &stops[stop + 1];
        float t = (float)(i - a->index) / (float)(b->index - a->index);
        red[i] = a->red + (b->red - a->red) * t;
        green[i] = a->green + (b->green - a->green) * t;
        blue[i] = a->blue + (b->blue - a->blue) * t;
        glow[i] = (a->glow + (b->glow - a->glow) * t) / 100.0f;
    }
    /* No two planets have quite the same color. */
    uint32_t random = fx_hash(style->seed + 99u);
    float variation = is_gas(style->kind) || style->kind <= GLOBE_METAL_RICH
                          ? 0.22f : 0.08f;
    float tint_red = 1 + (random_float(&random) - 0.5f) * variation;
    float tint_blue = 1 + (random_float(&random) - 0.5f) * variation;
    for (int i = 0; i < COLORS; ++i) {
        red[i] *= tint_red;
        blue[i] *= tint_blue;
        if (style->kind == GLOBE_STAR) {
            float r = (style->color >> 11) * 255 / 31.0f;
            float g = ((style->color >> 5) & 63) * 255 / 63.0f;
            float b = (style->color & 31) * 255 / 31.0f;
            float t = i / 63.0f;
            float level = 0.62f + 0.60f * t, white = t > 0.40f ? t - 0.40f : 0;
            red[i] = r * level + (255 - r) * white * 1.3f;
            green[i] = g * level + (255 - g) * white * 1.3f;
            blue[i] = b * level + (255 - b) * white * 1.3f;
            glow[i] = 0;
        }
        if (style->lava && i >= 55) {
            float t = (i - 55) / 8.0f;
            red[i] = 255;
            green[i] = 60 + 170 * t;
            blue[i] = 10 + 80 * t;
            glow[i] = 0.75f + 0.25f * t;
        }
    }
    for (int light = 0; light < LIGHTS; ++light) {
        for (int i = 0; i < COLORS; ++i) {
            float level = light / (float)(LIGHTS - 1);
            if (level < glow[i]) level = glow[i];
            globe->shades[light][i] =
                to_color(red[i] * level, green[i] * level, blue[i] * level);
        }
    }
}

static void sprinkle(globe_t *globe, int dx, int dy, uint16_t color,
                     float amount, bool front) {
    int level = (int)(amount * 32 + 0.5f);
    if (level <= 0 || globe->sprinkle_count >= MAX_SPRINKLES) return;
    globe->sprinkles[globe->sprinkle_count++] = (sprinkle_t){
        (int16_t)dx, (int16_t)dy, color, (uint8_t)(level > 32 ? 32 : level),
        front};
}

/* Light from the upper left, a bit from the front. */
static const vector_t LIGHT = {-0.58f, 0.44f, 0.685f};

void globe_build(globe_t *globe, const globe_style_t *style) {
    int radius = style->radius < 8 ? 8
                 : style->radius > GLOBE_MAX_RADIUS ? GLOBE_MAX_RADIUS
                                                    : style->radius;
    globe->radius = radius;
    globe->haze_color = style->atmosphere;
    globe->sprinkle_count = globe->layer_count = 0;
    globe->layer_start[0] = 0;
    paint_surface(globe, style);
    paint_shades(globe, style);

    bool star = style->kind == GLOBE_STAR;
    bool rings = style->ring_outer > 1.0f;
    float pitch = rings ? 0.34f : 0.20f; /* north pole towards the viewer */
    float cos_roll = cosf(style->roll), sin_roll = sinf(style->roll);
    float cos_pitch = cosf(pitch), sin_pitch = sinf(pitch);
    float haze = style->haze / 32.0f;

    static float light_curve[257], rim_curve[257];
    for (int i = 0; i <= 256; ++i) {
        light_curve[i] = 0.035f + powf(i / 256.0f, 0.8f) * 0.965f;
        rim_curve[i] = powf(i / 256.0f, 2.2f);
    }

    int diameter = 2 * radius + 1;
    for (int row = 0; row < diameter; ++row) {
        int dy = row - radius;
        globe->half[row] = -1;
        for (int column = 0; column < diameter; ++column) {
            int dx = column - radius;
            float x = dx / (radius + 0.5f), y = -dy / (radius + 0.5f);
            float square = x * x + y * y;
            if (square > 1) continue;
            if (abs(dx) > globe->half[row]) globe->half[row] = (int16_t)abs(dx);
            float z = sqrtf(1 - square);
            float rx = x * cos_roll + y * sin_roll;
            float ry = -x * sin_roll + y * cos_roll;
            float up = ry * cos_pitch + z * sin_pitch;
            float near = -ry * sin_pitch + z * cos_pitch;
            int u = (int)((atan2f(rx, near) / (2 * PI_F) + 1) * MAP_WIDTH) &
                    (MAP_WIDTH - 1);
            int v = (int)((0.5f - asinf(clamp(up, -1, 1)) / PI_F) * MAP_HEIGHT);
            v = v < 0 ? 0 : v >= MAP_HEIGHT ? MAP_HEIGHT - 1 : v;
            float light;
            if (star) {
                light = 0.72f + 0.28f * z;
            } else {
                light = x * LIGHT.x + y * LIGHT.y + z * LIGHT.z;
                light = light_curve[light < 0 ? 0 : (int)(light * 256)];
            }
            /* Soft edge, and dither against visible steps. */
            float edge = (1 - sqrtf(square)) * radius;
            if (edge < 1 && !star) light *= 0.45f + 0.55f * edge;
            float dither = (((dx ^ dy) & 1) * 2 + (dy & 1)) / 4.0f;
            int level = (int)(light * (LIGHTS - 1.01f) + dither);
            float rim = rim_curve[(int)((1 - z) * 256)] * haze * (star ? 0 : light) * 1.25f +
                        haze * 0.22f * light;
            int rim_level = (int)(rim * 31 + dither);
            if (rim_level > 31) rim_level = 31;
            globe->disc[row * diameter + column] =
                (uint32_t)u | (uint32_t)v << 9 | (uint32_t)level << 17 |
                (uint32_t)rim_level << 23;
        }
    }

    /* Haze outside of the disc */
    if (haze > 0 && !star) {
        int reach = 5 + radius / 9;
        for (int dy = -radius - reach; dy <= radius + reach; ++dy) {
            for (int dx = -radius - reach; dx <= radius + reach; ++dx) {
                float distance = sqrtf((float)(dx * dx + dy * dy));
                float out = (distance - radius) / reach;
                if (out <= 0 || out >= 1) continue;
                float side = (dx * LIGHT.x - dy * LIGHT.y) / distance;
                float light = clamp(0.30f + side * 0.85f, 0, 1);
                sprinkle(globe, dx, dy, style->atmosphere,
                         (1 - out) * (1 - out) * light * (0.35f + haze * 0.5f),
                         true);
            }
        }
        globe->layer_start[++globe->layer_count] = globe->sprinkle_count;
    }

    if (style->kind == GLOBE_BLACK_HOLE) {
        /* Light bent around the hole */
        for (int dy = -radius - 6; dy <= radius + 6; ++dy) {
            for (int dx = -radius - 6; dx <= radius + 6; ++dx) {
                float out = sqrtf((float)(dx * dx + dy * dy)) - radius;
                if (out <= 0 || out >= 6) continue;
                sprinkle(globe, dx, dy, RGB565(255, 214, 150),
                         1.0f - fabsf(out - 1.5f) / 4.5f, true);
            }
        }
        globe->layer_start[++globe->layer_count] = globe->sprinkle_count;
    }

    if (rings) {
        static const uint8_t tints[3][3] = {
            {190, 160, 128}, {206, 222, 238}, {176, 166, 160}};
        const uint8_t *tint = tints[style->ring_kind % 3];
        bool hot = style->kind == GLOBE_BLACK_HOLE;
        uint8_t profile[128];
        uint32_t random = fx_hash(style->seed + 5u);
        float level = 0.7f;
        for (int i = 0; i < 128; ++i) {
            level += (random_float(&random) - 0.5f) * 0.5f;
            level = clamp(level, 0.12f, 1);
            if (random_float(&random) < 0.05f) level = 0.05f; /* gaps */
            profile[i] = (uint8_t)(level * 255);
        }
        float lx = LIGHT.x * cos_roll + LIGHT.y * sin_roll;
        float ly = -LIGHT.x * sin_roll + LIGHT.y * cos_roll;
        vector_t light = {lx, ly, LIGHT.z};
        int reach = (int)(style->ring_outer * radius) + 1;
        for (int dy = -reach; dy <= reach; ++dy) {
            for (int dx = -reach; dx <= reach; ++dx) {
                float x = dx / (float)radius, y = -dy / (float)radius;
                float rx = x * cos_roll + y * sin_roll;
                float ry = -x * sin_roll + y * cos_roll;
                float q = -ry / sin_pitch;
                float distance = sqrtf(rx * rx + q * q);
                if (distance < style->ring_inner ||
                    distance > style->ring_outer) continue;
                bool front = q > 0;
                if (!front && x * x + y * y < 1) continue;
                float t = (distance - style->ring_inner) /
                          (style->ring_outer - style->ring_inner);
                float alpha = profile[(int)(t * 127)] / 255.0f;
                float edge = t < 0.04f ? t / 0.04f
                             : t > 0.95f ? (1 - t) / 0.05f : 1;
                float bright = 0.95f;
                if (hot) {
                    /* Hottest inside; one side comes towards us. */
                    float heat = (1 - t) * (1.0f - 0.45f * rx / distance);
                    sprinkle(globe, dx, dy,
                             to_color(255, 90 + 190 * heat, 20 + 230 * heat * heat),
                             edge * (0.35f + 0.65f * alpha) * (1.1f - t * 0.6f),
                             front);
                    continue;
                }
                vector_t p = {rx, -q * sin_pitch, q * cos_pitch};
                float along = dot(p, light);
                if (along < 0 &&
                    dot(p, p) - along * along < 1) bright = 0.10f; /* shadow */
                sprinkle(globe, dx, dy,
                         to_color(tint[0] * bright, tint[1] * bright,
                                  tint[2] * bright),
                         alpha * edge * 0.92f, front);
            }
        }
        globe->layer_start[++globe->layer_count] = globe->sprinkle_count;
    }
}

static void draw_sprinkles(const globe_t *globe, int cx, int cy, bool front,
                           int limit) {
    int top = fx_top() - cy, bottom = fx_bottom() - cy;
    if (bottom > limit) bottom = limit;
    for (int layer = 0; layer < globe->layer_count; ++layer) {
        /* The rows of a layer are in order. */
        int low = globe->layer_start[layer];
        int end = globe->layer_start[layer + 1], high = end;
        while (low < high) {
            int middle = (low + high) / 2;
            if (globe->sprinkles[middle].dy < top) low = middle + 1;
            else high = middle;
        }
        for (; low < end && globe->sprinkles[low].dy < bottom; ++low) {
            const sprinkle_t *s = &globe->sprinkles[low];
            if (s->front == front)
                fx_blend(cx + s->dx, cy + s->dy, s->color, s->amount);
        }
    }
}

void globe_draw(const globe_t *globe, int cx, int cy, int spin, int reveal,
                uint16_t grid) {
    int radius = globe->radius, diameter = 2 * radius + 1;
    unsigned turn = (unsigned)spin / 2u;
    int revealed = diameter * reveal / 256;
    int limit = reveal >= 256 ? 0x7fff : revealed - radius;
    draw_sprinkles(globe, cx, cy, false, limit);
    for (int row = 0; row < diameter; ++row) {
        int y = cy - radius + row, half = globe->half[row];
        if (half < 0 || y < fx_top() || y >= fx_bottom()) continue;
        int left = -half, right = half;
        if (cx + left < 0) left = -cx;
        if (cx + right >= LCD_WIDTH) right = LCD_WIDTH - 1 - cx;
        const uint32_t *disc = globe->disc + row * diameter + radius + left;
        uint16_t *pixel = fx_pixel_address(cx + left, y);
        if (row >= revealed) {
            for (int dx = left; dx <= right; ++dx, ++disc, ++pixel) {
                unsigned u = (*disc + turn) & (MAP_WIDTH - 1);
                unsigned v = (*disc >> 9) & 255u;
                bool lines = (u & 31u) < 2u || (v & 31u) < 1u;
                *pixel = lines ? fx_mix(0, grid, 5 + ((*disc >> 17) & 63u) / 3)
                               : 0;
            }
            continue;
        }
        for (int dx = left; dx <= right; ++dx, ++disc, ++pixel) {
            uint32_t value = *disc;
            unsigned u = (value + turn) & (MAP_WIDTH - 1);
            unsigned v = (value >> 9) & 255u;
            uint16_t color = globe->shades[(value >> 17) & 63u]
                                          [globe->surface[v * MAP_WIDTH + u]];
            unsigned rim = value >> 23;
            if (rim) color = fx_mix(color, globe->haze_color, rim);
            *pixel = color;
        }
        if (row == revealed - 1 && reveal < 256)
            fx_line(cx - half - 12, y, cx + half + 12, y, grid, 32);
    }
    draw_sprinkles(globe, cx, cy, true, limit);
}
