#include "comfort_slave.h"
#include "console.h"
#include "lights.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "radio.h"

/* Entry point called by ESP-IDF after start-up. */
void app_main(void);

/* the display's commands: the light ones to the lights, the rest to the radio */
static void on_command(uint8_t cmd, int16_t arg)
{
    if (cmd >= (uint8_t)COMFORT_CMD_LIGHT_POWER) {
        lights_command(cmd, arg);
    } else {
        radio_command(cmd, arg);
    }
}

static void on_car(uint8_t car, uint8_t speed, uint8_t ambient)
{
    radio_set_car(car);
    lights_set_car(car, speed, ambient);
}

static void require(esp_err_t err, const char *what)
{
    if (err != ESP_OK) {
        ESP_LOGE("main", "%s: %s", what, esp_err_to_name(err));
        esp_system_abort("comfort module start failed");
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if ((err == ESP_ERR_NVS_NO_FREE_PAGES) || (err == ESP_ERR_NVS_NEW_VERSION_FOUND)) {
        require(nvs_flash_erase(), "nvs erase");
        err = nvs_flash_init();
    }
    require(err, "nvs");
    require(radio_start(), "radio");
    require(lights_start(), "lights");
    static const comfort_slave_handlers_t handlers = {
        .command = on_command,
        .car = on_car,
        .state = radio_get_state,
        .station = radio_get_station,
        .light = lights_get_state,
    };
    require(comfort_slave_start(&handlers), "display link");
    require(console_start(), "console");
    ESP_LOGI("main", "comfort module running; type 'st' for the radio status");
}
