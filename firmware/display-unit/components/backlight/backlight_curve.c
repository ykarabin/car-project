#include "backlight_curve.h"

#define DARK_MV 3260U
#define IO_MV 3300U

uint32_t backlight_duty(int pct, uint32_t duty_max)
{
    uint32_t p = 100U;
    if (pct < 0) {
        p = 0U;
    } else if (pct < 100) {
        p = (uint32_t)pct;
    } else {
        /* full brightness */
    }
    const uint32_t mv = ((100U - p) * DARK_MV) / 100U;
    return ((mv * duty_max) + (IO_MV / 2U)) / IO_MV;
}
