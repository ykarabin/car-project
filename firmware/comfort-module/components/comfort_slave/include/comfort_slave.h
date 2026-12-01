#ifndef COMFORT_MODULE_COMFORT_SLAVE_H
#define COMFORT_MODULE_COMFORT_SLAVE_H

#include <stdbool.h>
#include <stdint.h>

#include "comfort_link.h"
#include "esp_err.h"

/* What the display may ask for; called from the link task. */
typedef struct {
    void (*command)(uint8_t cmd, int16_t arg);
    void (*car)(uint8_t car, uint8_t speed, uint8_t ambient);
    void (*state)(comfort_state_t *state);
    bool (*station)(uint8_t index, comfort_station_t *station);
    void (*light)(comfort_light_state_t *light);
} comfort_slave_handlers_t;

/* I2C slave at COMFORT_I2C_ADDR on the display's terminal bus. */
esp_err_t comfort_slave_start(const comfort_slave_handlers_t *handlers);

#endif
