#include "pcf85063.h"

#include <stdbool.h>

#define SECONDS_OS 0x80U

static int from_bcd(uint8_t v, uint8_t mask)
{
    const uint8_t b = v & mask;
    return ((int)(uint8_t)(b >> 4U) * 10) + (int)(uint8_t)(b & 0x0FU);
}

static uint8_t to_bcd(int v)
{
    const unsigned int u = (unsigned int)v % 100U;
    return (uint8_t)(((u / 10U) << 4U) | (u % 10U));
}

pcf85063_time_t pcf85063_decode(const uint8_t regs[PCF85063_TIME_LEN], rtc_time_t *t)
{
    if ((regs[0] & SECONDS_OS) != 0U) {
        return PCF85063_POWER_LOST;
    }
    t->sec = from_bcd(regs[0], 0x7FU);
    t->min = from_bcd(regs[1], 0x7FU);
    t->hour = from_bcd(regs[2], 0x3FU);
    t->day = from_bcd(regs[3], 0x3FU);
    t->wday = from_bcd(regs[4], 0x07U);
    t->month = from_bcd(regs[5], 0x1FU);
    t->year = 2000 + from_bcd(regs[6], 0xFFU);
    const bool ok = (t->month >= 1) && (t->month <= 12) && (t->day >= 1) && (t->day <= 31) &&
                    (t->hour <= 23) && (t->min <= 59) && (t->sec <= 59);
    return ok ? PCF85063_TIME_OK : PCF85063_NO_DATE;
}

void pcf85063_encode(const rtc_time_t *t, uint8_t regs[PCF85063_TIME_LEN])
{
    regs[0] = to_bcd(t->sec); /* OS = 0 clears the power-loss flag */
    regs[1] = to_bcd(t->min);
    regs[2] = to_bcd(t->hour);
    regs[3] = to_bcd(t->day);
    regs[4] = (uint8_t)((unsigned int)t->wday & 0x07U);
    regs[5] = to_bcd(t->month);
    regs[6] = to_bcd(t->year);
}
