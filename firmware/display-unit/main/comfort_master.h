#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "comfort_link.h"

#define COMFORT_LIST_MAX 40

typedef struct {
    bool online;
    comfort_state_t st;
    int count;
    comfort_station_t list[COMFORT_LIST_MAX];
    uint32_t change;
} comfort_view_t;

void comfort_master_start(void);
void comfort_master_get(comfort_view_t *v);
uint32_t comfort_master_change(void);
void comfort_master_cmd(uint8_t cmd, int16_t arg);
void comfort_master_set_car(uint8_t car);
