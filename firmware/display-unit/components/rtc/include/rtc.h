#ifndef DISPLAY_UNIT_RTC_H
#define DISPLAY_UNIT_RTC_H

#include <stdbool.h>

#include "esp_err.h"
#include "rtc_time.h"

/* Board clock: PCF85063 on the board I2C, holding local wall time. The RTC battery keeps it over
 * power-off; without one the chip flags the loss and the time stays unknown until set. Its
 * interrupts stay off: the INT line (GPIO6) may drive the backlight. */
esp_err_t rtc_start(void);         /* reads the chip and sets the system time from it */
bool rtc_now(rtc_time_t *t);       /* false while the time is unknown */
bool rtc_set(const rtc_time_t *t); /* the system time at once, then the chip; false if the chip did
                                      not take it */

#endif
