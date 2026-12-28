#pragma once

#include <stdbool.h>
#include <stdint.h>

/* I2C peripherals of the panel: GT911 touch and the board controller. */

void panel_io_init(void);
/* Level 0 turns the backlight off, 1 to BRIGHTNESS_LEVELS sets brightness. */
void panel_backlight_set(uint8_t level);
/* On-board buzzer; false if the command was not accepted. */
bool panel_buzzer_set(bool on);
/* Power of the NS4168 speaker amplifier. */
bool panel_amplifier_set(bool on);
bool panel_touch_available(void);
/* True while a finger is on the screen; x and y are then screen pixels. */
bool panel_touch_read(int *x, int *y);
