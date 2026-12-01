#include "time_edit.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

static int wrap(int v, int lo, int hi)
{
    int r = v;
    if (v < lo) {
        r = hi;
    } else if (v > hi) {
        r = lo;
    } else {
        /* in range */
    }
    return r;
}

int time_edit_days_in(int month, int year)
{
    static const int DAYS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (((year % 4) == 0) && ((year % 100) != 0)) || ((year % 400) == 0);
    int days = 31;
    if ((month >= 1) && (month <= 12)) {
        days = DAYS[month - 1];
        if ((month == 2) && leap) {
            days = 29;
        }
    }
    return days;
}

void time_edit_step(rtc_time_t *t, time_field_t field, int dir)
{
    const int d = (dir > 0) ? 1 : -1;
    switch (field) {
    case TIME_HOUR: t->hour = wrap(t->hour + d, 0, 23); break;
    case TIME_MIN: t->min = wrap(t->min + d, 0, 59); break;
    case TIME_DAY: t->day = wrap(t->day + d, 1, time_edit_days_in(t->month, t->year)); break;
    case TIME_MONTH: t->month = wrap(t->month + d, 1, 12); break;
    default: {
        int y = t->year + d;
        if (y < TIME_YEAR_MIN) {
            y = TIME_YEAR_MIN;
        }
        if (y > TIME_YEAR_MAX) {
            y = TIME_YEAR_MAX;
        }
        t->year = y;
        break;
    }
    }
    const int last = time_edit_days_in(t->month, t->year);
    if (t->day > last) {
        t->day = last;
    }
}

/* the number in s[from .. from + n); a leading space counts as nothing ("Dec  1") */
static int digits(const char *s, size_t from, size_t n)
{
    int v = 0;
    for (size_t i = from; i < (from + n); i++) {
        const char c = s[i];
        if ((c >= '0') && (c <= '9')) {
            v = (v * 10) + ((int)c - (int)'0');
        }
    }
    return v;
}

void time_edit_build(rtc_time_t *t, const char *date, const char *time_of_day)
{
    static const char MONTHS[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    (void)memset(t, 0, sizeof *t);
    t->month = 1;
    for (int m = 0; m < 12; m++) {
        if (strncmp(&MONTHS[m * 3], date, 3U) == 0) {
            t->month = m + 1;
        }
    }
    t->day = digits(date, 4U, 2U);
    t->year = digits(date, 7U, 4U);
    t->hour = digits(time_of_day, 0U, 2U);
    t->min = digits(time_of_day, 3U, 2U);
}
