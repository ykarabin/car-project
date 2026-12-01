#undef NDEBUG
#include <assert.h>

#include "pcf85063.h"

static void test_decode(void)
{
    /* 2026-12-01 15:18:07, Tuesday */
    const uint8_t regs[PCF85063_TIME_LEN] = {0x07U, 0x18U, 0x15U, 0x01U, 0x02U, 0x12U, 0x26U};
    rtc_time_t t;
    assert(pcf85063_decode(regs, &t) == PCF85063_TIME_OK);
    assert(t.year == 2026 && t.month == 12 && t.day == 1);
    assert(t.hour == 15 && t.min == 18 && t.sec == 7 && t.wday == 2);
}

static void test_power_lost(void)
{
    const uint8_t regs[PCF85063_TIME_LEN] = {0x87U, 0x18U, 0x15U, 0x01U, 0x02U, 0x12U, 0x26U};
    rtc_time_t t;
    assert(pcf85063_decode(regs, &t) == PCF85063_POWER_LOST);
}

static void test_no_date(void)
{
    const uint8_t zero[PCF85063_TIME_LEN] = {0U}; /* month 0 after a reset */
    const uint8_t hour25[PCF85063_TIME_LEN] = {0x00U, 0x00U, 0x25U, 0x01U, 0x00U, 0x01U, 0x26U};
    rtc_time_t t;
    assert(pcf85063_decode(zero, &t) == PCF85063_NO_DATE);
    assert(pcf85063_decode(hour25, &t) == PCF85063_NO_DATE);
}

static void test_encode_round_trip(void)
{
    const rtc_time_t in = {
        .year = 2031, .month = 7, .day = 28, .hour = 23, .min = 59, .sec = 0, .wday = 1};
    uint8_t regs[PCF85063_TIME_LEN];
    pcf85063_encode(&in, regs);
    assert(regs[0] == 0x00U); /* the power-loss flag cleared */
    assert(regs[2] == 0x23U && regs[3] == 0x28U && regs[5] == 0x07U && regs[6] == 0x31U);
    rtc_time_t out;
    assert(pcf85063_decode(regs, &out) == PCF85063_TIME_OK);
    assert(out.year == in.year && out.month == in.month && out.day == in.day);
    assert(out.hour == in.hour && out.min == in.min && out.wday == in.wday);
}

int main(void)
{
    test_decode();
    test_power_lost();
    test_no_date();
    test_encode_round_trip();
    return 0;
}
