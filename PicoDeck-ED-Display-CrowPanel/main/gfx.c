#include "gfx.h"

#include <string.h>

#include "board.h"
#include "font5x7.h"

static uint16_t *s_frame;
static bool s_upside_down;
/* Rows that may be drawn */
static int s_top, s_bottom = LCD_HEIGHT;

/* font5x7.c covers digits, upper case and a few symbols. These tables add the
 * rest of printable ASCII, needed for network names and passwords. */
static const uint8_t s_symbols_20[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x5F, 0x00, 0x00},
    {0x00, 0x07, 0x00, 0x07, 0x00}, {0x14, 0x7F, 0x14, 0x7F, 0x14},
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, {0x23, 0x13, 0x08, 0x64, 0x62},
    {0x36, 0x49, 0x56, 0x20, 0x50}, {0x00, 0x04, 0x03, 0x00, 0x00},
    {0x00, 0x1C, 0x22, 0x41, 0x00}, {0x00, 0x41, 0x22, 0x1C, 0x00},
    {0x2A, 0x1C, 0x7F, 0x1C, 0x2A}, {0x08, 0x08, 0x3E, 0x08, 0x08},
    {0x00, 0x80, 0x60, 0x00, 0x00}, {0x08, 0x08, 0x08, 0x08, 0x08},
    {0x00, 0x60, 0x60, 0x00, 0x00}, {0x20, 0x10, 0x08, 0x04, 0x02},
};
static const uint8_t s_symbols_3a[][5] = {
    {0x00, 0x36, 0x36, 0x00, 0x00}, {0x00, 0x40, 0x34, 0x00, 0x00},
    {0x08, 0x14, 0x22, 0x41, 0x00}, {0x14, 0x14, 0x14, 0x14, 0x14},
    {0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x51, 0x09, 0x06},
    {0x3E, 0x41, 0x5D, 0x59, 0x4E},
};
static const uint8_t s_symbols_5b[][5] = {
    {0x00, 0x7F, 0x41, 0x41, 0x00}, {0x02, 0x04, 0x08, 0x10, 0x20},
    {0x00, 0x41, 0x41, 0x7F, 0x00}, {0x04, 0x02, 0x01, 0x02, 0x04},
    {0x40, 0x40, 0x40, 0x40, 0x40}, {0x00, 0x01, 0x02, 0x04, 0x00},
};
static const uint8_t s_lower_61[][5] = {
    {0x20, 0x54, 0x54, 0x54, 0x78}, {0x7F, 0x48, 0x44, 0x44, 0x38},
    {0x38, 0x44, 0x44, 0x44, 0x20}, {0x38, 0x44, 0x44, 0x48, 0x7F},
    {0x38, 0x54, 0x54, 0x54, 0x18}, {0x08, 0x7E, 0x09, 0x01, 0x02},
    {0x18, 0xA4, 0xA4, 0xA4, 0x7C}, {0x7F, 0x08, 0x04, 0x04, 0x78},
    {0x00, 0x44, 0x7D, 0x40, 0x00}, {0x40, 0x80, 0x84, 0x7D, 0x00},
    {0x7F, 0x10, 0x28, 0x44, 0x00}, {0x00, 0x41, 0x7F, 0x40, 0x00},
    {0x7C, 0x04, 0x18, 0x04, 0x78}, {0x7C, 0x08, 0x04, 0x04, 0x78},
    {0x38, 0x44, 0x44, 0x44, 0x38}, {0xFC, 0x24, 0x24, 0x24, 0x18},
    {0x18, 0x24, 0x24, 0x24, 0xFC}, {0x7C, 0x08, 0x04, 0x04, 0x08},
    {0x48, 0x54, 0x54, 0x54, 0x20}, {0x04, 0x3F, 0x44, 0x40, 0x20},
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, {0x1C, 0x20, 0x40, 0x20, 0x1C},
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, {0x44, 0x28, 0x10, 0x28, 0x44},
    {0x1C, 0xA0, 0xA0, 0xA0, 0x7C}, {0x44, 0x64, 0x54, 0x4C, 0x44},
};
static const uint8_t s_symbols_7b[][5] = {
    {0x00, 0x08, 0x36, 0x41, 0x00}, {0x00, 0x00, 0x7F, 0x00, 0x00},
    {0x00, 0x41, 0x36, 0x08, 0x00}, {0x02, 0x01, 0x02, 0x04, 0x02},
};

