/* simulator stand-in for components/sensors: fixed readings; sim_sensors_ok switches both off */
#include <string.h>

#include "sensors.h"

bool sim_sensors_ok = true;

esp_err_t sensors_start(void)
{
    return ESP_OK;
}

void sensors_get(sensors_t *out)
{
    memset(out, 0, sizeof *out);
    out->env_ok = sim_sensors_ok;
    out->temp_c = 12.0f;
    out->humidity = 64.0f;
    out->pressure_hpa = 1013.0f;
    out->light_ok = sim_sensors_ok;
    out->lux = 3200.0f;
}
