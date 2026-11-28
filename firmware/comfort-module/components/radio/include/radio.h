#ifndef COMFORT_MODULE_RADIO_H
#define COMFORT_MODULE_RADIO_H

#include <stdbool.h>
#include <stdint.h>

#include "comfort_link.h"
#include "esp_err.h"

/* One task owns the tuner; these calls only queue commands or copy snapshots. */
esp_err_t radio_start(void);
void radio_command(uint8_t cmd, int16_t arg);
void radio_set_car(uint8_t car);
void radio_get_state(comfort_state_t *state);
bool radio_get_station(uint8_t index, comfort_station_t *station);

#endif
