/* simulator stand-in for components/comfort_master */
#include <string.h>

#include "comfort_master.h"

static comfort_view_t V;
static uint32_t change = 1;

static void seed(void)
{
    static const struct { uint16_t f; const char *ps; uint8_t rssi, fav; } D[] = {
        {8790, "MULTYK  ", 48, 1}, {8940, "KAZKA   ", 40, 1}, {9080, "HVYLYA  ", 52, 1}, {9230, "ROKSAD  ", 33, 0},
        {9410, "LIMON   ", 41, 0}, {9560, "        ", 24, 0}, {9720, "TYSHA   ", 27, 0}, {9880, "NEWS24  ", 50, 0},
        {10160, "SERCE   ", 44, 1}, {10330, "DOROGA  ", 35, 0}, {10750, "VESELKA ", 31, 0},
    };
    V.count = (int)(sizeof D / sizeof D[0]);
    for (int i = 0; i < V.count; i++) {
        V.list[i] = (comfort_station_t){.index = (uint8_t)i, .freq = D[i].f, .rssi = D[i].rssi, .flags = D[i].fav ? COMFORT_STATION_FAV : 0};
        memcpy(V.list[i].ps, D[i].ps, COMFORT_PS_LEN);
    }
    V.online = true;
    V.st = (comfort_state_t){.flags = COMFORT_ST_READY | COMFORT_ST_STEREO | COMFORT_ST_RDS | COMFORT_ST_FAV, .freq = 9080, .rssi = 52, .volume = 6,
                        .list_count = (uint8_t)V.count, .list_version = 1};
    strcpy(V.st.ps, "HVYLYA  ");
    strcpy(V.st.rt, "Iryna Lanska - Litnij viter");
    V.light_ok = V.light_ready = true;
    V.light = (comfort_light_t){.cabin_on = true, .feet_on = true, .fx = COMFORT_FX_SOLID, .cabin = 9, .feet = 9, .feet_sync = true,
                               .cabin_bright = 7, .feet_bright = 7};
}

esp_err_t comfort_master_start(void)
{
    return ESP_OK;
}
uint32_t comfort_master_change(void)
{
    if (!V.online) seed();
    return change;
}
void comfort_master_get(comfort_view_t *v)
{
    if (!V.online) seed();
    *v = V;
}
void comfort_master_set_car(uint8_t car, uint8_t speed, uint8_t ambient)
{
    (void)car;
    (void)speed;
    (void)ambient;
}

void comfort_master_cmd(uint8_t cmd, int16_t arg)
{
    switch (cmd) {
    case COMFORT_CMD_TUNE: V.st.freq = (uint16_t)arg; break;
    case COMFORT_CMD_VOLUME: V.st.volume = (uint8_t)arg; break;
    case COMFORT_CMD_MUTE: V.st.flags ^= COMFORT_ST_MUTE; break;
    case COMFORT_CMD_SCAN:
        if (arg) { V.st.flags |= COMFORT_ST_SCANNING; V.st.freq = 9870; V.count = 7; V.st.list_count = 7; }
        else V.st.flags &= (uint8_t)~COMFORT_ST_SCANNING;
        break;
    case COMFORT_CMD_LIGHT_POWER: {
        bool *z = (arg >> 8) ? &V.light.feet_on : &V.light.cabin_on;
        *z = (arg & 0xFF) == 2 ? !*z : (arg & 0xFF) != 0;
        break;
    }
    case COMFORT_CMD_LIGHT_FX: V.light.fx = (uint8_t)arg; break;
    case COMFORT_CMD_LIGHT_COLOUR:
        if (arg >> 8) V.light.feet = (uint8_t)(arg & 0xFF);
        else V.light.cabin = (uint8_t)arg;
        break;
    case COMFORT_CMD_LIGHT_BRIGHTNESS:
        if (arg >> 8) V.light.feet_bright = (uint8_t)(arg & 0xFF);
        else V.light.cabin_bright = (uint8_t)arg;
        break;
    case COMFORT_CMD_LIGHT_FEET_SYNC: V.light.feet_sync = arg == 2 ? !V.light.feet_sync : arg != 0; break;
    case COMFORT_CMD_FAV:
        for (int i = 0; i < V.count; i++)
            if (V.list[i].freq == (uint16_t)arg) V.list[i].flags ^= COMFORT_STATION_FAV;
        break;
    default: break;
    }
    V.st.flags &= (uint8_t)~COMFORT_ST_FAV;
    for (int i = 0; i < V.count; i++)
        if (V.list[i].freq == V.st.freq) {
            memcpy(V.st.ps, V.list[i].ps, COMFORT_PS_LEN);
            if (V.list[i].flags & COMFORT_STATION_FAV) V.st.flags |= COMFORT_ST_FAV;
        }
    change++;
}
