/* simulator stand-in for components/backlight: no backlight, so the UI dims with its veil */
#include "backlight.h"

esp_err_t backlight_start(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}
bool backlight_ok(void) { return false; }
void backlight_set(int pct) { (void)pct; }
