#include "panel_io.h"

#include "board.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "settings.h"

#define I2C_TIMEOUT_MS 50
#define GT911_REG_CONFIG_RESOLUTION 0x8048
#define GT911_REG_PRODUCT_ID 0x8140
#define GT911_REG_STATUS 0x814E
#define GT911_REG_POINT1 0x8150

static const char *TAG = "panel_io";

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_touch;
static i2c_master_dev_handle_t s_mcu;
static bool s_touch_ok;
static int s_touch_width = LCD_WIDTH;
static int s_touch_height = LCD_HEIGHT;
static bool s_pressed;
static int s_x;
static int s_y;

static bool present(uint8_t address) {
    return i2c_master_probe(s_bus, address, I2C_TIMEOUT_MS) == ESP_OK;
}

static esp_err_t mcu_command(uint8_t command) {
    return i2c_master_transmit(s_mcu, &command, 1, I2C_TIMEOUT_MS);
}

static esp_err_t touch_read(uint16_t reg, uint8_t *data, size_t length) {
    const uint8_t address[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
    return i2c_master_transmit_receive(s_touch, address, sizeof(address), data,
                                       length, I2C_TIMEOUT_MS);
}

static esp_err_t touch_write(uint16_t reg, uint8_t value) {
    const uint8_t data[3] = {(uint8_t)(reg >> 8), (uint8_t)reg, value};
    return i2c_master_transmit(s_touch, data, sizeof(data), I2C_TIMEOUT_MS);
}

/* GT911 samples INT while it leaves reset: low selects address 0x5D. */
static void hold_touch_int_low(void) {
    gpio_set_direction(PIN_TOUCH_INT, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_TOUCH_INT, 0);
    vTaskDelay(pdMS_TO_TICKS(120));
    gpio_set_direction(PIN_TOUCH_INT, GPIO_MODE_INPUT);
}

static void add_device(uint8_t address, uint32_t speed_hz,
                       i2c_master_dev_handle_t *device) {
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = address,
        .scl_speed_hz = speed_hz,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(s_bus, &config, device));
}

void panel_io_init(void) {
    gpio_reset_pin(PIN_TOUCH_INT);
    hold_touch_int_low();

    const i2c_master_bus_config_t bus = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus, &s_bus));
    add_device(I2C_ADDRESS_TOUCH, 400000, &s_touch);
    add_device(I2C_ADDRESS_MCU, 100000, &s_mcu);
    vTaskDelay(pdMS_TO_TICKS(50));

    bool mcu_ok = present(I2C_ADDRESS_MCU);
    s_touch_ok = present(I2C_ADDRESS_TOUCH);
    for (int attempt = 0; attempt < 10 && !(mcu_ok && s_touch_ok); ++attempt) {
        /* Ask the MCU to start the touch controller. The command is 250 on
         * V1.2 and newer boards and 0x19 on V1.1. */
        if (mcu_ok) (void)mcu_command(attempt & 1 ? 0x19 : 250);
        hold_touch_int_low();
        vTaskDelay(pdMS_TO_TICKS(100));
        mcu_ok = present(I2C_ADDRESS_MCU);
        s_touch_ok = present(I2C_ADDRESS_TOUCH);
    }
    if (!mcu_ok) ESP_LOGE(TAG, "Backlight controller 0x30 not found");
    if (!s_touch_ok) {
        ESP_LOGE(TAG, "Touch controller GT911 not found");
        return;
    }

    uint8_t id[4] = {0};
    uint8_t resolution[4] = {0};
    if (touch_read(GT911_REG_PRODUCT_ID, id, 3) == ESP_OK &&
        touch_read(GT911_REG_CONFIG_RESOLUTION, resolution, 4) == ESP_OK) {
        int width = resolution[0] | (resolution[1] << 8);
        int height = resolution[2] | (resolution[3] << 8);
        if (width > 0 && height > 0) {
            s_touch_width = width;
            s_touch_height = height;
        }
        ESP_LOGI(TAG, "GT%s touch, %dx%d", (const char *)id, width, height);
    }
}

void panel_backlight_set(uint8_t level) {
    /*
     * V1.2 and newer: 0 is brightest, 244 dimmest, 245 off.
     * V1.1: 0x05 is off, 0x06 to 0x09 dim, 0x10 brightest.
     * 0x10 is therefore (nearly) full brightness on every revision; the
     * dimmer values only have an effect on V1.2 and newer.
     */
    static const uint8_t commands[BRIGHTNESS_LEVELS + 1] = {245, 215, 170,
                                                            120, 70, 0x10};
    if (level > BRIGHTNESS_LEVELS) level = BRIGHTNESS_LEVELS;
    if (mcu_command(commands[level]) != ESP_OK)
        ESP_LOGW(TAG, "Backlight command failed");
}

/* Commands of V1.2 and newer. V1.1 uses 0x15 to 0x18 instead, which are
 * brightness levels on the newer boards. */
bool panel_buzzer_set(bool on) {
    return mcu_command(on ? 246 : 247) == ESP_OK;
}

bool panel_amplifier_set(bool on) {
    return mcu_command(on ? 248 : 249) == ESP_OK;
}

bool panel_touch_available(void) { return s_touch_ok; }

bool panel_touch_read(int *x, int *y) {
    uint8_t status;
    if (!s_touch_ok || touch_read(GT911_REG_STATUS, &status, 1) != ESP_OK)
        return false;
    if (status & 0x80u) {
        uint8_t point[4];
        s_pressed = (status & 0x0Fu) != 0 &&
                    touch_read(GT911_REG_POINT1, point, 4) == ESP_OK;
        if (s_pressed) {
            s_x = (point[0] | (point[1] << 8)) * LCD_WIDTH / s_touch_width;
            s_y = (point[2] | (point[3] << 8)) * LCD_HEIGHT / s_touch_height;
            if (s_x >= LCD_WIDTH) s_x = LCD_WIDTH - 1;
            if (s_y >= LCD_HEIGHT) s_y = LCD_HEIGHT - 1;
        }
        (void)touch_write(GT911_REG_STATUS, 0);
    }
    *x = s_x;
    *y = s_y;
    return s_pressed;
}
