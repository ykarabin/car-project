#include "rtc.h"

#include <stddef.h>
#include <sys/time.h>
/* cppcheck-suppress misra-c2012-21.10 ; ESP-IDF system time: mktime and localtime_r, only here */
#include <time.h>

#include "board.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "pcf85063.h"

#define TIMEOUT_MS 50

static const char *const RTC_TAG = "rtc";
static i2c_master_dev_handle_t s_rtc_dev;
static bool s_known;

static esp_err_t read_regs(uint8_t reg, uint8_t *buf, size_t n)
{
    return i2c_master_transmit_receive(s_rtc_dev, &reg, 1U, buf, n, TIMEOUT_MS);
}

static esp_err_t write_reg(uint8_t reg, uint8_t v)
{
    const uint8_t w[2] = {reg, v};
    return i2c_master_transmit(s_rtc_dev, w, sizeof w, TIMEOUT_MS);
}

/* clears the given bits of a register when any is set */
static esp_err_t clear_bits(uint8_t reg, uint8_t bits)
{
    uint8_t v = 0U;
    esp_err_t err = read_regs(reg, &v, 1U);
    if ((err == ESP_OK) && ((v & bits) != 0U)) {
        err = write_reg(reg, v & (uint8_t)~bits);
    }
    return err;
}

/* the system clock carries the wall time as it is: no TZ is set, so localtime is the same time */
static void set_system(const rtc_time_t *t)
{
    struct tm c = {
        .tm_year = t->year - 1900,
        .tm_mon = t->month - 1,
        .tm_mday = t->day,
        .tm_hour = t->hour,
        .tm_min = t->min,
        .tm_sec = t->sec,
    };
    const struct timeval tv = {.tv_sec = mktime(&c)};
    /* cppcheck-suppress misra-c2012-17.3 ; newlib declares it behind feature macros */
    (void)settimeofday(&tv, NULL);
    s_known = true;
}

esp_err_t rtc_start(void)
{
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = PCF85063_ADDR,
        .scl_speed_hz = 400000U,
    };
    esp_err_t err = i2c_master_bus_add_device(board_i2c_bus(), &cfg, &s_rtc_dev);
    if (err != ESP_OK) {
        s_rtc_dev = NULL;
        return err;
    }
    err = clear_bits(PCF85063_REG_CTRL2, PCF85063_CTRL2_IRQ);
    if (err == ESP_OK) {
        err = clear_bits(PCF85063_REG_TIMER_MODE, PCF85063_TIMER_IRQ);
    }
    uint8_t r[PCF85063_TIME_LEN];
    if (err == ESP_OK) {
        err = read_regs(PCF85063_REG_SECONDS, r, sizeof r);
    }
    if (err != ESP_OK) {
        return err;
    }
    rtc_time_t t;
    const pcf85063_time_t got = pcf85063_decode(r, &t);
    if (got == PCF85063_POWER_LOST) {
        ESP_LOGW(RTC_TAG, "power was lost (no RTC battery?): the clock waits to be set");
    } else if (got == PCF85063_NO_DATE) {
        ESP_LOGW(RTC_TAG, "the PCF85063 holds no valid date: the clock waits to be set");
    } else {
        set_system(&t);
        ESP_LOGI(RTC_TAG, "%04d-%02d-%02d %02d:%02d", t.year, t.month, t.day, t.hour, t.min);
    }
    return ESP_OK;
}

bool rtc_now(rtc_time_t *t)
{
    if (!s_known) {
        return false;
    }
    const time_t s = time(NULL);
    struct tm c;
    /* cppcheck-suppress misra-c2012-17.3 ; newlib declares it behind feature macros */
    (void)localtime_r(&s, &c);
    t->year = c.tm_year + 1900;
    t->month = c.tm_mon + 1;
    t->day = c.tm_mday;
    t->hour = c.tm_hour;
    t->min = c.tm_min;
    t->sec = c.tm_sec;
    t->wday = c.tm_wday;
    return true;
}

bool rtc_set(const rtc_time_t *t)
{
    set_system(t);
    rtc_time_t c;
    (void)rtc_now(&c); /* the same time with its weekday */
    if (s_rtc_dev == NULL) {
        return false;
    }
    uint8_t w[1U + PCF85063_TIME_LEN];
    w[0] = PCF85063_REG_SECONDS;
    pcf85063_encode(&c, &w[1]);
    uint8_t ctrl = 0U;
    esp_err_t err = read_regs(PCF85063_REG_CTRL1, &ctrl, 1U);
    if (err == ESP_OK) {
        err = write_reg(PCF85063_REG_CTRL1,
                        ctrl & (uint8_t)~(PCF85063_CTRL1_STOP | PCF85063_CTRL1_12H));
    }
    if (err == ESP_OK) {
        err = i2c_master_transmit(s_rtc_dev, w, sizeof w, TIMEOUT_MS);
    }
    if (err != ESP_OK) {
        ESP_LOGW(RTC_TAG, "the PCF85063 did not take the time: %s", esp_err_to_name(err));
        return false;
    }
    ESP_LOGI(RTC_TAG, "set %04d-%02d-%02d %02d:%02d", c.year, c.month, c.day, c.hour, c.min);
    return true;
}
