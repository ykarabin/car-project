#undef NDEBUG
#include <assert.h>
#include <string.h>

#include "stations.h"

static const char NO_NAME[COMFORT_PS_LEN] = {0};

static void test_put_keeps_order_and_names(void)
{
    stations_t list;
    stations_clear(&list);
    assert(stations_put(&list, 10210U, 40U, "RADIO   "));
    assert(stations_put(&list, 9040U, 30U, NO_NAME));
    assert(stations_put(&list, 10470U, 41U, "104.7 FM"));
    assert(list.count == 3U);
    assert(list.item[0].freq == 9040U && list.item[1].freq == 10210U &&
           list.item[2].freq == 10470U);

    assert(stations_put(&list, 10210U, 44U, NO_NAME)); /* update keeps the known name */
    assert(list.count == 3U && list.item[1].rssi == 44U);
    assert(memcmp(list.item[1].ps, "RADIO   ", COMFORT_PS_LEN) == 0);
    assert(stations_find(&list, 9040U) == 0 && stations_find(&list, 8750U) == -1);
}

static void test_full_list(void)
{
    stations_t list;
    stations_clear(&list);
    for (uint16_t i = 0U; i < STATIONS_MAX; ++i) {
        assert(stations_put(&list, (uint16_t)(COMFORT_FREQ_MIN + (i * COMFORT_FREQ_STEP)), 20U,
                            NO_NAME));
    }
    assert(!stations_put(&list, 10000U, 20U, NO_NAME));
    assert(!stations_toggle_fav(&list, 10000U, 20U, NO_NAME));
    assert(list.count == STATIONS_MAX);
}

static void test_favourites(void)
{
    stations_t list;
    stations_clear(&list);
    assert(stations_put(&list, 9040U, 30U, NO_NAME));
    assert(stations_toggle_fav(&list, 10110U, 33U, "MAXIMUM ")); /* not scanned yet: added */
    assert(list.count == 2U && (list.item[1].flags & COMFORT_STATION_FAV) != 0U);
    stations_keep_favourites(&list);
    assert(list.count == 1U && list.item[0].freq == 10110U);
    assert(stations_toggle_fav(&list, 10110U, 33U, NO_NAME));
    assert((list.item[0].flags & COMFORT_STATION_FAV) == 0U);
}

static void test_next_wraps(void)
{
    stations_t list;
    stations_clear(&list);
    assert(stations_next(&list, 10000U, 1) == 0U);
    assert(stations_put(&list, 9000U, 1U, NO_NAME));
    assert(stations_put(&list, 9500U, 1U, NO_NAME));
    assert(stations_put(&list, 10000U, 1U, NO_NAME));
    assert(stations_next(&list, 9500U, 1) == 10000U);
    assert(stations_next(&list, 9600U, 1) == 10000U);
    assert(stations_next(&list, 10000U, 1) == 9000U);
    assert(stations_next(&list, 9500U, -1) == 9000U);
    assert(stations_next(&list, 9000U, -1) == 10000U);
}

static void test_load_validates(void)
{
    station_t blob[3];
    (void)memset(blob, 0, sizeof(blob));
    blob[0].freq = 10470U;
    blob[1].freq = 9040U;
    blob[2].freq = 10210U;
    blob[2].flags = COMFORT_STATION_FAV;
    stations_t list;
    assert(stations_load(&list, blob, sizeof(blob)));
    assert(list.count == 3U && list.item[0].freq == 9040U && list.item[2].freq == 10470U);

    assert(!stations_load(&list, blob, sizeof(blob) - 1U) && list.count == 0U);
    blob[1].freq = 12000U; /* out of the band */
    assert(!stations_load(&list, blob, sizeof(blob)) && list.count == 0U);
    blob[1].freq = 10470U; /* duplicate */
    assert(!stations_load(&list, blob, sizeof(blob)));
    blob[1].freq = 9045U; /* not on a 100 kHz step */
    assert(!stations_load(&list, blob, sizeof(blob)));
    blob[1].freq = 9040U;
    blob[1].flags = 0x80U; /* unknown flag */
    assert(!stations_load(&list, blob, sizeof(blob)));
}

int main(void)
{
    test_put_keeps_order_and_names();
    test_full_list();
    test_favourites();
    test_next_wraps();
    test_load_validates();
    return 0;
}
