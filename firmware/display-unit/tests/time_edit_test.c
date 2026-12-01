#undef NDEBUG
#include <assert.h>

#include "time_edit.h"

static void test_days_in(void)
{
    assert(time_edit_days_in(1, 2026) == 31);
    assert(time_edit_days_in(2, 2026) == 28);
    assert(time_edit_days_in(2, 2028) == 29);
    assert(time_edit_days_in(2, 2100) == 28);
    assert(time_edit_days_in(2, 2000) == 29);
    assert(time_edit_days_in(4, 2026) == 30);
    assert(time_edit_days_in(13, 2026) == 31); /* out of range: no crash */
}

static void test_steps_wrap(void)
{
    rtc_time_t t = {.year = 2026, .month = 12, .day = 31, .hour = 23, .min = 59};
    time_edit_step(&t, TIME_MIN, 1);
    time_edit_step(&t, TIME_HOUR, 1);
    time_edit_step(&t, TIME_MONTH, 1);
    assert(t.min == 0 && t.hour == 0 && t.month == 1 && t.year == 2026); /* fields do not carry */
    time_edit_step(&t, TIME_DAY, 1);
    assert(t.day == 1);
    time_edit_step(&t, TIME_DAY, -1);
    assert(t.day == 31);
    time_edit_step(&t, TIME_MIN, -1);
    assert(t.min == 59);
}

static void test_day_fits_the_month(void)
{
    rtc_time_t t = {.year = 2026, .month = 1, .day = 31};
    time_edit_step(&t, TIME_MONTH, 1);
    assert(t.month == 2 && t.day == 28);
    t = (rtc_time_t){.year = 2028, .month = 2, .day = 29};
    time_edit_step(&t, TIME_YEAR, 1); /* 2029 is not a leap year */
    assert(t.year == 2029 && t.day == 28);
}

static void test_year_range(void)
{
    rtc_time_t t = {.year = TIME_YEAR_MAX, .month = 6, .day = 1};
    time_edit_step(&t, TIME_YEAR, 1);
    assert(t.year == TIME_YEAR_MAX);
    t.year = TIME_YEAR_MIN;
    time_edit_step(&t, TIME_YEAR, -1);
    assert(t.year == TIME_YEAR_MIN);
}

static void test_build_time(void)
{
    rtc_time_t t;
    time_edit_build(&t, "Dec  1 2026", "15:18:07");
    assert(t.year == 2026 && t.month == 12 && t.day == 1 && t.hour == 15 && t.min == 18);
    time_edit_build(&t, "Mar 23 2027", "09:05:00");
    assert(t.year == 2027 && t.month == 3 && t.day == 23 && t.hour == 9 && t.min == 5);
}

int main(void)
{
    test_days_in();
    test_steps_wrap();
    test_day_fits_the_month();
    test_year_range();
    test_build_time();
    return 0;
}
