#ifndef DISPLAY_UNIT_SENSORS_H
#define DISPLAY_UNIT_SENSORS_H

#include <stdbool.h>

#include "esp_err.h"

/* The sensors on the display's I2C terminal: BME280 (temperature outside, humidity, pressure) and
 * VEML7700 (ambient light). A task reads them off the LVGL task: the light every second, the
 * BME280 in forced mode every DASH_ENV_PERIOD_S so it does not warm itself. */
typedef struct {
    bool env_ok; /* the BME280 answered its last reading */
    float temp_c;
    float humidity;     /* % RH */
    float pressure_hpa; /* at the sensor, not reduced to sea level */
    bool light_ok;      /* the VEML7700 answered its last reading */
    float lux;
} sensors_t;

esp_err_t sensors_start(void); /* the task runs even when a sensor is missing and finds it later */
void sensors_get(sensors_t *out);

#endif
