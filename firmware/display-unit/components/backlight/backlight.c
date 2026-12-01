#include "backlight.h"

#include "backlight_curve.h"
#include "driver/ledc.h"
#include "sdkconfig.h"

#define FREQ_HZ 20000U
#define DUTY_MAX 1023U

static bool s_ok;

esp_err_t backlight_start(void)
{
#if CONFIG_DASH_BACKLIGHT_PWM_GPIO >= 0
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t channel = {
        .gpio_num = CONFIG_DASH_BACKLIGHT_PWM_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0U, /* full brightness */
    };
    esp_err_t err = ledc_timer_config(&timer);
    if (err == ESP_OK) {
        err = ledc_channel_config(&channel);
    }
    s_ok = err == ESP_OK;
    return err;
#else
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

bool backlight_ok(void)
{
    return s_ok;
}

void backlight_set(int pct)
{
    if (s_ok) {
        (void)ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, backlight_duty(pct, DUTY_MAX));
        (void)ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    }
}
