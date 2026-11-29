#pragma once

#include <stdbool.h>

/* The light: an even blink without WiFi, a double blink in setup mode, on when
 * connected, with a short flicker for a telegram. */

/* Sets up the pin, light off. */
void status_led_init(void);

/* Once every UI_TICK_MS; `connected`: WiFi is up. */
void status_led_tick(bool connected);

/* A telegram arrived. Any task. */
void status_led_flicker(void);

/* From now on the light shows setup mode. */
void status_led_show_setup(void);
