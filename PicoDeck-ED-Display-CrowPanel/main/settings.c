#include "settings.h"

#include <string.h>

#include "board.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "theme.h"

static const char *TAG = "settings";
static const char *NAMESPACE = "picodeck";

/* The second byte has different effects on Ship. Keep the saved switches
 * independent when changing firmware on the same board. */
#ifdef SHIP_PANEL
#define EXTRA_SOUNDS "ship_sfx"
#else
#define EXTRA_SOUNDS "sound_groups2"
#endif

settings_t g_settings;

static void load_string(nvs_handle_t nvs, const char *key, char *value,
                        size_t capacity) {
    size_t length = capacity;
    if (nvs_get_str(nvs, key, value, &length) != ESP_OK) value[0] = 0;
}

void settings_load(void) {
    esp_err_t error = nvs_flash_init();
    if (error == ESP_ERR_NVS_NO_FREE_PAGES ||
        error == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        error = nvs_flash_init();
    }
    ESP_ERROR_CHECK(error);

    memset(&g_settings, 0, sizeof(g_settings));
    g_settings.brightness = BRIGHTNESS_LEVELS;
    g_settings.pages = g_settings.keyboard = true;
    strcpy(g_settings.bt_name, "PicoDeck");
    g_settings.sound_on = true;
    g_settings.sound_groups = ((1u << SOUND_GROUP_COUNT) - 1u) &
                              ~(1u << SOUND_GROUP_SHIELDS);
    g_settings.sound_speaker = !PANEL_HAS_BUZZER;
    nvs_handle_t nvs;
    if (nvs_open(NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) return;
    load_string(nvs, "ssid", g_settings.ssid, sizeof(g_settings.ssid));
    load_string(nvs, "password", g_settings.password,
                sizeof(g_settings.password));
    load_string(nvs, "host", g_settings.host, sizeof(g_settings.host));
    uint8_t brightness;
    if (nvs_get_u8(nvs, "brightness", &brightness) == ESP_OK &&
        brightness >= 1 && brightness <= BRIGHTNESS_LEVELS)
        g_settings.brightness = brightness;
    uint8_t value;
    if (nvs_get_u8(nvs, "sound_on", &value) == ESP_OK)
        g_settings.sound_on = value != 0;
    if (PANEL_HAS_BUZZER &&
        nvs_get_u8(nvs, "sound_speaker", &value) == ESP_OK)
        g_settings.sound_speaker = value != 0;
    if (nvs_get_u8(nvs, "sound_groups", &value) == ESP_OK)
        g_settings.sound_groups = (g_settings.sound_groups & 0xff00u) | value;
    if (nvs_get_u8(nvs, EXTRA_SOUNDS, &value) == ESP_OK)
        g_settings.sound_groups =
            (g_settings.sound_groups & 0xffu) | (uint16_t)(value << 8);
    if (nvs_get_u8(nvs, "upside_down", &value) == ESP_OK)
        g_settings.upside_down = value != 0;
    if (nvs_get_u8(nvs, "pages", &value) == ESP_OK)
        g_settings.pages = value != 0;
    if (nvs_get_u8(nvs, "keyboard", &value) == ESP_OK)
        g_settings.keyboard = value != 0;
    if (!g_settings.pages && !g_settings.keyboard) g_settings.pages = true;
    if (nvs_get_u8(nvs, "theme", &value) == ESP_OK && value < THEME_COUNT)
        g_settings.theme = value;
    char name[BT_NAME_CAPACITY];
    load_string(nvs, "bt_name", name, sizeof(name));
    if (name[0]) strcpy(g_settings.bt_name, name);
    size_t size = sizeof(g_settings.touch_map);
    g_settings.touch_calibrated =
        nvs_get_blob(nvs, "touch_map", g_settings.touch_map, &size) == ESP_OK &&
        size == sizeof(g_settings.touch_map);
    nvs_close(nvs);
}

void settings_save(void) {
    nvs_handle_t nvs;
    esp_err_t error = nvs_open(NAMESPACE, NVS_READWRITE, &nvs);
    if (error == ESP_OK) {
        error = nvs_set_str(nvs, "ssid", g_settings.ssid);
        if (error == ESP_OK)
            error = nvs_set_str(nvs, "password", g_settings.password);
        if (error == ESP_OK) error = nvs_set_str(nvs, "host", g_settings.host);
        if (error == ESP_OK)
            error = nvs_set_u8(nvs, "brightness", g_settings.brightness);
        if (error == ESP_OK)
            error = nvs_set_u8(nvs, "sound_on", g_settings.sound_on);
        if (error == ESP_OK)
            error = nvs_set_u8(nvs, "sound_speaker", g_settings.sound_speaker);
        if (error == ESP_OK)
            error = nvs_set_u8(nvs, "sound_groups",
                               g_settings.sound_groups & 0xffu);
        if (error == ESP_OK)
            error = nvs_set_u8(nvs, EXTRA_SOUNDS, g_settings.sound_groups >> 8);
        if (error == ESP_OK)
            error = nvs_set_u8(nvs, "upside_down", g_settings.upside_down);
        if (error == ESP_OK)
            error = nvs_set_u8(nvs, "pages", g_settings.pages);
        if (error == ESP_OK)
            error = nvs_set_u8(nvs, "keyboard", g_settings.keyboard);
        if (error == ESP_OK)
            error = nvs_set_u8(nvs, "theme", g_settings.theme);
        if (error == ESP_OK)
            error = nvs_set_str(nvs, "bt_name", g_settings.bt_name);
        if (error == ESP_OK && g_settings.touch_calibrated)
            error = nvs_set_blob(nvs, "touch_map", g_settings.touch_map,
                                 sizeof(g_settings.touch_map));
        if (error == ESP_OK) error = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (error != ESP_OK)
        ESP_LOGE(TAG, "Saving settings failed: %s", esp_err_to_name(error));
}
