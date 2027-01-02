#include "module_map.h"

#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "miniz.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#else
#include <zlib.h>
#endif

/* 32 KiB of deflate history and two scanlines instead of a multi-MB bitmap. */
#define BLOCK 32768
static uint8_t s_block[BLOCK];
static uint8_t s_rows[2][MAP_WIDTH * 4 + 1];

static uint32_t big32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 |
           (uint32_t)p[2] << 8 | p[3];
}

static int paeth(int a, int b, int c) {
    int x = abs(b - c), y = abs(a - c), z = abs(a + b - 2 * c);
    return x <= y && x <= z ? a : y <= z ? b : c;
}

static bool scanline(map_image_t *image, int y, int channels) {
    uint8_t *line = s_rows[y & 1] + 1;
    const uint8_t *above = s_rows[1 - (y & 1)] + 1;
    int filter = line[-1];
    if (filter > 4) return false;
    int bytes = image->width * channels;
    if (filter) {
        for (int i = 0; i < bytes; ++i) {
            int a = i >= channels ? line[i - channels] : 0;
            int b = above[i], c = i >= channels ? above[i - channels] : 0;
            line[i] += filter == 1 ? a : filter == 2 ? b :
                       filter == 3 ? (a + b) / 2 : paeth(a, b, c);
        }
    }
    uint8_t *row = image->bits[y];
    memset(row, 0, (image->width + 7) / 8);
    for (int x = 0; x < image->width; ++x, line += channels) {
        if (line[0] > 150 && line[1] > 150 && line[2] > 150 &&
            (channels == 3 || line[3] > 100)) row[x >> 3] |= 1u << (x & 7);
    }
    return true;
}

static bool inflate_image(map_image_t *image, uint8_t *data, size_t size,
                          int channels) {
    size_t pos = 0, stride = image->width * channels + 1;
    int y = 0;
    memset(s_rows[1], 0, stride);
#ifdef ESP_PLATFORM
    static tinfl_decompressor stream;
    tinfl_init(&stream);
#else
    z_stream stream = {.next_in = data, .avail_in = (unsigned)size};
    if (inflateInit(&stream) != Z_OK) return false;
#endif
    bool ok = false;
    while (true) {
#ifdef ESP_PLATFORM
        size_t used = size, n = BLOCK;
        tinfl_status result = tinfl_decompress(&stream, data, &used, s_block,
            s_block, &n, TINFL_FLAG_PARSE_ZLIB_HEADER);
        data += used;
        size -= used;
        bool done = result == TINFL_STATUS_DONE;
        if (!done && (result != TINFL_STATUS_HAS_MORE_OUTPUT || n != BLOCK))
            break;
        vTaskDelay(1);
#else
        stream.next_out = s_block;
        stream.avail_out = BLOCK;
        int result = inflate(&stream, Z_NO_FLUSH);
        bool done = result == Z_STREAM_END;
        size_t n = BLOCK - stream.avail_out;
        if (!done && result != Z_OK) break;
#endif
        size_t i = 0;
        while (i < n) {
            if (y >= image->height) goto finish;
            size_t take = stride - pos < n - i ? stride - pos : n - i;
            memcpy(s_rows[y & 1] + pos, s_block + i, take);
            i += take;
            pos += take;
            if (pos == stride) {
                if (!scanline(image, y++, channels)) goto finish;
                pos = 0;
            }
        }
        if (done) {
            ok = !pos && y == image->height;
            break;
        }
    }
finish:
#ifndef ESP_PLATFORM
    inflateEnd(&stream);
#endif
    return ok;
}

bool map_decode(map_image_t *image, uint8_t *png, size_t size) {
    image->width = image->height = 0;
    if (size < 33 || memcmp(png, "\x89PNG\r\n\x1a\n", 8) ||
        big32(png + 8) != 13 || memcmp(png + 12, "IHDR", 4) ||
        png[24] != 8 || (png[25] != 6 && png[25] != 2) ||
        png[26] || png[27] || png[28]) return false;
    uint32_t w = big32(png + 16), h = big32(png + 20);
    if (!w || !h || w > MAP_WIDTH || h > MAP_HEIGHT) return false;
    int channels = png[25] == 6 ? 4 : 3;
    size_t bytes = 0;
    for (size_t i = 33; size - i >= 12;) {
        size_t n = big32(png + i);
        if (n > size - i - 12) return false;
        if (!memcmp(png + i + 4, "IDAT", 4)) {
            memmove(png + bytes, png + i + 8, n);
            bytes += n;
        } else if (!memcmp(png + i + 4, "IEND", 4)) {
            image->width = (int)w;
            image->height = (int)h;
            if (bytes && inflate_image(image, png, bytes, channels)) return true;
            image->width = image->height = 0;
            return false;
        }
        i += n + 12;
    }
    return false;
}

bool map_matches(const map_image_t *image, const loadout_t *l) {
    int right = 0;
    for (int i = 0; i < l->count; ++i) {
        const module_t *m = &l->modules[i];
        if (m->y + m->height > image->height) return false;
        if (m->x + m->width > right) right = m->x + m->width;
    }
    return right > 0 && right <= image->width && image->width - right < 16;
}

bool map_pixel(const map_image_t *image, int x, int y) {
    return (unsigned)x < (unsigned)image->width &&
           (unsigned)y < (unsigned)image->height &&
           (image->bits[y][x >> 3] & (1u << (x & 7)));
}
