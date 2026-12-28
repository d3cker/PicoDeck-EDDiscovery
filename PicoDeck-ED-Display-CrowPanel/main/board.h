#pragma once

#include <stdint.h>

#include "theme.h"

/*
 * Elecrow CrowPanel Advance 5.0 (DIS02050A), ESP32-S3-WROOM-1-N16R8.
 * The LCD, touch and I2C pins are the same on hardware V1.0 to V1.5.
 */
#define LCD_WIDTH 800
#define LCD_HEIGHT 480
#define LCD_PCLK_HZ (20 * 1000 * 1000)

#define PIN_LCD_DE 42
#define PIN_LCD_VSYNC 41
#define PIN_LCD_HSYNC 40
#define PIN_LCD_PCLK 39
/* Blue 0-4, green 0-5, red 0-4: native-endian RGB565 on the 16-bit bus. */
#define PINS_LCD_DATA \
    { 21, 47, 48, 45, 38, 9, 10, 11, 12, 13, 14, 7, 17, 18, 3, 46 }

#define PIN_I2C_SDA 15
#define PIN_I2C_SCL 16
#define PIN_TOUCH_INT 1

/* NS4168 speaker amplifier. The function switch on the board must be set to
 * MIC&SPK, otherwise these pins go to the TF card or the wireless header. */
#define PIN_I2S_DOUT 4
#define PIN_I2S_BCLK 5
#define PIN_I2S_LRCLK 6

#define I2C_ADDRESS_TOUCH 0x5D /* GT911 */
#define I2C_ADDRESS_MCU 0x30   /* STC8H1K28: backlight, buzzer, amplifier, touch reset */

#define EDDISCOVERY_PORT 6502u

#define RGB565(r, g, b) \
    ((uint16_t)((((uint16_t)(r) & 0xF8u) << 8) | \
                (((uint16_t)(g) & 0xFCu) << 3) | \
                (((uint16_t)(b) & 0xF8u) >> 3)))

/* Fixed colors, the same in every theme. */
#define COLOR_BLACK RGB565(0, 0, 0)
#define COLOR_WHITE RGB565(240, 240, 240)
#define COLOR_GREEN RGB565(42, 210, 96)
#define COLOR_RED RGB565(235, 48, 48)
/* Colors of the selected theme. */
#define COLOR_ACCENT (g_theme->accent)
#define COLOR_DETAIL (g_theme->detail)
#define COLOR_PANEL (g_theme->panel)
#define COLOR_MUTED (g_theme->muted)
