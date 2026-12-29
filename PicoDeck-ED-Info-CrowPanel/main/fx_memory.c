#include "fx_memory.h"

#include <stdlib.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* Wi-Fi and the drivers need the rest of the internal memory. */
#define KEEP_INTERNAL (90 * 1024)

void *fx_allocate(size_t size, bool fast) {
    void *memory = NULL;
    if (fast && heap_caps_get_free_size(MALLOC_CAP_INTERNAL) >
                    size + KEEP_INTERNAL)
        memory = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!memory) memory = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    if (!memory) {
        ESP_LOGE("memory", "No room for %u bytes", (unsigned)size);
        abort();
    }
    return memory;
}

void fx_pause(void) { vTaskDelay(1); }
