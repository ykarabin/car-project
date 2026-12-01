#include "veml7700.h"

#define GAIN_2 0x0800U    /* ALS_GAIN bits 12:11 = 01 */
#define GAIN_1_8 0x1000U  /* 10 */
#define LUX_DARK 0.0336f  /* lx per count: gain 2, 100 ms */
#define LUX_DAY 0.5376f   /* gain 1/8, 100 ms */
#define UP_COUNTS 50000U  /* about 1 680 lx */
#define DOWN_COUNTS 2000U /* about 1 075 lx */

uint16_t veml7700_conf(veml7700_range_t range)
{
    /* integration time 100 ms (bits 9:6 = 0000), no interrupt, powered on */
    return (range == VEML7700_DARK) ? (uint16_t)GAIN_2 : (uint16_t)GAIN_1_8;
}

float veml7700_lux(uint16_t counts, veml7700_range_t range)
{
    const float x =
        (range == VEML7700_DARK) ? ((float)counts * LUX_DARK) : ((float)counts * LUX_DAY);
    float lux = x;
    if (range == VEML7700_DAY) {
        /* the datasheet's correction for the non-linear top of the low-gain range */
        const float x2 = x * x;
        lux = (((6.0135e-13f * x2) * x2) - ((9.3924e-9f * x2) * x)) + (8.1488e-5f * x2) +
              (1.0023f * x);
    }
    return lux;
}

veml7700_range_t veml7700_next_range(uint16_t counts, veml7700_range_t range)
{
    veml7700_range_t next = range;
    if ((range == VEML7700_DARK) && (counts > UP_COUNTS)) {
        next = VEML7700_DAY;
    } else if ((range == VEML7700_DAY) && (counts < DOWN_COUNTS)) {
        next = VEML7700_DARK;
    } else {
        /* stays */
    }
    return next;
}
