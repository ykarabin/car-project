#include "lights.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "led_strip.h"
#include "light_frame.h"
#include "nvs.h"
#include "sdkconfig.h"

#define FRAME_MS 20U
#define RUN_STEP_MS 300U
#define RUN_LEVEL 128U
#define SAVE_DELAY_US 3000000
#define LINK_TIMEOUT_US 2000000
#define QUEUE_LENGTH 8U
#define TOGGLE 2
#define DASH_LEDS ((uint32_t)CONFIG_LIGHTS_DASH_LEDS)
#define DOOR_LEDS ((uint32_t)CONFIG_LIGHTS_DOOR_LEDS)
#define FEET_LEDS ((uint32_t)CONFIG_LIGHTS_FEET_LEDS)

typedef enum { MODE_EFFECT = 0, MODE_SOLID, MODE_RUN } lights_mode_t;

typedef struct {
    uint8_t cmd;
    int16_t arg;
} command_t;

static const char *const LIGHTS_TAG = "lights";

static const light_layout_t LAYOUT = {
    .dash = DASH_LEDS,
    .door = DOOR_LEDS,
    .feet = FEET_LEDS,
    .door_strips = 2U,
    .feet_strips = 2U,
    .ma_per_channel = (uint32_t)CONFIG_LIGHTS_MA_PER_CHANNEL,
    .limit_ma = (uint32_t)CONFIG_LIGHTS_LIMIT_MA,
};

static led_strip_handle_t s_dash;
static led_strip_handle_t s_doors;
static led_strip_handle_t s_feet;
static QueueHandle_t s_lt_queue;
static SemaphoreHandle_t s_lt_lock;

/* guarded by s_lt_lock */
static comfort_light_state_t s_lt_state;

static comfort_light_t s_light = {.cabin_on = true,
                                  .feet_on = true,
                                  .fx = COMFORT_FX_SOLID,
                                  .cabin = 9U,
                                  .feet = 9U,
                                  .feet_sync = true,
                                  .cabin_bright = 6U,
                                  .feet_bright = 6U};
static int64_t s_lt_save_at;
static uint8_t s_dash_rgb[DASH_LEDS * 3U];
static uint8_t s_door_rgb[DOOR_LEDS * 3U];
static uint8_t s_feet_rgb[FEET_LEDS * 3U];

static volatile uint8_t s_lt_car;
static volatile uint8_t s_speed;
static volatile uint8_t s_ambient;
static volatile int64_t s_car_at;
static volatile lights_mode_t s_mode;
static volatile uint8_t s_test_red;
static volatile uint8_t s_test_green;
static volatile uint8_t s_test_blue;
static volatile uint32_t s_ma;

static void lights_lock(void)
{
    (void)xSemaphoreTake(s_lt_lock, portMAX_DELAY);
}

static void lights_unlock(void)
{
    (void)xSemaphoreGive(s_lt_lock);
}

static void lights_publish(bool ready)
{
    lights_lock();
    s_lt_state.ready = ready;
    s_lt_state.light = s_light;
    lights_unlock();
}

