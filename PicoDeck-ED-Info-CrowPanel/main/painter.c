#include "painter.h"

#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static SemaphoreHandle_t s_lock;
static TaskHandle_t s_task;
/* One globe is on the screen while the other one is painted. */
static globe_t *s_globes[2];
static uint32_t s_keys[2];
static int s_shown;
static bool s_painting;
static uint32_t s_wanted;
static globe_style_t s_style;

static void painter_task(void *context) {
    (void)context;
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        while (true) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            int target = 1 - s_shown;
            uint32_t key = s_wanted;
            globe_style_t style = s_style;
            bool needed = key && s_keys[0] != key && s_keys[1] != key;
            if (needed) {
                s_keys[target] = 0;
                s_painting = true;
            }
            xSemaphoreGive(s_lock);
            if (!needed) break;
            globe_build(s_globes[target], &style);
            xSemaphoreTake(s_lock, portMAX_DELAY);
            s_keys[target] = key;
            s_painting = false;
            xSemaphoreGive(s_lock);
        }
    }
}

void painter_init(void) {
    s_lock = xSemaphoreCreateMutex();
    for (int i = 0; i < 2; ++i) s_globes[i] = globe_create();
    /* Next to Wi-Fi, which has a higher priority. */
    xTaskCreatePinnedToCore(painter_task, "painter", 8192, NULL, 2, &s_task, 0);
}

void painter_request(uint32_t key, const globe_style_t *style) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_wanted = key;
    s_style = *style;
    xSemaphoreGive(s_lock);
    xTaskNotifyGive(s_task);
}

const globe_t *painter_get(uint32_t key) {
    const globe_t *globe = NULL;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < 2; ++i) {
        if (s_keys[i] != key) continue;
        /* While the painter works, its target must not change. */
        if (i != s_shown && s_painting) break;
        s_shown = i;
        globe = s_globes[i];
    }
    xSemaphoreGive(s_lock);
    return globe;
}
