#pragma once
/* Board clock: PCF85063 on the board I2C, holding local wall time. The RTC battery keeps it over power-off;
 * without one the chip flags the loss and the time stays unknown until set. */
#include <stdbool.h>
#include <time.h>

void rtc_start(void);                /* reads the chip and sets the system time from it */
bool rtc_now(struct tm *t);          /* local time; false while it is unknown */
bool rtc_set(const struct tm *t);    /* the system time at once, then the chip; false if the chip did not take it */
