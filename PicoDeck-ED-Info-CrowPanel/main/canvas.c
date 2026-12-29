#include "canvas.h"

#include "board.h"
#include "display.h"
#include "esp_async_memcpy.h"
#include "esp_cache.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "fx.h"
#include "gfx.h"

#define STRIP_PIXELS (LCD_WIDTH * CANVAS_STRIP_HEIGHT)
#define STRIP_BYTES (STRIP_PIXELS * sizeof(uint16_t))
_Static_assert(LCD_HEIGHT % CANVAS_STRIP_HEIGHT == 0, "strips must fit");
_Static_assert(CANVAS_STRIP_HEIGHT % 2 == 0, "fx.c draws 2x2 blocks");

static async_memcpy_handle_t s_copier;
static uint16_t *s_strips[2];
static SemaphoreHandle_t s_free[2];

static bool IRAM_ATTR on_copied(async_memcpy_handle_t copier,
                                async_memcpy_event_t *event, void *context) {
    (void)copier;
    (void)event;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)context, &woken);
    return woken == pdTRUE;
}

void canvas_init(void) {
    async_memcpy_config_t config = ASYNC_MEMCPY_DEFAULT_CONFIG();
    config.backlog = 4;
    config.dma_burst_size = 64;
    ESP_ERROR_CHECK(esp_async_memcpy_install(&config, &s_copier));
    for (int i = 0; i < 2; ++i) {
        s_strips[i] = heap_caps_aligned_alloc(
            64, STRIP_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
        s_free[i] = xSemaphoreCreateBinary();
        ESP_ERROR_CHECK(s_strips[i] && s_free[i] ? ESP_OK : ESP_ERR_NO_MEM);
        xSemaphoreGive(s_free[i]);
    }
}

static void reverse(uint16_t *pixels) {
    /* Two pixels at a time */
    uint32_t *low = (uint32_t *)pixels;
    uint32_t *high = low + STRIP_PIXELS / 2 - 1;
    while (low < high) {
        uint32_t first = *low, last = *high;
        *low++ = last << 16 | last >> 16;
        *high-- = first << 16 | first >> 16;
    }
}

void canvas_show(void (*draw)(void *context), void *context,
                 bool upside_down) {
    uint16_t *frame = display_back_buffer();
    for (int top = 0, i = 0; top < LCD_HEIGHT;
         top += CANVAS_STRIP_HEIGHT, i ^= 1) {
        uint16_t *strip = s_strips[i];
        xSemaphoreTake(s_free[i], portMAX_DELAY);
        gfx_begin_strip(strip, top, top + CANVAS_STRIP_HEIGHT);
        fx_begin(strip, top, top + CANVAS_STRIP_HEIGHT);
        draw(context);
        int row = top;
        if (upside_down) {
            reverse(strip);
            row = LCD_HEIGHT - CANVAS_STRIP_HEIGHT - top;
        }
        ESP_ERROR_CHECK(esp_async_memcpy(s_copier, frame + row * LCD_WIDTH,
                                         strip, STRIP_BYTES, on_copied,
                                         s_free[i]));
    }
    for (int i = 0; i < 2; ++i) {
        xSemaphoreTake(s_free[i], portMAX_DELAY);
        xSemaphoreGive(s_free[i]);
    }
    /* The LCD driver reads the frame through the cache. */
    ESP_ERROR_CHECK(esp_cache_msync(frame,
                                    LCD_WIDTH * LCD_HEIGHT * sizeof(uint16_t),
                                    ESP_CACHE_MSYNC_FLAG_DIR_M2C));
    display_flip();
}
