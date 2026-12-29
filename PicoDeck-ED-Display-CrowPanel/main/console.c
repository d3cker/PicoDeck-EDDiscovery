#include "console.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "display.h"
#include "driver/uart.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifndef CONSOLE_LINE_CAPACITY
#define CONSOLE_LINE_CAPACITY 8192
#endif
#define UART_BUFFER_SIZE 16384

static char s_line[CONSOLE_LINE_CAPACITY];
static size_t s_length;
static bool s_overflow;

void console_init(void) {
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, UART_BUFFER_SIZE, 0, 0,
                                        NULL, 0));
}

static bool parse_line(console_event_t *event) {
    if (strcmp(s_line, "shot") == 0) {
        event->command = CONSOLE_SHOT;
    } else if (strcmp(s_line, "heap") == 0) {
        event->command = CONSOLE_HEAP;
    } else if (strcmp(s_line, "bt") == 0) {
        event->command = CONSOLE_BT;
    } else if (strcmp(s_line, "btdrop") == 0) {
        event->command = CONSOLE_BT_DROP;
    } else if (sscanf(s_line, "key %d", &event->x) == 1) {
        event->command = CONSOLE_KEY;
    } else if (sscanf(s_line, "tap %d %d", &event->x, &event->y) == 2) {
        event->command = CONSOLE_TAP;
    } else if (sscanf(s_line, "sound %d", &event->x) == 1) {
        event->command = CONSOLE_SOUND;
    } else if (sscanf(s_line, "click %d", &event->x) == 1) {
        event->command = CONSOLE_CLICK;
    } else if (strncmp(s_line, "json ", 5) == 0) {
        event->command = CONSOLE_JSON;
        event->json = s_line + 5;
        event->json_length = strlen(event->json);
    } else {
        return false;
    }
    return true;
}

bool console_poll(console_event_t *event) {
    memset(event, 0, sizeof(*event));
    char c;
    while (uart_read_bytes(UART_NUM_0, &c, 1, 0) == 1) {
        if (c == '\n' || c == '\r') {
            bool complete = s_length && !s_overflow;
            s_line[s_length] = 0;
            s_length = 0;
            s_overflow = false;
            if (complete && parse_line(event)) return true;
        } else if (s_length + 1 < sizeof(s_line)) {
            s_line[s_length++] = c;
        } else {
            s_overflow = true;
        }
    }
    return false;
}

/* Run-length coded frame: "#S <row> <hex color>*<count> ..." per row, with
 * identical rows sent as "#R <row>". */
void console_dump_screen(void) {
    static char line[LCD_WIDTH * 9 + 16];
    const uint16_t *frame = display_front_buffer();
    printf("\n#BEGIN %d %d\n", LCD_WIDTH, LCD_HEIGHT);
    for (int y = 0; y < LCD_HEIGHT; ++y) {
        /* Takes several seconds; let the idle task feed its watchdog. */
        if (y % 4 == 0) vTaskDelay(2);
        const uint16_t *row = frame + y * LCD_WIDTH;
        if (y && memcmp(row, row - LCD_WIDTH, LCD_WIDTH * 2) == 0) {
            printf("#R %d\n", y);
            continue;
        }
        int length = snprintf(line, sizeof(line), "#S %d", y);
        for (int x = 0; x < LCD_WIDTH;) {
            int end = x + 1;
            while (end < LCD_WIDTH && row[end] == row[x]) ++end;
            length += snprintf(line + length, sizeof(line) - length, " %x*%d",
                               row[x], end - x);
            x = end;
        }
        puts(line);
    }
    printf("#END\n");
}
