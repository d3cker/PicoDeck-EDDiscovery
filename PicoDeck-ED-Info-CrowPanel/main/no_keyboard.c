/* setup_ui.c is shared with the panel that is also a Bluetooth keyboard. This
 * firmware has none, so there is nothing to start or to rename. */
#include "bt_keyboard.h"
#include "settings.h"

bool bt_keyboard_started(void) { return g_settings.keyboard; }
void bt_keyboard_name_changed(void) {}
