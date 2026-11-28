#ifndef COMFORT_MODULE_STATIONS_H
#define COMFORT_MODULE_STATIONS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "comfort_link.h"

#define STATIONS_MAX 40U

typedef struct {
    uint16_t freq;
    uint8_t rssi;
    uint8_t flags; /* COMFORT_STATION_FAV */
    char ps[COMFORT_PS_LEN];
} station_t; /* NVS blob layout */

/* Sorted by frequency, one entry per frequency. */
typedef struct {
    station_t item[STATIONS_MAX];
    uint32_t count;
} stations_t;

void stations_clear(stations_t *list);
/* Takes a saved blob; an invalid one leaves the list empty and returns false. */
bool stations_load(stations_t *list, const station_t *items, size_t bytes);
int32_t stations_find(const stations_t *list, uint16_t freq);
/* Adds or updates a station; an empty ps keeps the known name. False when the list is full. */
bool stations_put(stations_t *list, uint16_t freq, uint8_t rssi, const char ps[COMFORT_PS_LEN]);
bool stations_toggle_fav(stations_t *list, uint16_t freq, uint8_t rssi,
                         const char ps[COMFORT_PS_LEN]);
void stations_keep_favourites(stations_t *list);
/* The next (dir > 0) or previous station around freq, wrapping; 0 when the list is empty. */
uint16_t stations_next(const stations_t *list, uint16_t freq, int32_t dir);

#endif