static const uint8_t *glyph(char character, bool exact) {
    unsigned char c = (unsigned char)character;
    if (!exact && c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z'))
        return font5x7_glyph((char)c);
    if (c >= 0x20 && c <= 0x2F) return s_symbols_20[c - 0x20];
    if (c >= 0x3A && c <= 0x40) return s_symbols_3a[c - 0x3A];
    if (c >= 0x5B && c <= 0x60) return s_symbols_5b[c - 0x5B];
    if (c >= 'a' && c <= 'z') return s_lower_61[c - 'a'];
    if (c >= 0x7B && c <= 0x7E) return s_symbols_7b[c - 0x7B];
    return font5x7_glyph('?');
}

void gfx_begin(uint16_t *frame_buffer, bool upside_down) {
    s_frame = frame_buffer;
    s_upside_down = upside_down;
    s_top = 0;
    s_bottom = LCD_HEIGHT;
    memset(s_frame, 0, LCD_WIDTH * LCD_HEIGHT * sizeof(uint16_t));
}

void gfx_begin_strip(uint16_t *strip, int top, int bottom) {
    s_frame = strip - top * LCD_WIDTH;
    s_upside_down = false;
    s_top = top;
    s_bottom = bottom;
    memset(strip, 0, (size_t)(bottom - top) * LCD_WIDTH * sizeof(uint16_t));
}

void gfx_rect(int x, int y, int width, int height, uint16_t color) {
    int left = x < 0 ? 0 : x;
    int top = y < s_top ? s_top : y;
    int right = x + width > LCD_WIDTH ? LCD_WIDTH : x + width;
    int bottom = y + height > s_bottom ? s_bottom : y + height;
    if (s_upside_down) {
        int old_left = left, old_top = top;
        left = LCD_WIDTH - right;
        right = LCD_WIDTH - old_left;
        top = LCD_HEIGHT - bottom;
        bottom = LCD_HEIGHT - old_top;
    }
    for (int py = top; py < bottom; ++py) {
        uint16_t *row = s_frame + py * LCD_WIDTH;
        for (int px = left; px < right; ++px) row[px] = color;
    }
}

void gfx_outline(int x, int y, int width, int height, int thickness,
                 uint16_t color) {
    gfx_rect(x, y, width, thickness, color);
    gfx_rect(x, y + height - thickness, width, thickness, color);
    gfx_rect(x, y, thickness, height, color);
    gfx_rect(x + width - thickness, y, thickness, height, color);
}

void gfx_text_clipped(int x, int y, const char *text, int scale,
                      uint16_t color, int clip_x, int clip_width, bool exact) {
    if (!text || clip_width <= 0) return;
    if (y >= s_bottom || y + 8 * scale <= s_top) return;
    int clip_right = clip_x + clip_width;
    for (const char *c = text; *c && x < clip_right; ++c, x += 6 * scale) {
        if (x + 5 * scale <= clip_x) continue;
        const uint8_t *columns = glyph(*c, exact);
        for (int column = 0; column < 5; ++column) {
            int left = x + column * scale;
            int right = left + scale;
            if (left < clip_x) left = clip_x;
            if (right > clip_right) right = clip_right;
            if (right <= left) continue;
            for (int row = 0; row < 8; ++row) {
                if (columns[column] & (1u << row))
                    gfx_rect(left, y + row * scale, right - left, scale,
                             color);
            }
        }
    }
}

void gfx_text(int x, int y, const char *text, int scale, uint16_t color) {
    gfx_text_clipped(x, y, text, scale, color, 0, LCD_WIDTH, false);
}

void gfx_text_exact(int x, int y, const char *text, int scale,
                    uint16_t color) {
    gfx_text_clipped(x, y, text, scale, color, 0, LCD_WIDTH, true);
}

int gfx_text_width(const char *text, int scale) {
    int length = text ? (int)strlen(text) : 0;
    return length ? (length * 6 - 1) * scale : 0;
}

void gfx_text_centered(int x, int y, int width, const char *text, int scale,
                       uint16_t color) {
    gfx_text(x + (width - gfx_text_width(text, scale)) / 2, y, text, scale,
             color);
}

static int coverage(const uint8_t *mask, int width, int height, int x, int y) {
    if (x >= width || y >= height) return 0;
    unsigned index = (unsigned)(y * width + x);
    return (mask[index >> 2] >> (6u - (index & 3u) * 2u)) & 3u;
}

static unsigned mix(unsigned from, unsigned to, unsigned amount) {
    return (from * (768u - amount) + to * amount) / 768u;
}

void gfx_icon(int x, int y, int width, int height, const uint8_t *mask,
              int mask_width, int mask_height, uint16_t color,
              uint16_t background) {
    for (int row = 0; row < height; ++row) {
        /* 1/16 pixel steps; four neighbours of 0 to 3 give 0 to 768. */
        int sy = row * mask_height * 16 / height;
        int py = y + row;
        if (py < s_top || py >= s_bottom) continue;
        for (int column = 0; column < width; ++column) {
            int sx = column * mask_width * 16 / width;
            int px = x + column;
            if (px < 0 || px >= LCD_WIDTH) continue;
            int mx = sx >> 4, my = sy >> 4, fx = sx & 15, fy = sy & 15;
            unsigned amount = (unsigned)(
                coverage(mask, mask_width, mask_height, mx, my) *
                    (16 - fx) * (16 - fy) +
                coverage(mask, mask_width, mask_height, mx + 1, my) *
                    fx * (16 - fy) +
                coverage(mask, mask_width, mask_height, mx, my + 1) *
                    (16 - fx) * fy +
                coverage(mask, mask_width, mask_height, mx + 1, my + 1) *
                    fx * fy);
            if (!amount) continue;
            int pixel = py * LCD_WIDTH + px;
            if (s_upside_down) pixel = LCD_WIDTH * LCD_HEIGHT - 1 - pixel;
            s_frame[pixel] = (uint16_t)(
                mix(background >> 11, color >> 11, amount) << 11 |
                mix((background >> 5) & 63u, (color >> 5) & 63u, amount) << 5 |
                mix(background & 31u, color & 31u, amount));
        }
    }
}
