#include "stations.h"

#include <string.h>

void stations_clear(stations_t *list)
{
    (void)memset(list, 0, sizeof(*list));
}

static bool valid(const station_t *s)
{
    return (s->freq >= COMFORT_FREQ_MIN) && (s->freq <= COMFORT_FREQ_MAX) &&
           (((uint32_t)s->freq % COMFORT_FREQ_STEP) == 0U) &&
           ((s->flags & ~COMFORT_STATION_FAV) == 0U);
}

static void sort(stations_t *list)
{
    for (uint32_t i = 1U; i < list->count; ++i) {
        const station_t moving = list->item[i];
        uint32_t j = i;
        while ((j > 0U) && (list->item[j - 1U].freq > moving.freq)) {
            list->item[j] = list->item[j - 1U];
            --j;
        }
        list->item[j] = moving;
    }
}

bool stations_load(stations_t *list, const station_t *items, size_t bytes)
{
    stations_clear(list);
    const size_t count = bytes / sizeof(station_t);
    if (((bytes % sizeof(station_t)) != 0U) || (count > STATIONS_MAX)) {
        return false;
    }
    for (size_t i = 0U; i < count; ++i) {
        if (!valid(&items[i]) || (stations_find(list, items[i].freq) >= 0)) {
            stations_clear(list);
            return false;
        }
        list->item[list->count] = items[i];
        ++list->count;
    }
    sort(list);
    return true;
}

int32_t stations_find(const stations_t *list, uint16_t freq)
{
    for (uint32_t i = 0U; i < list->count; ++i) {
        if (list->item[i].freq == freq) {
            return (int32_t)i;
        }
    }
    return -1;
}

bool stations_put(stations_t *list, uint16_t freq, uint8_t rssi, const char ps[COMFORT_PS_LEN])
{
    int32_t at = stations_find(list, freq);
    if (at < 0) {
        if (list->count >= STATIONS_MAX) {
            return false;
        }
        at = (int32_t)list->count;
        (void)memset(&list->item[at], 0, sizeof(station_t));
        list->item[at].freq = freq;
        ++list->count;
    }
    station_t *s = &list->item[at];
    s->rssi = rssi;
    if (ps[0] != '\0') {
        (void)memcpy(s->ps, ps, COMFORT_PS_LEN);
    }
    sort(list);
    return true;
}

bool stations_toggle_fav(stations_t *list, uint16_t freq, uint8_t rssi,
                         const char ps[COMFORT_PS_LEN])
{
    if ((stations_find(list, freq) < 0) && !stations_put(list, freq, rssi, ps)) {
        return false;
    }
    const int32_t at = stations_find(list, freq);
    list->item[at].flags = (uint8_t)(list->item[at].flags ^ COMFORT_STATION_FAV);
    return true;
}

void stations_keep_favourites(stations_t *list)
{
    uint32_t kept = 0U;
    for (uint32_t i = 0U; i < list->count; ++i) {
        if ((list->item[i].flags & COMFORT_STATION_FAV) != 0U) {
            list->item[kept] = list->item[i];
            ++kept;
        }
    }
    list->count = kept;
}

uint16_t stations_next(const stations_t *list, uint16_t freq, int32_t dir)
{
    if (list->count == 0U) {
        return 0U;
    }
    if (dir > 0) {
        for (uint32_t i = 0U; i < list->count; ++i) {
            if (list->item[i].freq > freq) {
                return list->item[i].freq;
            }
        }
        return list->item[0].freq;
    }
    for (uint32_t i = list->count; i > 0U; --i) {
        if (list->item[i - 1U].freq < freq) {
            return list->item[i - 1U].freq;
        }
    }
    return list->item[list->count - 1U].freq;
}
