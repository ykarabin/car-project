#include "rtc.h"

#include <sys/time.h>

#include "board.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

#define PCF85063_ADDR 0x51
#define REG_CTRL1     0x00
#define REG_CTRL2     0x01
#define REG_TIMER_MODE 0x11
#define CTRL2_IRQ     0xF8   /* AIE, AF, MI, HMI, TF: alarm, minute and timer interrupts and their flags */
#define TIMER_IRQ     0x06   /* TE, TIE */
#define REG_SECONDS   0x04
#define CTRL1_STOP    0x20
#define CTRL1_12H     0x02
#define SECONDS_OS    0x80   /* the oscillator stopped: power was lost and the time is wrong */
#define TIMEOUT_MS    50

static const char *TAG = "rtc";
static i2c_master_dev_handle_t s_dev;
static bool s_known;

static int from_bcd(uint8_t v, uint8_t mask)
{
    v &= mask;
    return (int)(v >> 4) * 10 + (int)(v & 0x0FU);
}

static uint8_t to_bcd(int v)
{
    return (uint8_t)(((v / 10) << 4) | (v % 10));
}

static esp_err_t read_regs(uint8_t reg, uint8_t *buf, size_t n)
{
    return i2c_master_transmit_receive(s_dev, &reg, 1, buf, n, TIMEOUT_MS);
}

/* the INT line is GPIO6, which may drive the backlight: the chip must never pull it */
static void irq_off(void)
{
    uint8_t v;
    if (read_regs(REG_CTRL2, &v, 1) == ESP_OK && (v & CTRL2_IRQ)) {
        const uint8_t w[2] = {REG_CTRL2, (uint8_t)(v & ~CTRL2_IRQ)};
        i2c_master_transmit(s_dev, w, sizeof w, TIMEOUT_MS);
    }
    if (read_regs(REG_TIMER_MODE, &v, 1) == ESP_OK && (v & TIMER_IRQ)) {
        const uint8_t w[2] = {REG_TIMER_MODE, (uint8_t)(v & ~TIMER_IRQ)};
        i2c_master_transmit(s_dev, w, sizeof w, TIMEOUT_MS);
    }
}

static void set_system(time_t s)
{
    const struct timeval tv = {.tv_sec = s};
    settimeofday(&tv, NULL);
    s_known = true;
}

void rtc_start(void)
{
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = PCF85063_ADDR,
        .scl_speed_hz = 400000,
    };
    uint8_t r[7];
    if (i2c_master_bus_add_device(board_i2c_bus(), &cfg, &s_dev) != ESP_OK) {
        s_dev = NULL;
        ESP_LOGW(TAG, "cannot add the PCF85063 to the I2C bus");
        return;
    }
    if (read_regs(REG_SECONDS, r, sizeof r) != ESP_OK) {
        ESP_LOGW(TAG, "no answer from the PCF85063: the clock waits to be set");
        return;
    }
    irq_off();
    if (r[0] & SECONDS_OS) {
        ESP_LOGW(TAG, "power was lost (no RTC battery?): the clock waits to be set");
        return;
    }
    struct tm t = {
        .tm_sec = from_bcd(r[0], 0x7F),
        .tm_min = from_bcd(r[1], 0x7F),
        .tm_hour = from_bcd(r[2], 0x3F),
        .tm_mday = from_bcd(r[3], 0x3F),
        .tm_mon = from_bcd(r[5], 0x1F) - 1,
        .tm_year = from_bcd(r[6], 0xFF) + 100,
    };
    if (t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1 || t.tm_hour > 23 || t.tm_min > 59) {
        ESP_LOGW(TAG, "the PCF85063 holds no valid date: the clock waits to be set");
        return;
    }
    set_system(mktime(&t));   /* no TZ is set, so the system clock carries the wall time as it is */
    ESP_LOGI(TAG, "%04d-%02d-%02d %02d:%02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
}

bool rtc_now(struct tm *t)
{
    if (!s_known) return false;
    const time_t s = time(NULL);
    localtime_r(&s, t);
    return true;
}

bool rtc_set(const struct tm *t)
{
    struct tm c = *t;
    c.tm_isdst = 0;
    set_system(mktime(&c));   /* also fills in the weekday */
    if (s_dev == NULL) return false;
    uint8_t ctrl;
    if (read_regs(REG_CTRL1, &ctrl, 1) != ESP_OK) return false;
    const uint8_t c1[2] = {REG_CTRL1, (uint8_t)(ctrl & ~(CTRL1_STOP | CTRL1_12H))};
    /* writing the seconds with OS = 0 also clears the power-loss flag */
    const uint8_t w[8] = {REG_SECONDS, to_bcd(c.tm_sec), to_bcd(c.tm_min), to_bcd(c.tm_hour), to_bcd(c.tm_mday),
                          (uint8_t)c.tm_wday, to_bcd(c.tm_mon + 1), to_bcd(c.tm_year % 100)};
    if (i2c_master_transmit(s_dev, c1, sizeof c1, TIMEOUT_MS) != ESP_OK ||
        i2c_master_transmit(s_dev, w, sizeof w, TIMEOUT_MS) != ESP_OK) {
        ESP_LOGW(TAG, "the PCF85063 did not take the time");
        return false;
    }
    ESP_LOGI(TAG, "set %04d-%02d-%02d %02d:%02d", c.tm_year + 1900, c.tm_mon + 1, c.tm_mday, c.tm_hour, c.tm_min);
    return true;
}
