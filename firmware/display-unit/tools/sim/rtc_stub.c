/* simulator stand-in for main/rtc.c: a fixed wall clock that runs with the simulated time */
#include "esp_timer.h"
#include "rtc.h"

bool sim_rtc_known = true;
static struct tm s_set = {.tm_year = 126, .tm_mon = 11, .tm_mday = 1, .tm_hour = 9, .tm_min = 41};
static int64_t s_at;

void rtc_start(void) {}

bool rtc_now(struct tm *t)
{
    if (!sim_rtc_known) return false;
    struct tm c = s_set;
    const time_t s = timegm(&c) + (time_t)((esp_timer_get_time() - s_at) / 1000000);
    gmtime_r(&s, t);
    return true;
}

bool rtc_set(const struct tm *t)
{
    s_set = *t;
    s_at = esp_timer_get_time();
    sim_rtc_known = true;
    return true;
}
