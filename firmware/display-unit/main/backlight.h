#pragma once
/* Panel backlight dimming: PWM into the AP3032 feedback through pad P16 "PWM" (a wire from a free GPIO,
 * see Kconfig). Without the wire the UI dims with a black veil instead. */
#include <stdbool.h>

void backlight_start(void);
bool backlight_ok(void);        /* the backlight itself follows the brightness */
void backlight_set(int pct);    /* 0..100 % of the full current */