static void lights_load(void)
{
    nvs_handle_t h;
    if (nvs_open("lights", NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    comfort_light_t saved = s_light;
    uint8_t cabin_on = 0U;
    uint8_t feet_on = 0U;
    uint8_t sync = 0U;
    const bool read = (nvs_get_u8(h, "cabin_on", &cabin_on) == ESP_OK) &&
                      (nvs_get_u8(h, "feet_on", &feet_on) == ESP_OK) &&
                      (nvs_get_u8(h, "fx", &saved.fx) == ESP_OK) &&
                      (nvs_get_u8(h, "cabin", &saved.cabin) == ESP_OK) &&
                      (nvs_get_u8(h, "feet", &saved.feet) == ESP_OK) &&
                      (nvs_get_u8(h, "sync", &sync) == ESP_OK) &&
                      (nvs_get_u8(h, "c_bright", &saved.cabin_bright) == ESP_OK) &&
                      (nvs_get_u8(h, "f_bright", &saved.feet_bright) == ESP_OK);
    nvs_close(h);
    saved.cabin_on = cabin_on != 0U;
    saved.feet_on = feet_on != 0U;
    saved.feet_sync = sync != 0U;
    if (read && comfort_light_valid(&saved)) {
        s_light = saved;
    } else if (read) {
        ESP_LOGW(LIGHTS_TAG, "saved light settings are invalid, using defaults");
    } else {
        /* nothing saved yet */
    }
}

static void lights_save(void)
{
    s_lt_save_at = 0;
    nvs_handle_t h;
    esp_err_t err = nvs_open("lights", NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_u8(h, "cabin_on", s_light.cabin_on ? 1U : 0U);
        if (err == ESP_OK) {
            err = nvs_set_u8(h, "feet_on", s_light.feet_on ? 1U : 0U);
        }
        if (err == ESP_OK) {
            err = nvs_set_u8(h, "fx", s_light.fx);
        }
        if (err == ESP_OK) {
            err = nvs_set_u8(h, "cabin", s_light.cabin);
        }
        if (err == ESP_OK) {
            err = nvs_set_u8(h, "feet", s_light.feet);
        }
        if (err == ESP_OK) {
            err = nvs_set_u8(h, "sync", s_light.feet_sync ? 1U : 0U);
        }
        if (err == ESP_OK) {
            err = nvs_set_u8(h, "c_bright", s_light.cabin_bright);
        }
        if (err == ESP_OK) {
            err = nvs_set_u8(h, "f_bright", s_light.feet_bright);
        }
        if (err == ESP_OK) {
            err = nvs_commit(h);
        }
        nvs_close(h);
    }
    if (err != ESP_OK) {
        ESP_LOGW(LIGHTS_TAG, "save: %s", esp_err_to_name(err));
    }
}

static bool command_flag(int16_t arg, bool now)
{
    bool next = (arg != 0);
    if (arg == TOGGLE) {
        next = !now;
    }
    return next;
}

static void lights_run(const command_t *c)
{
    comfort_light_t next = s_light;
    const uint32_t arg = (c->arg < 0) ? 0U : (uint32_t)c->arg;
    const bool feet_zone = (arg >> 8U) == COMFORT_ZONE_FEET;
    const uint32_t low_byte = arg & 0xFFU;
    const int16_t low = (int16_t)low_byte;
    switch (c->cmd) {
    case COMFORT_CMD_LIGHT_POWER:
        if (feet_zone) {
            next.feet_on = command_flag(low, s_light.feet_on);
        } else {
            next.cabin_on = command_flag(low, s_light.cabin_on);
        }
        break;
    case COMFORT_CMD_LIGHT_FX: next.fx = (uint8_t)arg; break;
    case COMFORT_CMD_LIGHT_COLOUR:
        if (feet_zone) {
            next.feet = (uint8_t)low_byte;
        } else {
            next.cabin = (uint8_t)low_byte;
        }
        break;
    case COMFORT_CMD_LIGHT_BRIGHTNESS:
        if (feet_zone) {
            next.feet_bright = (uint8_t)low_byte;
        } else {
            next.cabin_bright = (uint8_t)low_byte;
        }
        break;
    case COMFORT_CMD_LIGHT_FEET_SYNC:
        next.feet_sync = command_flag(c->arg, s_light.feet_sync);
        break;
    default: break;
    }
    if (comfort_light_valid(&next)) {
        s_light = next;
        s_lt_save_at = esp_timer_get_time() + SAVE_DELAY_US;
    } else {
        ESP_LOGW(LIGHTS_TAG, "ignored command %u (%d)", (unsigned)c->cmd, (int)c->arg);
    }
}

static void fill(uint8_t *rgb, uint32_t leds, uint8_t red, uint8_t green, uint8_t blue)
{
    for (uint32_t i = 0U; i < leds; ++i) {
        rgb[i * 3U] = red;
        rgb[(i * 3U) + 1U] = green;
        rgb[(i * 3U) + 2U] = blue;
    }
}

static void render_test(uint32_t step)
{
    if (s_mode == MODE_SOLID) {
        fill(s_dash_rgb, DASH_LEDS, s_test_red, s_test_green, s_test_blue);
        fill(s_door_rgb, DOOR_LEDS, s_test_red, s_test_green, s_test_blue);
        fill(s_feet_rgb, FEET_LEDS, s_test_red, s_test_green, s_test_blue);
        return;
    }
    fill(s_dash_rgb, DASH_LEDS, 0U, 0U, 0U);
    fill(s_door_rgb, DOOR_LEDS, 0U, 0U, 0U);
    fill(s_feet_rgb, FEET_LEDS, 0U, 0U, 0U);
    const uint32_t at = step / (RUN_STEP_MS / FRAME_MS);
    s_dash_rgb[(at % DASH_LEDS) * 3U] = RUN_LEVEL;
    s_door_rgb[((at % DOOR_LEDS) * 3U) + 1U] = RUN_LEVEL;
    s_feet_rgb[((at % FEET_LEDS) * 3U) + 2U] = RUN_LEVEL;
    if ((step % (RUN_STEP_MS / FRAME_MS)) == 0U) {
        (void)printf("run: dash %u (red), doors %u (green), feet %u (blue)\n",
                     (unsigned)(at % DASH_LEDS), (unsigned)(at % DOOR_LEDS),
                     (unsigned)(at % FEET_LEDS));
    }
}

static void render_effect(void)
{
    const int64_t now = esp_timer_get_time();
    const uint8_t car = s_lt_car;
    comfort_light_t light = s_light;
    if ((car & (COMFORT_CAR_CHARGING | COMFORT_CAR_SLEEP)) != 0U) {
        light.cabin_on = false;
        light.feet_on = false;
    }
    const int64_t now_ms = now / 1000;
    const comfort_light_in_t in = {
        .t_ms = (uint32_t)now_ms,
        .speed = s_speed,
        .reverse = (car & COMFORT_CAR_REVERSE) != 0U,
        /* an alert, or no word from the display: steady and dim */
        .calm = ((car & COMFORT_CAR_ALERT) != 0U) || ((now - s_car_at) > LINK_TIMEOUT_US),
        .still = false,
        .ambient = s_ambient,
    };
    s_ma = light_frame(&LAYOUT, &light, &in, s_dash_rgb, s_door_rgb, s_feet_rgb);
}

static esp_err_t show(led_strip_handle_t strip, const uint8_t *rgb, uint32_t leds)
{
    esp_err_t err = ESP_OK;
    for (uint32_t i = 0U; (i < leds) && (err == ESP_OK); ++i) {
        err = led_strip_set_pixel(strip, i, rgb[i * 3U], rgb[(i * 3U) + 1U], rgb[(i * 3U) + 2U]);
    }
    if (err == ESP_OK) {
        err = led_strip_refresh(strip);
    }
    return err;
}

static void lights_task(void *context)
{
    (void)context;
    uint32_t step = 0U;
    bool reported = false;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        command_t c;
        while (xQueueReceive(s_lt_queue, &c, 0U) == pdTRUE) {
            lights_run(&c);
        }
        if (s_mode == MODE_EFFECT) {
            render_effect();
        } else {
            render_test(step);
        }
        const esp_err_t err = show(s_dash, s_dash_rgb, DASH_LEDS);
        const esp_err_t err_doors = show(s_doors, s_door_rgb, DOOR_LEDS);
        const esp_err_t err_feet = show(s_feet, s_feet_rgb, FEET_LEDS);
        const bool ok = (err == ESP_OK) && (err_doors == ESP_OK) && (err_feet == ESP_OK);
        if (!ok && !reported) {
            ESP_LOGW(LIGHTS_TAG, "strip write failed");
        }
        reported = !ok;
        lights_publish(ok);
        if ((s_lt_save_at != 0) && (esp_timer_get_time() > s_lt_save_at)) {
            lights_save();
        }
        ++step;
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(FRAME_MS));
    }
}

