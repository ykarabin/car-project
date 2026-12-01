#ifndef DISPLAY_UNIT_TIME_EDIT_H
#define DISPLAY_UNIT_TIME_EDIT_H

#include "rtc_time.h"

/* The fields of Settings -> Час, stepped with + and −. */
typedef enum { TIME_HOUR, TIME_MIN, TIME_DAY, TIME_MONTH, TIME_YEAR, TIME_FIELDS } time_field_t;

#define TIME_YEAR_MIN 2024
#define TIME_YEAR_MAX 2099

/* hours, minutes, days and months wrap around, the year stops at its range; the day always fits
 * the month (31 January -> February gives the 28th or 29th) */
void time_edit_step(rtc_time_t *t, time_field_t field, int dir);
int time_edit_days_in(int month, int year); /* month 1..12 */

/* the time from the compiler's __DATE__ ("Dec  1 2026") and __TIME__ ("15:18:00"): a close start
 * when the clock was never set, and the firmware date */
void time_edit_build(rtc_time_t *t, const char *date, const char *time_of_day);

#endif
