#include "comfort_slave.h"
#include "console.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "radio.h"

/* Entry point called by ESP-IDF after start-up. */
void app_main(void);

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
    static const comfort_slave_handlers_t handlers = {
        .command = radio_command,
        .car = radio_set_car,
        .state = radio_get_state,
        .station = radio_get_station,
    };
    require(comfort_slave_start(&handlers), "display link");
    require(console_start(), "console");
    ESP_LOGI("main", "comfort module running; type 'st' for the radio status");
}
