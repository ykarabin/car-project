#include "sensors.h"

#include <stddef.h>
#include <string.h>

#include "bme280.h"
#include "board.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "veml7700.h"

#define I2C_HZ 400000U
#define TIMEOUT_MS 50
#define PERIOD_MS 1000U
#define MEASURE_MS 12U /* forced mode with x1 oversampling: under 10 ms */
#define FAILS_OFF 3U   /* missed readings before a sensor counts as gone */

static const char *const SENSORS_TAG = "sensors";
static SemaphoreHandle_t s_sensors_lock;
static sensors_t s_shown; /* written by the task, guarded by s_sensors_lock */

typedef struct {
    i2c_master_dev_handle_t dev;
    bool found;
    bool logged; /* the first reading since found is in the log */
    uint32_t fails;
} sensor_dev_t;

static esp_err_t sensor_read(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *buf, size_t n)
{
    return i2c_master_transmit_receive(dev, &reg, 1U, buf, n, TIMEOUT_MS);
}

static esp_err_t sensor_write(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t v)
{
    const uint8_t w[2] = {reg, v};
    return i2c_master_transmit(dev, w, sizeof w, TIMEOUT_MS);
}

static esp_err_t add_device(uint16_t addr, sensor_dev_t *s)
{
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = I2C_HZ,
    };
    return i2c_master_bus_add_device(board_i2c_bus(), &cfg, &s->dev);
}

/* a reading that failed: a sensor is gone after a few in a row */
static bool missed(sensor_dev_t *s)
{
    if (s->fails < FAILS_OFF) {
        s->fails++;
    }
    if ((s->fails >= FAILS_OFF) && s->found) {
        s->found = false;
        return true; /* just lost */
    }
    return false;
}

/* ---- BME280 ---- */
static bme280_calib_t s_calib;

static bool bme280_init(const sensor_dev_t *s)
{
    uint8_t id = 0U;
    uint8_t tp[BME280_CALIB_TP_LEN];
    uint8_t h[BME280_CALIB_H_LEN];
    bool ok = (sensor_read(s->dev, BME280_REG_ID, &id, 1U) == ESP_OK) && (id == BME280_ID);
    ok = ok && (sensor_read(s->dev, BME280_REG_CALIB_TP, tp, sizeof tp) == ESP_OK);
    ok = ok && (sensor_read(s->dev, BME280_REG_CALIB_H, h, sizeof h) == ESP_OK);
    if (ok) {
        bme280_parse_calib(tp, h, &s_calib);
    }
    return ok;
}

static bool bme280_read(const sensor_dev_t *s, bme280_reading_t *r)
{
    /* humidity oversampling only takes effect with the next write to ctrl_meas */
    bool ok = sensor_write(s->dev, BME280_REG_CTRL_HUM, BME280_HUM_X1) == ESP_OK;
    ok = ok && (sensor_write(s->dev, BME280_REG_CTRL_MEAS, BME280_FORCED_X1) == ESP_OK);
    if (ok) {
        vTaskDelay(pdMS_TO_TICKS(MEASURE_MS));
    }
    uint8_t status = BME280_STATUS_MEASURING;
    ok = ok && (sensor_read(s->dev, BME280_REG_STATUS, &status, 1U) == ESP_OK);
    ok = ok && ((status & BME280_STATUS_MEASURING) == 0U);
    uint8_t data[BME280_DATA_LEN];
    ok = ok && (sensor_read(s->dev, BME280_REG_DATA, data, sizeof data) == ESP_OK);
    return ok && bme280_compensate(&s_calib, data, r);
}

static void env_step(sensor_dev_t *s, sensors_t *out)
{
    if (!s->found) {
        s->found = bme280_init(s);
        if (s->found) {
            s->fails = 0U;
            s->logged = false;
            ESP_LOGI(SENSORS_TAG, "BME280 at 0x%02x", (unsigned int)CONFIG_DASH_BME280_ADDR);
        }
    }
    bme280_reading_t r;
    if (s->found && bme280_read(s, &r)) {
        s->fails = 0U;
        out->env_ok = true;
        out->temp_c = r.temp_c;
        out->humidity = r.humidity;
        out->pressure_hpa = r.pressure_hpa;
        if (!s->logged) {
            s->logged = true;
            ESP_LOGI(SENSORS_TAG, "BME280: %.1f C, %.0f %%, %.0f hPa", (double)r.temp_c,
                     (double)r.humidity, (double)r.pressure_hpa);
        }
    } else {
        if (missed(s)) {
            ESP_LOGW(SENSORS_TAG, "BME280 stopped answering");
        }
        if (!s->found) {
            out->env_ok = false; /* one miss alone keeps the last reading */
        }
    }
}

