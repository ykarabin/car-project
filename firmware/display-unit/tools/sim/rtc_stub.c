/* simulator stand-in for components/rtc: a fixed wall clock that runs with the simulated time */
#include <time.h>

#include "esp_timer.h"
#include "rtc.h"

bool sim_rtc_known = true;
static rtc_time_t s_set = {.year = 2026, .month = 12, .day = 1, .hour = 9, .min = 41};
static int64_t s_at;

esp_err_t rtc_start(void)
{
    return ESP_OK;
}

bool rtc_now(rtc_time_t *t)
{
    if (!sim_rtc_known) {
        return false;
    }
    struct tm c = {.tm_year = s_set.year - 1900, .tm_mon = s_set.month - 1, .tm_mday = s_set.day,
                   .tm_hour = s_set.hour, .tm_min = s_set.min, .tm_sec = s_set.sec};
    const time_t s = timegm(&c) + (time_t)((esp_timer_get_time() - s_at) / 1000000);
    gmtime_r(&s, &c);
    *t = (rtc_time_t){.year = c.tm_year + 1900, .month = c.tm_mon + 1, .day = c.tm_mday,
                      .hour = c.tm_hour, .min = c.tm_min, .sec = c.tm_sec, .wday = c.tm_wday};
    return true;
}

bool rtc_set(const rtc_time_t *t)
{
    s_set = *t;
    s_at = esp_timer_get_time();
    sim_rtc_known = true;
    return true;
}
