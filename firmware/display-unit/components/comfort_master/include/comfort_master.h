#ifndef DISPLAY_UNIT_COMFORT_MASTER_H
#define DISPLAY_UNIT_COMFORT_MASTER_H

#include <stdbool.h>
#include <stdint.h>

#include "comfort_link.h"
#include "esp_err.h"

#define COMFORT_LIST_MAX 40

typedef struct {
    bool online;
    comfort_state_t st;
    int count;
    comfort_station_t list[COMFORT_LIST_MAX];
    bool light_ok;    /* a light state has arrived since the module came online */
    bool light_ready; /* the module drives its strips */
    comfort_light_t light;
    uint32_t change;
} comfort_view_t;

/* The display's side of the comfort link: a task polls the module on the terminal I2C, keeps a copy
 * of its state and sends the queued commands. The calls below are safe from any task. */
esp_err_t comfort_master_start(void);
void comfort_master_get(comfort_view_t *v);
uint32_t comfort_master_change(void);
void comfort_master_cmd(uint8_t cmd, int16_t arg);
/* COMFORT_CAR_* flags, speed as a share of the limit, the light around (COMFORT_AMBIENT_*) */
void comfort_master_set_car(uint8_t car, uint8_t speed, uint8_t ambient);

#endif
