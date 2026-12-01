#ifndef DISPLAY_UNIT_RTC_TIME_H
#define DISPLAY_UNIT_RTC_TIME_H

/* Local wall time as the board clock keeps it: no time zone, no daylight saving. */
typedef struct {
    int year;  /* 2000..2099 */
    int month; /* 1..12 */
    int day;   /* 1..31 */
    int hour;
    int min;
    int sec;
    int wday; /* 0 = Sunday */
} rtc_time_t;

#endif