/* ---- VEML7700 ---- */

static bool veml7700_configure(const sensor_dev_t *s, veml7700_range_t range)
{
    const uint16_t conf = veml7700_conf(range);
    const uint8_t w[3] = {VEML7700_REG_CONF, (uint8_t)(conf & 0xFFU), (uint8_t)(conf >> 8U)};
    return i2c_master_transmit(s->dev, w, sizeof w, TIMEOUT_MS) == ESP_OK;
}

static void light_step(sensor_dev_t *s, sensors_t *out)
{
    static veml7700_range_t s_range = VEML7700_DARK;
    if (!s->found) {
        s_range = VEML7700_DARK;
        s->found = veml7700_configure(s, s_range);
        if (s->found) {
            s->fails = 0U;
            s->logged = false;
            ESP_LOGI(SENSORS_TAG, "VEML7700 at 0x%02x", (unsigned int)VEML7700_ADDR);
            return; /* the first reading comes after one integration time */
        }
    }
    uint8_t b[2];
    if (s->found && (sensor_read(s->dev, VEML7700_REG_ALS, b, sizeof b) == ESP_OK)) {
        s->fails = 0U;
        const uint16_t counts = (uint16_t)((uint16_t)b[0] | (uint16_t)((uint16_t)b[1] << 8U));
        out->light_ok = true;
        out->lux = veml7700_lux(counts, s_range);
        if (!s->logged) {
            s->logged = true;
            ESP_LOGI(SENSORS_TAG, "VEML7700: %.1f lx", (double)out->lux);
        }
        const veml7700_range_t next = veml7700_next_range(counts, s_range);
        if ((next != s_range) && veml7700_configure(s, next)) {
            s_range = next;
        }
    } else {
        if (missed(s)) {
            ESP_LOGW(SENSORS_TAG, "VEML7700 stopped answering");
        }
        if (!s->found) {
            out->light_ok = false; /* one miss alone keeps the last reading */
        }
    }
}

static void sensors_task(void *arg)
{
    (void)arg;
    static sensor_dev_t env;
    static sensor_dev_t light;
    sensors_t now = {0};
    uint32_t env_due = 0U;
    const bool have_env = add_device((uint16_t)CONFIG_DASH_BME280_ADDR, &env) == ESP_OK;
    const bool have_light = add_device((uint16_t)VEML7700_ADDR, &light) == ESP_OK;
    for (;;) {
        if (have_light) {
            light_step(&light, &now);
        }
        if (have_env && (env_due == 0U)) {
            env_step(&env, &now);
            env_due = ((uint32_t)CONFIG_DASH_ENV_PERIOD_S * 1000U) / PERIOD_MS;
        }
        if (env_due > 0U) {
            env_due--;
        }
        (void)xSemaphoreTake(s_sensors_lock, portMAX_DELAY);
        s_shown = now;
        (void)xSemaphoreGive(s_sensors_lock);
        vTaskDelay(pdMS_TO_TICKS(PERIOD_MS));
    }
}

esp_err_t sensors_start(void)
{
    s_sensors_lock = xSemaphoreCreateMutex();
    if (s_sensors_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }
    return (xTaskCreate(sensors_task, "sensors", 3072U, NULL, 2U, NULL) == pdPASS) ? ESP_OK :
                                                                                     ESP_ERR_NO_MEM;
}

void sensors_get(sensors_t *out)
{
    if (s_sensors_lock == NULL) {
        (void)memset(out, 0, sizeof *out);
        return;
    }
    (void)xSemaphoreTake(s_sensors_lock, portMAX_DELAY);
    *out = s_shown;
    (void)xSemaphoreGive(s_sensors_lock);
}
