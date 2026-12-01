#ifndef DISPLAY_UNIT_BACKLIGHT_H
#define DISPLAY_UNIT_BACKLIGHT_H

#include <stdbool.h>

#include "esp_err.h"

/* Panel backlight dimming: PWM into the AP3032 feedback through pad P16 "PWM" (a wire from a free
 * GPIO, see Kconfig). Without the wire the UI dims with a black veil instead. */
esp_err_t backlight_start(void); /* ESP_ERR_NOT_SUPPORTED when no GPIO is set */
bool backlight_ok(void);         /* the backlight itself follows the brightness */
void backlight_set(int pct);     /* 0..100 % of the full current */

#endif
