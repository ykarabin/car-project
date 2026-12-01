#include "backlight.h"

#include "driver/ledc.h"
#include "esp_log.h"
#include "sdkconfig.h"

#define FREQ_HZ  20000
#define RES      LEDC_TIMER_10_BIT
#define DUTY_MAX 1023
/* P16 -> 10k -> 1uF -> 68k -> FB; FB also sees the 3 ohm LED sense through 5.1k. With the AP3032's 0.2 V
 * feedback the LED current falls linearly with the filtered PWM voltage and reaches zero near 3.26 V. */
#define V_DARK   3.26f
#define V_IO     3.3f

static const char *TAG = "backlight";
static bool s_ok;

void backlight_start(void)
{
#if CONFIG_DASH_BACKLIGHT_PWM_GPIO >= 0
    const ledc_timer_config_t t = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = RES,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t c = {
        .gpio_num = CONFIG_DASH_BACKLIGHT_PWM_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,   /* full brightness */
    };
    if (ledc_timer_config(&t) != ESP_OK || ledc_channel_config(&c) != ESP_OK) {
        ESP_LOGE(TAG, "no PWM on GPIO%d: dimming falls back to the veil", CONFIG_DASH_BACKLIGHT_PWM_GPIO);
        return;
    }
    s_ok = true;
    ESP_LOGI(TAG, "PWM on GPIO%d", CONFIG_DASH_BACKLIGHT_PWM_GPIO);
#endif
}

bool backlight_ok(void)
{
    return s_ok;
}

void backlight_set(int pct)
{
    if (!s_ok) return;
    if (pct > 100) pct = 100;
    if (pct < 0) pct = 0;
    /* inverted: no duty is full current, V_DARK switches the LEDs off */
    const float v = (100 - pct) / 100.0f * V_DARK;
    const uint32_t duty = (uint32_t)(v / V_IO * DUTY_MAX + 0.5f);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty > DUTY_MAX ? DUTY_MAX : duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}