static esp_err_t new_strip(int gpio, uint32_t leds, led_strip_handle_t *strip)
{
    const led_strip_config_t config = {
        .strip_gpio_num = gpio,
        .max_leds = leds,
        .led_model = LED_MODEL_WS2812,
        /* cppcheck-suppress misra-c2012-10.1 ; compound literal of the led_strip helper macro */
        .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
    };
    const led_strip_rmt_config_t rmt = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10000000U,
    };
    return led_strip_new_rmt_device(&config, &rmt, strip);
}

esp_err_t lights_start(void)
{
    const int pins[] = {CONFIG_LIGHTS_DASH_GPIO, CONFIG_LIGHTS_DOORS_GPIO, CONFIG_LIGHTS_FEET_GPIO};
    for (uint32_t i = 0U; i < 3U; ++i) {
        if (!GPIO_IS_VALID_OUTPUT_GPIO(pins[i])) {
            return ESP_ERR_INVALID_ARG;
        }
    }
    s_lt_queue = xQueueCreate(QUEUE_LENGTH, sizeof(command_t));
    s_lt_lock = xSemaphoreCreateMutex();
    if ((s_lt_queue == NULL) || (s_lt_lock == NULL)) {
        return ESP_ERR_NO_MEM;
    }
    lights_load();
    esp_err_t err = new_strip(CONFIG_LIGHTS_DASH_GPIO, DASH_LEDS, &s_dash);
    if (err == ESP_OK) {
        err = new_strip(CONFIG_LIGHTS_DOORS_GPIO, DOOR_LEDS, &s_doors);
    }
    if (err == ESP_OK) {
        err = new_strip(CONFIG_LIGHTS_FEET_GPIO, FEET_LEDS, &s_feet);
    }
    if (err != ESP_OK) {
        return err;
    }
    s_car_at = esp_timer_get_time() - LINK_TIMEOUT_US; /* calm until the display speaks */
    lights_publish(false);
    return (xTaskCreate(lights_task, "lights", 4096U, NULL, 4U, NULL) == pdPASS) ? ESP_OK :
                                                                                   ESP_ERR_NO_MEM;
}

