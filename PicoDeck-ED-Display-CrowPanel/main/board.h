#pragma once

#include <stdint.h>

#include "theme.h"

#define LCD_WIDTH 800
#define LCD_HEIGHT 480

#ifndef PANEL_FNK0115N
/*
 * Elecrow CrowPanel Advance 5.0 (DIS02050A), ESP32-S3-WROOM-1-N16R8.
 * The LCD, touch and I2C pins are the same on hardware V1.0 to V1.5.
 */
#define PANEL_NAME "CrowPanel Advance 5.0"
#define PANEL_HAS_BUZZER 1
#define PANEL_TOUCH_RESISTIVE 0

#define LCD_PCLK_HZ (20 * 1000 * 1000)
#define LCD_HSYNC_BACK_PORCH 8
#define LCD_VSYNC_BACK_PORCH 8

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

#else
/*
 * Freenove FNK0115N (5.0" TN), ESP32-S3-WROOM-1-N16R8.
 */
#define PANEL_NAME "Freenove FNK0115N"
#define PANEL_HAS_BUZZER 0
#define PANEL_TOUCH_RESISTIVE 1

#ifdef SHIP_PANEL
/* Leave 25% longer to refill the RGB bounce buffers while rendering 3D. */
#define LCD_PCLK_HZ (16 * 1000 * 1000)
#else
#define LCD_PCLK_HZ (20 * 1000 * 1000)
#endif
#define LCD_HSYNC_BACK_PORCH 43
#define LCD_VSYNC_BACK_PORCH 12

#define PIN_LCD_DE 40
#define PIN_LCD_VSYNC 41
#define PIN_LCD_HSYNC 39
#define PIN_LCD_PCLK 42
#define PINS_LCD_DATA \
    { 8, 3, 46, 9, 1, 5, 6, 7, 15, 16, 4, 45, 48, 47, 21, 14 }

/* With the default strength, the LCD signals disturb the antenna so much that
 * most Wi-Fi packets are lost. */
#define LCD_DRIVE_CAPABILITY GPIO_DRIVE_CAP_0
/* The signal is about 10 dB weaker than on the CrowPanel in the same place. A
 * narrow channel is more robust, and fast enough. */
#define WIFI_NARROW_CHANNEL 1
#ifdef SHIP_PANEL
/* Keep transmit bursts small on a USB-powered FNK0115N. Quarter dBm. */
#define WIFI_TX_LIMIT 20
/* Slow the edges on the other outputs around the LCD as well. LRCLK
 * shares the touch controller's pen interrupt and must stay strong. */
#define PANEL_IO_DRIVE_CAPABILITY GPIO_DRIVE_CAP_0
#define TOUCH_POLL_MS 16
#endif

#define PIN_BACKLIGHT 2

/* XPT2046, on the same bus as the TF card */
#define PIN_TOUCH_SCK 12
#define PIN_TOUCH_MOSI 11
#define PIN_TOUCH_MISO 13
#define PIN_TOUCH_CS 38
#define PIN_TF_CS 10

/* NS4168 speaker amplifier. BCLK is also the BOOT button, and LRCLK the pen
 * interrupt of the XPT2046, see panel_io_fnk0115n.c. */
#define PIN_I2S_DOUT 17
#define PIN_I2S_BCLK 0
#define PIN_I2S_LRCLK 18
#endif

#define EDDISCOVERY_PORT 6502u

#define RGB565(r, g, b) \
    ((uint16_t)((((uint16_t)(r) & 0xF8u) << 8) | \
                (((uint16_t)(g) & 0xFCu) << 3) | \
                (((uint16_t)(b) & 0xF8u) >> 3)))

/* Fixed colors, the same in every theme. */
#define COLOR_BLACK RGB565(0, 0, 0)
#define COLOR_WHITE RGB565(240, 240, 240)
/* Colors of the selected theme. */
#define COLOR_ACCENT (g_theme->accent)
#define COLOR_DETAIL (g_theme->detail)
#define COLOR_GOOD (g_theme->good)
#define COLOR_BAD (g_theme->bad)
#define COLOR_PANEL (g_theme->panel)
#define COLOR_MUTED (g_theme->muted)
