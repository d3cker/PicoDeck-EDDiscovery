#include "fx.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "fx_memory.h"

#define PI_F 3.14159265f
#define HALF_WIDTH (LCD_WIDTH / 2)
#define HALF_HEIGHT (LCD_HEIGHT / 2)
#define NOISE_WIDTH 256
#define NOISE_HEIGHT 128
#define STAR_COUNT 260
#define STREAK_COUNT 110

static uint16_t *s_strip;
static int s_top, s_bottom;
/* For every 2x2 block of the screen: angle and distance from the center, and
 * angle and depth in the tunnel. Rounded with dither, to hide the steps. */
static uint16_t *s_polar;
static uint16_t *s_tunnel;
/* Seamless in both directions. */
static uint8_t *s_noise;
static int16_t s_sine[1024];

typedef struct {
    int16_t x, y;
    uint8_t layer, light;
} star_t;
static star_t s_stars[STAR_COUNT];

uint32_t fx_hash(uint32_t value) {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

int fx_sin(int angle) { return s_sine[angle & 1023]; }
int fx_cos(int angle) { return s_sine[(angle + 256) & 1023]; }

static float lattice(int x, int y, int period, uint32_t seed) {
    x %= 2 * period;
    y %= period;
    return (float)(fx_hash(seed + (uint32_t)(y * 512 + x)) & 0xffffu) /
           65535.0f;
}

static float tile_noise(float x, float y, int period, uint32_t seed) {
    int ix = (int)x, iy = (int)y;
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float top = lattice(ix, iy, period, seed) * (1 - fx) +
                lattice(ix + 1, iy, period, seed) * fx;
    float bottom = lattice(ix, iy + 1, period, seed) * (1 - fx) +
                   lattice(ix + 1, iy + 1, period, seed) * fx;
    return top * (1 - fy) + bottom * fy;
}

void fx_init_stars(void) {
    for (int i = 0; i < 1024; ++i)
        s_sine[i] = (int16_t)lroundf(sinf(i * PI_F / 512.0f) * 1024.0f);

    for (int i = 0; i < STAR_COUNT; ++i) {
        uint32_t random = fx_hash(4242u + (uint32_t)i);
        s_stars[i].x = (int16_t)(random % LCD_WIDTH);
        s_stars[i].y = (int16_t)((random >> 12) % LCD_HEIGHT);
        s_stars[i].layer = (uint8_t)(i % 7 == 0 ? 2 : i % 3 == 0 ? 1 : 0);
        s_stars[i].light = (uint8_t)(8 + (random >> 27) % 16);
    }
}

void fx_init(void) {
    fx_init_stars();
    static const uint8_t bayer[4][4] = {
        {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    s_polar = fx_allocate(HALF_WIDTH * HALF_HEIGHT * sizeof(*s_polar), false);
    s_tunnel = fx_allocate(HALF_WIDTH * HALF_HEIGHT * sizeof(*s_tunnel), false);
    for (int y = 0; y < HALF_HEIGHT; ++y) {
        for (int x = 0; x < HALF_WIDTH; ++x) {
            float dx = x + 0.5f - HALF_WIDTH / 2;
            float dy = y + 0.5f - HALF_HEIGHT / 2;
            float dither = (bayer[y & 3][x & 3] + 0.5f) / 16.0f;
            int angle = (int)((atan2f(dy, dx) / (2 * PI_F) + 1.0f) * 256.0f +
                              dither);
            float distance = sqrtf(dx * dx + dy * dy);
            int radius = (int)distance;
            int depth = (int)(2600.0f / (distance + 9.0f) + dither);
            s_tunnel[y * HALF_WIDTH + x] =
                (uint16_t)((angle & 255) << 8 | (depth > 255 ? 255 : depth));
            s_polar[y * HALF_WIDTH + x] =
                (uint16_t)((angle & 255) << 8 | (radius > 255 ? 255 : radius));
        }
    }

    s_noise = fx_allocate(NOISE_WIDTH * NOISE_HEIGHT, true);
    for (int y = 0; y < NOISE_HEIGHT; ++y) {
        for (int x = 0; x < NOISE_WIDTH; ++x) {
            float value = 0, weight = 0.55f;
            for (int octave = 0, period = 8; octave < 4; ++octave, period *= 2) {
                value += weight * tile_noise(x * period / (float)NOISE_HEIGHT,
                                             y * period / (float)NOISE_HEIGHT,
                                             period, 77u + octave * 1000003u);
                weight *= 0.5f;
            }
            value = (value - 0.2f) * 1.55f;
            s_noise[y * NOISE_WIDTH + x] =
                (uint8_t)(value < 0 ? 0 : value > 1 ? 255 : value * 255);
        }
    }

}

void fx_begin(uint16_t *strip, int top, int bottom) {
    s_strip = strip;
    s_top = top;
    s_bottom = bottom;
}

int fx_top(void) { return s_top; }
int fx_bottom(void) { return s_bottom; }

uint16_t *fx_pixel_address(int x, int y) {
    return s_strip + (y - s_top) * LCD_WIDTH + x;
}

/* Spreads the channels so that all three are multiplied at once. */
static inline uint32_t spread(uint16_t color) {
    return (color | (uint32_t)color << 16) & 0x07e0f81fu;
}

static inline uint16_t pack(uint32_t value) {
    value &= 0x07e0f81fu;
    return (uint16_t)(value | value >> 16);
}

uint16_t fx_mix(uint16_t from, uint16_t to, unsigned amount) {
    return pack((spread(from) * (32u - amount) + spread(to) * amount) >> 5);
}

static inline uint16_t scale(uint16_t color, unsigned amount) {
    return pack((spread(color) * amount) >> 5);
}

uint16_t fx_add(uint16_t a, uint16_t b) {
    unsigned red = (a >> 11) + (b >> 11);
    unsigned green = ((a >> 5) & 63u) + ((b >> 5) & 63u);
    unsigned blue = (a & 31u) + (b & 31u);
    return (uint16_t)((red > 31 ? 31 : red) << 11 |
                      (green > 63 ? 63 : green) << 5 |
                      (blue > 31 ? 31 : blue));
}

void fx_blend(int x, int y, uint16_t color, unsigned amount) {
    if (x < 0 || y < s_top || x >= LCD_WIDTH || y >= s_bottom) return;
    uint16_t *pixel = fx_pixel_address(x, y);
    *pixel = fx_mix(*pixel, color, amount);
}

void fx_shade(int x, int y, int width, int height, unsigned amount) {
    if (x < 0) width += x, x = 0;
    if (y < s_top) height += y - s_top, y = s_top;
    if (x + width > LCD_WIDTH) width = LCD_WIDTH - x;
    if (y + height > s_bottom) height = s_bottom - y;
    for (int row = 0; row < height; ++row) {
        uint16_t *pixel = fx_pixel_address(x, y + row);
        for (int i = 0; i < width; ++i, ++pixel)
            if (*pixel) *pixel = scale(*pixel, 32u - amount);
    }
}

void fx_line(int x0, int y0, int x1, int y1, uint16_t color, unsigned amount) {
    int dx = abs(x1 - x0), dy = abs(y1 - y0);
    int steps = dx > dy ? dx : dy;
    if (!steps) {
        fx_blend(x0, y0, color, amount);
        return;
    }
    if (steps > 2000) return;
    if ((y0 < s_top && y1 < s_top) || (y0 >= s_bottom && y1 >= s_bottom))
        return;
    int fx = x0 * 65536 + 32768, fy = y0 * 65536 + 32768;
    int sx = (x1 - x0) * 65536 / steps, sy = (y1 - y0) * 65536 / steps;
    for (int i = 0; i <= steps; ++i, fx += sx, fy += sy)
        fx_blend(fx >> 16, fy >> 16, color, amount);
}

/* Angle of the given height on an ellipse, -256 to 256. */
static int height_angle(int y, int ry) {
    if (y <= -ry) return -256;
    if (y >= ry) return 256;
    return (int)lroundf(asinf((float)y / (float)ry) * (512.0f / PI_F));
}

void fx_ellipse(int cx, int cy, int rx, int ry, uint16_t color,
                unsigned amount, int gap) {
    if (cy - ry >= s_bottom || cy + ry < s_top || rx < 1) return;
    /* Only the two arcs inside of the strip */
    int low = -256, high = 256;
    if (ry > 0) {
        low = height_angle(s_top - 1 - cy, ry) - 1;
        high = height_angle(s_bottom - cy, ry) + 1;
        if (low < -256) low = -256;
        if (high > 256) high = 256;
    }
    int fine = (rx > ry ? rx : ry) > 160 ? 3 : 1; /* steps between angles */
    int last_x = 0x7fff, last_y = 0;
    for (int side = 0; side < 2; ++side) {
        for (int i = low * fine; i < high * fine; ++i) {
            int angle = i >= 0 ? i / fine : -((-i + fine - 1) / fine);
            int part = i - angle * fine;
            int cosine = (fx_cos(angle) * (fine - part) +
                          fx_cos(angle + 1) * part) / fine;
            int sine = (fx_sin(angle) * (fine - part) +
                        fx_sin(angle + 1) * part) / fine;
            int x = cx + (side ? -rx : rx) * cosine / 1024;
            int y = cy + ry * sine / 1024;
            if (x == last_x && y == last_y) continue;
            last_x = x;
            last_y = y;
            if (gap > 1 && ((angle + 256) / 4) % gap) continue;
            fx_blend(x, y, color, amount);
        }
    }
}

void fx_starfield(uint32_t time_ms, int bottom) {
    static const uint16_t tint[4] = {
        RGB565(255, 255, 255), RGB565(180, 205, 255), RGB565(255, 225, 180),
        RGB565(210, 225, 255)};
    for (int i = 0; i < STAR_COUNT; ++i) {
        const star_t *star = &s_stars[i];
        int speed = star->layer == 2 ? 160 : star->layer ? 320 : 700;
        if (star->y >= bottom || star->y >= s_bottom || star->y + 1 < s_top)
            continue;
        int x = (star->x + (int)(time_ms / (unsigned)speed)) % LCD_WIDTH;
        int twinkle = fx_sin((int)(time_ms / 3u) + i * 97) / 256;
        int light = star->light + twinkle + (star->layer == 2 ? 6 : 0);
        if (light < 3) light = 3;
        if (light > 32) light = 32;
        fx_blend(x, star->y, tint[i & 3], (unsigned)light);
        if (star->layer == 2 && star->y + 1 < bottom) {
            fx_blend(x + 1, star->y, tint[i & 3], (unsigned)light / 2);
            fx_blend(x, star->y + 1, tint[i & 3], (unsigned)light / 2);
        }
    }
}

void fx_glow(int cx, int cy, int radius, uint16_t color, unsigned amount) {
    int square = radius * radius;
    for (int dy = -radius; dy <= radius; ++dy) {
        int y = cy + dy;
        if (y < s_top || y >= s_bottom) continue;
        int half = (int)sqrtf((float)(square - dy * dy));
        int left = cx - half < 0 ? 0 : cx - half;
        int right = cx + half >= LCD_WIDTH ? LCD_WIDTH - 1 : cx + half;
        uint16_t *pixel = fx_pixel_address(left, y);
        for (int x = left; x <= right; ++x, ++pixel) {
            int d = (x - cx) * (x - cx) + dy * dy;
            unsigned light = (unsigned)((int64_t)(square - d) * 256 / square);
            light = light * light * light >> 16; /* 0 to 256 */
            light = light * amount >> 8;
            if (light) *pixel = fx_add(*pixel, scale(color, light));
        }
    }
}

/* Adds one color to a 2x2 block. */
static inline void add_block(uint16_t *pixel, uint16_t light) {
    for (int i = 0; i < 2; ++i, pixel += LCD_WIDTH - 2) {
        *pixel = *pixel ? fx_add(*pixel, light) : light;
        ++pixel;
        *pixel = *pixel ? fx_add(*pixel, light) : light;
        ++pixel;
    }
}

void fx_corona(int cx, int cy, int radius, uint16_t color, uint32_t time_ms,
               unsigned amount) {
    int inner = radius / 2 - 2, outer = radius;
    if (outer > HALF_HEIGHT / 2 - 1) outer = HALF_HEIGHT / 2 - 1;
    if (outer <= inner || cy - 2 * outer >= s_bottom || cy + 2 * outer <= s_top) return;
    /* Rays of different length: the falloff depends on the angle. */
    static uint8_t reach[256];
    static uint32_t reach_time = UINT32_MAX;
    for (int angle = 0; angle < 256 && reach_time != time_ms; ++angle) {
        int slow = s_noise[((time_ms >> 7) & 127u) * NOISE_WIDTH + angle];
        int fast = s_noise[((time_ms >> 5) & 127u) * NOISE_WIDTH +
                           (((unsigned)angle * 3u + 40u) & 255u)];
        reach[angle] = (uint8_t)(90 + (slow * 2 + fast) * 165 / 765);
    }
    reach_time = time_ms;
    uint16_t shades[33];
    for (unsigned i = 0; i <= 32; ++i) shades[i] = scale(color, i);
    int span = outer - inner;
    int hx = cx / 2, hy = cy / 2;
    for (int dy = -outer; dy < outer; ++dy) {
        int by = hy + dy;
        if (by < s_top / 2 || by >= s_bottom / 2) continue;
        int left = -outer, right = outer;
        if (hx + left < 0) left = -hx;
        if (hx + right > HALF_WIDTH) right = HALF_WIDTH - hx;
        const uint16_t *polar = s_polar +
            (dy + HALF_HEIGHT / 2) * HALF_WIDTH + HALF_WIDTH / 2 + left;
        uint16_t *pixel = fx_pixel_address((hx + left) * 2, by * 2);
        for (int dx = left; dx < right; ++dx, ++polar, pixel += 2) {
            int distance = *polar & 255;
            if (distance < inner || distance >= outer) continue;
            int length = span * reach[*polar >> 8] / 255;
            int left_over = length - (distance - inner);
            if (left_over <= 0) continue;
            unsigned light = (unsigned)(left_over * 32 / length);
            light = light * light * amount >> 10;
            if (light) add_block(pixel, shades[light]);
        }
    }
}

void fx_tunnel(uint32_t time_ms, uint16_t color, uint16_t second,
               unsigned amount) {
    static uint8_t bright[256]; /* by depth */
    if (!bright[1]) {
        for (int depth = 1; depth < 256; ++depth) {
            int r = 2600 / depth - 9;
            bright[depth] =
                (uint8_t)(r < 8 ? 0 : r > 170 ? 32 : (r - 8) * 32 / 162);
        }
    }
    /* The noise selects a shade from dark over color to second.
     * The first strip of a frame prepares them for all. */
    static uint16_t rows[33][64];
    if (s_top == 0) {
        for (unsigned i = 0; i < 64; ++i) {
            uint16_t shade = i < 40 ? fx_mix(0, color, i * 28 / 40)
                                    : fx_mix(color, second, (i - 40) * 32 / 24);
            shade = scale(shade, amount);
            for (unsigned b = 0; b <= 32; ++b) rows[b][i] = scale(shade, b);
        }
    }

    unsigned forward = time_ms / 9u;
    unsigned turn = time_ms / 60u;
    for (int y = s_top / 2; y < s_bottom / 2; ++y) {
        const uint16_t *tunnel = s_tunnel + y * HALF_WIDTH;
        uint32_t *pair = (uint32_t *)fx_pixel_address(0, y * 2);
        for (int x = 0; x < HALF_WIDTH; ++x) {
            unsigned d = tunnel[x] & 255u, angle = tunnel[x] >> 8;
            unsigned value =
                s_noise[((d + forward) & 127u) * NOISE_WIDTH +
                        ((angle + turn + (d >> 1)) & 255u)];
            pair[x] = rows[bright[d]][value >> 2] * 0x10001u;
        }
        memcpy(pair + HALF_WIDTH, pair, LCD_WIDTH * sizeof(uint16_t));
    }

    static struct {
        int16_t x0, y0, x1, y1;
        uint8_t light;
    } streaks[STREAK_COUNT];
    if (s_top == 0) {
        for (int i = 0; i < STREAK_COUNT; ++i) {
            uint32_t random = fx_hash((uint32_t)i * 7919u);
            int angle = (int)(random & 1023u);
            /* Speeds up towards the viewer. */
            int phase = (int)((time_ms * (3u + (random >> 10) % 4u) / 4u +
                               (random >> 13)) % 1000u);
            int near = phase * phase / 1000;
            int r0 = 14 + near * 470 / 1000;
            int r1 = r0 + 3 + near * 90 / 1000;
            int cx = LCD_WIDTH / 2, cy = LCD_HEIGHT / 2;
            streaks[i].x0 = (int16_t)(cx + r0 * fx_cos(angle) / 1024);
            streaks[i].y0 = (int16_t)(cy + r0 * fx_sin(angle) / 1024);
            streaks[i].x1 = (int16_t)(cx + r1 * fx_cos(angle) / 1024);
            streaks[i].y1 = (int16_t)(cy + r1 * fx_sin(angle) / 1024);
            streaks[i].light =
                (uint8_t)((unsigned)(6 + near * 26 / 1000) * amount / 32);
        }
    }
    for (int i = 0; i < STREAK_COUNT; ++i)
        fx_line(streaks[i].x0, streaks[i].y0, streaks[i].x1, streaks[i].y1,
                RGB565(255, 255, 255), streaks[i].light);
}

void fx_ball(int cx, int cy, int radius, uint16_t color, bool glowing) {
    if (radius < 1) radius = 1;
    if (cy - radius >= s_bottom || cy + radius < s_top) return;
    int square = radius * radius + radius / 2;
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            int d = dx * dx + dy * dy;
            if (d > square) continue;
            uint16_t shade;
            if (glowing) {
                shade = fx_mix(RGB565(255, 255, 255), color,
                               (unsigned)(d * 32 / (square + 1)));
            } else {
                /* Light from the upper left. */
                int light = 20 - (dx * 9 + dy * 9) / radius -
                            d * 6 / (square + 1);
                if (light < 4) light = 4;
                if (light > 32) light = 32;
                shade = scale(color, (unsigned)light);
            }
            fx_blend(cx + dx, cy + dy, shade, 32);
        }
    }
}