void lights_command(uint8_t cmd, int16_t arg)
{
    const command_t c = {.cmd = cmd, .arg = arg};
    if (xQueueSend(s_lt_queue, &c, 0U) != pdTRUE) {
        ESP_LOGW(LIGHTS_TAG, "command queue full");
    }
}

void lights_set_car(uint8_t car, uint8_t speed, uint8_t ambient)
{
    s_lt_car = car;
    s_speed = speed;
    s_ambient = ambient;
    s_car_at = esp_timer_get_time();
}

uint8_t lights_ambient(void)
{
    return s_ambient;
}

void lights_get_state(comfort_light_state_t *state)
{
    lights_lock();
    *state = s_lt_state;
    lights_unlock();
}

void lights_test_solid(uint8_t red, uint8_t green, uint8_t blue)
{
    s_test_red = red;
    s_test_green = green;
    s_test_blue = blue;
    s_mode = MODE_SOLID;
}

void lights_test_run(void)
{
    s_mode = MODE_RUN;
}

void lights_test_off(void)
{
    s_mode = MODE_EFFECT;
}

uint32_t lights_current_ma(void)
{
    if (s_mode == MODE_SOLID) {
        const uint32_t per_led =
            (((uint32_t)s_test_red + s_test_green + s_test_blue) * LAYOUT.ma_per_channel) / 255U;
        return per_led *
               (DASH_LEDS + (DOOR_LEDS * LAYOUT.door_strips) + (FEET_LEDS * LAYOUT.feet_strips));
    }
    return s_ma;
}
