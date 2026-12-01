#include <string.h>

#include "backlight.h"
#include "board.h"
#include "comfort_master.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "nvs_flash.h"
#include "rtc.h"
#include "sensors.h"
#include "sdkconfig.h"
#include "ui.h"

static const char *const APP_TAG = "app";

/* Entry point called by ESP-IDF after start-up. */
void app_main(void);

/* the display cannot work without it */
static void require(esp_err_t err, const char *what)
{
    if (err != ESP_OK) {
        ESP_LOGE(APP_TAG, "%s: %s", what, esp_err_to_name(err));
        esp_system_abort("display unit start failed");
    }
}

/* the display works on without it: the clock, the dimming or the radio and light pages wait */
static void optional(esp_err_t err, const char *what)
{
    if (err != ESP_OK) {
        ESP_LOGW(APP_TAG, "%s: %s", what, esp_err_to_name(err));
    }
}

#if defined(CONFIG_DASH_LOG_FPS)
/* Per-frame profile: total render cycle, time blocked in flush (waiting for VSYNC),
 * drawing time (the rest) and invalidated pixels. Reported once per second. */
typedef struct {
    uint32_t frames;
    uint32_t px;
    int64_t draw_us;
    int64_t flush_us;
    int64_t max_draw_us;
} prof_t;
static prof_t s_acc;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static void prof_cb(lv_event_t *e)
{
    static int64_t t_render;
    static int64_t t_flush;
    static int64_t flush_in_frame;
    static uint32_t px_pending;
    const int64_t now = esp_timer_get_time();
    switch (lv_event_get_code(e)) {
    case LV_EVENT_INVALIDATE_AREA: {
        /* cppcheck-suppress misra-c2012-11.5 ; LVGL passes the invalidated area as void * */
        const lv_area_t *a = lv_event_get_param(e);
        if (a != NULL) {
            px_pending += lv_area_get_size(a);
        }
        break;
    }
    case LV_EVENT_RENDER_START:
        t_render = now;
        flush_in_frame = 0;
        break;
    case LV_EVENT_FLUSH_START: t_flush = now; break;
    case LV_EVENT_FLUSH_FINISH: flush_in_frame += now - t_flush; break;
    case LV_EVENT_RENDER_READY: {
        const int64_t draw = (now - t_render) - flush_in_frame;
        portENTER_CRITICAL(&s_mux);
        s_acc.frames++;
        s_acc.draw_us += draw;
        s_acc.flush_us += flush_in_frame;
        if (draw > s_acc.max_draw_us) {
            s_acc.max_draw_us = draw;
        }
        s_acc.px += px_pending;
        portEXIT_CRITICAL(&s_mux);
        px_pending = 0U;
        break;
    }
    default: break;
    }
}

static void fps_cb(void *arg)
{
    (void)arg;
    portENTER_CRITICAL(&s_mux);
    const prof_t p = s_acc;
    (void)memset(&s_acc, 0, sizeof s_acc);
    portEXIT_CRITICAL(&s_mux);
    const uint32_t n = (p.frames > 0U) ? p.frames : 1U;
    const double ms_per_frame = 1000.0 * (double)n;
    ESP_LOGI("fps",
             "%2u fps | draw avg %4.1f max %4.1f ms | flush/vsync wait %4.1f ms | %4u kpx/frame | "
             "psram free %u KiB | internal free %u KiB (min %u)",
             (unsigned int)p.frames, (double)p.draw_us / ms_per_frame,
             (double)p.max_draw_us / 1000.0, (double)p.flush_us / ms_per_frame,
             (unsigned int)(p.px / n / 1000U),
             (unsigned int)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024U),
             (unsigned int)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024U),
             (unsigned int)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024U));
}
#endif

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if ((err == ESP_ERR_NVS_NO_FREE_PAGES) || (err == ESP_ERR_NVS_NEW_VERSION_FOUND)) {
        require(nvs_flash_erase(), "nvs erase");
        err = nvs_flash_init();
    }
    require(err, "nvs");

    /* Two full frame buffers, LVGL renders straight into the back buffer (direct mode). */
    const esp_lv_adapter_tear_avoid_mode_t tear = ESP_LV_ADAPTER_TEAR_AVOID_MODE_DOUBLE_DIRECT;

    esp_lcd_panel_handle_t panel = NULL;
    esp_lcd_touch_handle_t touch = NULL;
    require(board_init(tear, &panel, &touch), "board");
    optional(rtc_start(), "rtc"); /* the system time, before the UI shows the clock */
    optional(backlight_start(), "backlight PWM (dimming with the veil)");
    optional(sensors_start(), "sensors");

    esp_lv_adapter_config_t acfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    acfg.task_stack_size = 16U * 1024U;
    acfg.stack_in_psram = true;
#if defined(CONFIG_DASH_LVGL_CORE1)
    acfg.task_core_id = 1; /* core 0 hosts the LCD refresh ISR (~34 % of the core) */
#endif
    require(esp_lv_adapter_init(&acfg), "lvgl adapter");

    esp_lv_adapter_display_config_t dcfg = ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(
        panel, NULL, BOARD_LCD_H_RES, BOARD_LCD_V_RES, ESP_LV_ADAPTER_ROTATE_0);
    dcfg.tear_avoid_mode = tear;
    dcfg.profile.use_psram = true;
    lv_display_t *disp = esp_lv_adapter_register_display(&dcfg);
    require((disp != NULL) ? ESP_OK : ESP_ERR_NO_MEM, "display");

    esp_lv_adapter_touch_config_t tcfg = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, touch);
    const lv_indev_t *indev = esp_lv_adapter_register_touch(&tcfg);
    require((indev != NULL) ? ESP_OK : ESP_ERR_NO_MEM, "touch");

    require(esp_lv_adapter_start(), "lvgl task");

    require(esp_lv_adapter_lock(-1), "lvgl lock");
#if defined(CONFIG_DASH_LOG_FPS)
    (void)lv_display_add_event_cb(disp, prof_cb, LV_EVENT_ALL, NULL);
#endif
    ui_init(disp);
    esp_lv_adapter_unlock();
#if defined(CONFIG_DASH_LOG_FPS)
    const esp_timer_create_args_t targs = {.callback = fps_cb, .name = "fps"};
    esp_timer_handle_t t = NULL;
    require(esp_timer_create(&targs, &t), "fps timer");
    require(esp_timer_start_periodic(t, 1000000U), "fps timer");
#endif
    optional(comfort_master_start(), "comfort module link"); /* on the terminal I2C */
    require(board_backlight(true), "backlight");
    ESP_LOGI(APP_TAG, "display unit running");
}
