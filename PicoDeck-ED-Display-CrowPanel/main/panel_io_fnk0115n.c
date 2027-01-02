/* Freenove FNK0115N: XPT2046 resistive touch on SPI, backlight on a PWM pin. It
 * has no buzzer, and its speaker amplifier is always on. */
#include "panel_io.h"

#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "settings.h"
#include "touch_map.h"

/* Control bytes: start bit, channel, 12 bits, differential. The converter stays
 * on between them (PD0 = 1), which turns the pen interrupt off. */
#define READ_Z1 0xB1
#define READ_Z2 0xC1
#define READ_X 0xD1
#define READ_Y 0x91
/* The unused AUX input. According to the data sheet, the pen interrupt output is
 * low after a reading of the panel and high after this one. It shares its pin
 * with the clock of the speaker, so every transfer ends with it. */
#define READ_AUX 0xE5

#define SAMPLES 7
/* About 0 without a finger */
#define PRESSURE_DOWN 300
#define PRESSURE_UP 180
/* Of the middle five samples; a finger that comes or goes gives more. */
#define LARGEST_SPREAD 70
/* A resistive panel loses contact for a moment while a finger moves. */
#define RELEASE_MS 70

static const char *TAG = "panel_io";

static spi_device_handle_t s_touch;
static bool s_pressed;
static int64_t s_last_contact_us;
static int s_raw_x, s_raw_y;

/* Typical panel, close enough to reach every button without a calibration */
static const float DEFAULT_MAP[6] = {
    800.0f / 3630, 0, -295 * 800.0f / 3630,
    0, 480.0f / 3550, -250 * 480.0f / 3550,
};

static void backlight_init(void) {
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 25000, /* not audible */
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    const ledc_channel_config_t channel = {
        .gpio_num = PIN_BACKLIGHT,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
}

static int compare(const void *a, const void *b) {
    return *(const int *)a - *(const int *)b;
}

/* One reading of the panel; false if nothing reliable was measured. */
static bool measure(int *x, int *y, int *pressure) {
    /* The first reading after a change of the channel is still wrong. */
    enum {
        Z1 = 2,
        Z2 = Z1 + 2,
        Y = Z2 + 2,
        X = Y + SAMPLES + 1,
        AUX = X + SAMPLES,
        COMMANDS,
    };
    uint8_t send[2 * COMMANDS + 1] = {0}, receive[2 * COMMANDS + 1] = {0};
    for (int i = 0; i < COMMANDS; ++i)
        send[2 * i] = i <= Z1            ? READ_Z1
                      : i <= Z2          ? READ_Z2
                      : i < Y + SAMPLES  ? READ_Y
                      : i < AUX          ? READ_X
                                         : READ_AUX;
    spi_transaction_t transfer = {
        .length = sizeof(send) * 8,
        .tx_buffer = send,
        .rx_buffer = receive,
    };
    if (spi_device_polling_transmit(s_touch, &transfer) != ESP_OK) return false;
    /* The answer follows its command after one bit. */
#define ANSWER(command) \
    (((receive[2 * (command) + 1] << 8) | receive[2 * (command) + 2]) >> 3 & 0xfff)
    *pressure = ANSWER(Z1) + 4095 - ANSWER(Z2);
    int xs[SAMPLES], ys[SAMPLES];
    for (int i = 0; i < SAMPLES; ++i) {
        ys[i] = ANSWER(Y + i);
        xs[i] = ANSWER(X + i);
    }
#undef ANSWER
    qsort(xs, SAMPLES, sizeof(int), compare);
    qsort(ys, SAMPLES, sizeof(int), compare);
    *x = xs[SAMPLES / 2];
    *y = ys[SAMPLES / 2];
    return xs[SAMPLES - 2] - xs[1] <= LARGEST_SPREAD &&
           ys[SAMPLES - 2] - ys[1] <= LARGEST_SPREAD;
}

void panel_io_init(void) {
    backlight_init();

    /* The TF card shares the bus and must not answer. */
    gpio_set_direction(PIN_TF_CS, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_TF_CS, 1);
    const spi_bus_config_t bus = {
        .mosi_io_num = PIN_TOUCH_MOSI,
        .miso_io_num = PIN_TOUCH_MISO,
        .sclk_io_num = PIN_TOUCH_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    /* Without DMA a transfer has at most 64 bytes, which is enough. */
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_DISABLED));
    const spi_device_interface_config_t device = {
        .clock_speed_hz = 2 * 1000 * 1000,
        .mode = 0,
        .spics_io_num = PIN_TOUCH_CS,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &device, &s_touch));
#ifdef PANEL_IO_DRIVE_CAPABILITY
    /* Set the strengths after SPI and LEDC have claimed the pins. */
    static const gpio_num_t outputs[] = {
        PIN_TOUCH_CS, PIN_TOUCH_SCK, PIN_TOUCH_MOSI, PIN_BACKLIGHT,
    };
    for (size_t i = 0; i < sizeof(outputs) / sizeof(outputs[0]); ++i)
        ESP_ERROR_CHECK(gpio_set_drive_capability(outputs[i],
                                                  PANEL_IO_DRIVE_CAPABILITY));
#endif
    int x, y, pressure = 0;
    (void)measure(&x, &y, &pressure);
    ESP_LOGI(TAG, "Resistive touch, %s", g_settings.touch_calibrated
                                             ? "calibrated" : "not calibrated");
}

void panel_backlight_set(uint8_t level) {
    static const uint16_t duties[BRIGHTNESS_LEVELS + 1] = {0,   60,  170,
                                                           350, 620, 1023};
    if (level > BRIGHTNESS_LEVELS) level = BRIGHTNESS_LEVELS;
#ifdef SHIP_PANEL
    /* At full brightness avoid a short low pulse on every PWM cycle.
     * ledc_update_duty enables the output again at the next lower level. */
    if (level == BRIGHTNESS_LEVELS) {
        ESP_ERROR_CHECK(ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 1));
        return;
    }
#endif
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duties[level]);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

bool panel_buzzer_set(bool on) { return !on; }

bool panel_amplifier_set(bool on) {
    (void)on;
    return true;
}

bool panel_touch_available(void) { return s_touch != NULL; }

bool panel_touch_raw(int *x, int *y) {
    *x = s_raw_x;
    *y = s_raw_y;
    return s_pressed;
}

bool panel_touch_read(int *x, int *y) {
    int raw_x, raw_y, pressure = 0;
    int64_t now = esp_timer_get_time();
    bool steady = measure(&raw_x, &raw_y, &pressure);
    if (pressure > (s_pressed ? PRESSURE_UP : PRESSURE_DOWN)) {
        s_last_contact_us = now;
        if (steady) {
            s_raw_x = raw_x;
            s_raw_y = raw_y;
            s_pressed = true;
        }
    } else if (now - s_last_contact_us > RELEASE_MS * 1000) {
        s_pressed = false;
    }
    touch_map_apply(g_settings.touch_calibrated ? g_settings.touch_map
                                                : DEFAULT_MAP,
                    s_raw_x, s_raw_y, x, y);
    *x = *x < 0 ? 0 : *x >= LCD_WIDTH ? LCD_WIDTH - 1 : *x;
    *y = *y < 0 ? 0 : *y >= LCD_HEIGHT ? LCD_HEIGHT - 1 : *y;
    return s_pressed;
}
