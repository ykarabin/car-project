#include "console.h"

#include <stdio.h>
#include <string.h>

#include "comfort_link.h"
#include "console_command.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lights.h"
#include "radio.h"

#define LINE_SIZE 64U
#define STATUS_DELAY_MS 300U

static const char *flag(const comfort_state_t *st, uint32_t mask, const char *text)
{
    return ((st->flags & mask) != 0U) ? text : "";
}

static void print_status(void)
{
    comfort_state_t st;
    radio_get_state(&st);
    (void)printf("%s%u.%u MHz  rssi %u  vol %u%s%s%s%s  ps '%s'  rt '%s'  stations %u\n",
                 ((st.flags & COMFORT_ST_READY) != 0U) ? "" : "[no tuner] ",
                 (unsigned)(st.freq / 100U), (unsigned)((st.freq / 10U) % 10U), (unsigned)st.rssi,
                 (unsigned)st.volume, flag(&st, COMFORT_ST_MUTE, " MUTE"),
                 flag(&st, COMFORT_ST_STEREO, " ST"), flag(&st, COMFORT_ST_RDS, " RDS"),
                 flag(&st, COMFORT_ST_SCANNING, " SCAN"), st.ps, st.rt, (unsigned)st.list_count);
}

static void print_list(void)
{
    comfort_station_t s;
    for (uint8_t i = 0U; radio_get_station(i, &s); ++i) {
        (void)printf("%2u  %3u.%u MHz  rssi %2u  %-8s %s\n", (unsigned)i, (unsigned)(s.freq / 100U),
                     (unsigned)((s.freq / 10U) % 10U), (unsigned)s.rssi, s.ps,
                     ((s.flags & COMFORT_STATION_FAV) != 0U) ? "fav" : "");
    }
}

static void print_light(void)
{
    static const char *const FX[COMFORT_FX_COUNT] = {"solid", "rainbow", "wave", "speed"};
    comfort_light_state_t s;
    lights_get_state(&s);
    const uint8_t ambient = lights_ambient();
    (void)printf("light fx %s  cabin %s colour %u bright %u  feet %s colour %u%s bright %u  strips "
                 "%s  ~%u mA  ambient %u (%u %%)\n",
                 FX[s.light.fx % COMFORT_FX_COUNT], s.light.cabin_on ? "on" : "off",
                 (unsigned)s.light.cabin, (unsigned)s.light.cabin_bright,
                 s.light.feet_on ? "on" : "off", (unsigned)s.light.feet,
                 s.light.feet_sync ? " (as cabin)" : "", (unsigned)s.light.feet_bright,
                 s.ready ? "ok" : "FAIL", (unsigned)lights_current_ma(), (unsigned)ambient,
                 (unsigned)(comfort_light_ambient(ambient) / 10U));
}

static void run_console(const console_command_t *c)
{
    comfort_state_t st;
    switch (c->action) {
    case CONSOLE_RADIO: radio_command(c->cmd, c->arg); break;
    case CONSOLE_FAV:
        radio_get_state(&st);
        radio_command((uint8_t)COMFORT_CMD_FAV, (int16_t)st.freq);
        break;
    case CONSOLE_LIST: print_list(); break;
    case CONSOLE_STATUS: print_status(); break;
    case CONSOLE_LIGHT: lights_command(c->cmd, c->arg); break;
    case CONSOLE_LIGHT_TEST: lights_test_solid(c->rgb[0], c->rgb[1], c->rgb[2]); break;
    case CONSOLE_LIGHT_RUN: lights_test_run(); break;
    case CONSOLE_LIGHT_STOP: lights_test_off(); break;
    case CONSOLE_LIGHT_STATUS: print_light(); break;
    case CONSOLE_HELP:
        (void)printf(
            "radio: f 101.6 | + - | u d | n p | v 0..15 | m | scan stop | fav | list | st\n"
            "light: lt | lt cabin on|off | lt feet on|off | lt fx solid|rainbow|wave|speed | lt "
            "sync\n"
            "       lt c 0..11 | lt f 0..11 | lt b 1..10 | lt fb 1..10 | lt test R G B | lt run | "
            "lt stop\n");
        break;
    default: break;
    }
    if ((c->action == CONSOLE_RADIO) || (c->action == CONSOLE_FAV)) {
        vTaskDelay(pdMS_TO_TICKS(STATUS_DELAY_MS));
        print_status();
    } else if ((c->action == CONSOLE_LIGHT) || (c->action == CONSOLE_LIGHT_TEST) ||
               (c->action == CONSOLE_LIGHT_STOP)) {
        vTaskDelay(pdMS_TO_TICKS(STATUS_DELAY_MS));
        print_light();
    } else {
        /* nothing more to show */
    }
}

static void console_task(void *context)
{
    (void)context;
    char line[LINE_SIZE];
    for (;;) {
        if (fgets(line, (int)sizeof(line), stdin) == NULL) {
            vTaskDelay(pdMS_TO_TICKS(50U));
        } else {
            line[strcspn(line, "\r\n")] = '\0';
            const console_command_t c = console_parse(line);
            run_console(&c);
        }
    }
}

esp_err_t console_start(void)
{
    esp_err_t err = uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0);
    if (err == ESP_OK) {
        uart_vfs_dev_use_driver(UART_NUM_0);
        if (setvbuf(stdin, NULL, _IONBF, 0U) != 0) {
            err = ESP_FAIL;
        }
    }
    if ((err == ESP_OK) &&
        (xTaskCreate(console_task, "console", 4096U, NULL, 2U, NULL) != pdPASS)) {
        err = ESP_ERR_NO_MEM;
    }
    return err;
}
