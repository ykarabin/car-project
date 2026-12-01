#ifndef DISPLAY_UNIT_BACKLIGHT_CURVE_H
#define DISPLAY_UNIT_BACKLIGHT_CURVE_H

#include <stdint.h>

/* PWM duty for a brightness, 0..100 % of the full LED current, out of duty_max. Inverted: P16 ->
 * 10k -> 1uF -> 68k -> FB, and FB also sees the 3 ohm LED sense through 5.1k. With the AP3032's
 * 0.2 V feedback the current falls linearly with the filtered voltage and reaches zero near 3.26 V
 * of the 3.3 V GPIO. */
uint32_t backlight_duty(int pct, uint32_t duty_max);

#endif
