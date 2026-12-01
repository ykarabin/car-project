#undef NDEBUG
#include <assert.h>

#include "backlight_curve.h"

int main(void)
{
    assert(backlight_duty(100, 1023U) == 0U); /* full brightness: no duty */
    assert(backlight_duty(150, 1023U) == 0U);
    const uint32_t dark = backlight_duty(0, 1023U);
    assert(dark > 1000U && dark < 1023U); /* about 3.26 V of 3.3 V */
    assert(backlight_duty(-5, 1023U) == dark);
    uint32_t last = dark;
    for (int pct = 1; pct <= 100; pct++) { /* brighter means less duty, step by step */
        const uint32_t d = backlight_duty(pct, 1023U);
        assert(d <= last);
        last = d;
    }
    assert(backlight_duty(30, 1023U) > 650U && backlight_duty(30, 1023U) < 750U);
    return 0;
}
