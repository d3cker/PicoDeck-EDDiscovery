#include "display.h"

#include <stdbool.h>
#include <string.h>

#include "board.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static esp_lcd_panel_handle_t s_panel;
static uint16_t *s_buffers[2];
static int s_front;
static SemaphoreHandle_t s_frame_done;

#ifdef LCD_DRIVE_CAPABILITY
static const uint8_t s_control[] = {
    PIN_LCD_DE, PIN_LCD_VSYNC, PIN_LCD_HSYNC, PIN_LCD_PCLK,
};
static const uint8_t s_data[] = PINS_LCD_DATA;

static gpio_num_t lcd_pin(size_t i) {
    return i < sizeof(s_control) ? s_control[i] : s_data[i - sizeof(s_control)];
}

#ifdef SHIP_PANEL
/* Check the live registers after the other drivers have claimed their pins. */
unsigned display_pins_at_target(void) {
    unsigned matched = 0;
    for (size_t i = 0; i < sizeof(s_control) + sizeof(s_data); ++i) {
        gpio_drive_cap_t drive;
        if (gpio_get_drive_capability(lcd_pin(i), &drive) == ESP_OK &&
            drive == LCD_DRIVE_CAPABILITY) ++matched;
    }
    return matched;
}
#endif
#endif

#ifdef SHIP_PANEL
/* Both callbacks run on the LCD core. Count refreshes where the driver
 * did not finish reading the whole frame before vertical blanking. */
static volatile uint32_t s_refreshes, s_missed;
static volatile bool s_completed;

static bool IRAM_ATTR on_vsync(esp_lcd_panel_handle_t panel,
                               const esp_lcd_rgb_panel_event_data_t *data,
                               void *context) {
    (void)panel;
    (void)data;
    (void)context;
    if (s_refreshes && !s_completed) ++s_missed;
    ++s_refreshes;
    s_completed = false;
    return false;
}

void display_stats(uint32_t *refreshes, uint32_t *missed) {
    *refreshes = s_refreshes;
    *missed = s_missed;
}
#endif

static bool IRAM_ATTR on_frame_done(esp_lcd_panel_handle_t panel,
                                    const esp_lcd_rgb_panel_event_data_t *data,
                                    void *context) {
    (void)panel;
    (void)data;
    (void)context;
#ifdef SHIP_PANEL
    s_completed = true;
#endif
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_frame_done, &woken);
    return woken == pdTRUE;
}

void display_init(void) {
    s_frame_done = xSemaphoreCreateBinary();
    const esp_lcd_rgb_panel_config_t config = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .timings = {
            .pclk_hz = LCD_PCLK_HZ,
            .h_res = LCD_WIDTH,
            .v_res = LCD_HEIGHT,
            .hsync_pulse_width = 4,
            .hsync_back_porch = LCD_HSYNC_BACK_PORCH,
            .hsync_front_porch = 8,
            .vsync_pulse_width = 4,
            .vsync_back_porch = LCD_VSYNC_BACK_PORCH,
            .vsync_front_porch = 8,
            .flags.pclk_active_neg = 1,
        },
        .data_width = 16,
        .bits_per_pixel = 16,
        .num_fbs = 2,
        /* The LCD DMA reads internal RAM, so Wi-Fi traffic on the PSRAM bus
         * cannot starve it. */
        .bounce_buffer_size_px = LCD_WIDTH * 10,
        .dma_burst_size = 64,
        .hsync_gpio_num = PIN_LCD_HSYNC,
        .vsync_gpio_num = PIN_LCD_VSYNC,
        .de_gpio_num = PIN_LCD_DE,
        .pclk_gpio_num = PIN_LCD_PCLK,
        .disp_gpio_num = -1,
        .data_gpio_nums = PINS_LCD_DATA,
        .flags.fb_in_psram = 1,
    };
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&config, &s_panel));
#ifdef LCD_DRIVE_CAPABILITY
    for (size_t i = 0; i < sizeof(s_control) + sizeof(s_data); ++i)
        ESP_ERROR_CHECK(gpio_set_drive_capability(lcd_pin(i),
                                                  LCD_DRIVE_CAPABILITY));
#endif
    const esp_lcd_rgb_panel_event_callbacks_t callbacks = {
        .on_frame_buf_complete = on_frame_done,
#ifdef SHIP_PANEL
        .on_vsync = on_vsync,
#endif
    };
    ESP_ERROR_CHECK(
        esp_lcd_rgb_panel_register_event_callbacks(s_panel, &callbacks, NULL));
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(
        s_panel, 2, (void **)&s_buffers[0], (void **)&s_buffers[1]));
    memset(s_buffers[0], 0, LCD_WIDTH * LCD_HEIGHT * sizeof(uint16_t));
    memset(s_buffers[1], 0, LCD_WIDTH * LCD_HEIGHT * sizeof(uint16_t));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
}

uint16_t *display_back_buffer(void) { return s_buffers[1 - s_front]; }

const uint16_t *display_front_buffer(void) { return s_buffers[s_front]; }

void display_flip(void) {
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(s_panel, 0, 0, LCD_WIDTH,
                                              LCD_HEIGHT,
                                              display_back_buffer()));
    s_front = 1 - s_front;
    /* The driver latches the new buffer when the current frame is finished.
     * Drop a stale signal, then wait for that moment. */
    xSemaphoreTake(s_frame_done, 0);
    xSemaphoreTake(s_frame_done, pdMS_TO_TICKS(100));
}
