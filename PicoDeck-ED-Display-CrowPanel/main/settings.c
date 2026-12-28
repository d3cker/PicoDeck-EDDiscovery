#include "settings.h"

#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "settings";
static const char *NAMESPACE = "picodeck";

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
    g_settings.sound_on = true;
    g_settings.sound_groups = ((1u << SOUND_GROUP_COUNT) - 1u) &
                              ~(1u << SOUND_GROUP_SHIELDS);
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
    if (nvs_get_u8(nvs, "sound_speaker", &value) == ESP_OK)
        g_settings.sound_speaker = value != 0;
    if (nvs_get_u8(nvs, "sound_groups", &value) == ESP_OK)
        g_settings.sound_groups = value;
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
            error = nvs_set_u8(nvs, "sound_groups", g_settings.sound_groups);
        if (error == ESP_OK) error = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (error != ESP_OK)
        ESP_LOGE(TAG, "Saving settings failed: %s", esp_err_to_name(error));
}
