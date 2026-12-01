#include "board.h"

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *const BOARD_TAG = "board";

/* Pins from the Waveshare ESP32-S3-Touch-LCD-5 docs and demo (09_lvgl_v9_demo). */
#define PIN_I2C_SDA GPIO_NUM_8
#define PIN_I2C_SCL GPIO_NUM_9
#define PIN_TOUCH_INT GPIO_NUM_4 /* held low during reset -> GT911 address 0x5D */

#define PIN_HSYNC GPIO_NUM_46
#define PIN_VSYNC GPIO_NUM_3
#define PIN_DE GPIO_NUM_5
#define PIN_PCLK GPIO_NUM_7

#define I2C_HZ 400000U
#define CH422G_TIMEOUT_MS 100

/* CH422G: writing to pseudo-address 0x24 sets the mode, 0x38 drives EXIO0..7 */
#define CH422G_ADDR_MODE 0x24U
#define CH422G_ADDR_OUT 0x38U
#define CH422G_OUTPUTS 0x01U /* IO0..7 as push-pull outputs */
#define EXIO_TP_RST 0x02U
#define EXIO_BL 0x04U
#define EXIO_LCD_RST 0x08U
#define EXIO_SD_CS 0x10U

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_ch_out;
static uint8_t s_exio = EXIO_TP_RST | EXIO_LCD_RST | EXIO_SD_CS; /* backlight off */

/* logs which step failed and passes the error on */
static esp_err_t step(esp_err_t err, const char *what)
{
    if (err != ESP_OK) {
        ESP_LOGE(BOARD_TAG, "%s: %s", what, esp_err_to_name(err));
    }
    return err;
}

static esp_err_t ch422g_write(i2c_master_dev_handle_t dev, uint8_t v)
{
    return i2c_master_transmit(dev, &v, 1U, CH422G_TIMEOUT_MS);
}

static esp_err_t exio_set(uint8_t bits, bool on)
{
    if (on) {
        s_exio |= bits;
    } else {
        s_exio &= (uint8_t)~bits;
    }
    return ch422g_write(s_ch_out, s_exio);
}

static esp_err_t i2c_init(void)
{
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7U,
        .flags = {.enable_internal_pullup = true},
    };
    esp_err_t err = step(i2c_new_master_bus(&bus_cfg, &s_bus), "i2c bus");

    i2c_device_config_t dev = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .scl_speed_hz = I2C_HZ,
    };
    i2c_master_dev_handle_t ch_mode = NULL;
    if (err == ESP_OK) {
        dev.device_address = CH422G_ADDR_MODE;
        err = step(i2c_master_bus_add_device(s_bus, &dev, &ch_mode), "ch422g mode");
    }
    if (err == ESP_OK) {
        dev.device_address = CH422G_ADDR_OUT;
        err = step(i2c_master_bus_add_device(s_bus, &dev, &s_ch_out), "ch422g out");
    }
    if (err == ESP_OK) {
        err = step(ch422g_write(ch_mode, CH422G_OUTPUTS), "ch422g outputs");
    }
    return err;
}

static esp_err_t touch_reset(void)
{
    const gpio_config_t io = {
        .pin_bit_mask = 1ULL << (uint32_t)PIN_TOUCH_INT,
        .mode = GPIO_MODE_OUTPUT,
    };
    esp_err_t err = step(gpio_config(&io), "touch int");
    if (err == ESP_OK) {
        err = step(exio_set(EXIO_TP_RST, false), "touch reset low");
    }
    if (err == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(100));
        (void)gpio_set_level(PIN_TOUCH_INT, 0U);
        vTaskDelay(pdMS_TO_TICKS(100));
        err = step(exio_set(EXIO_TP_RST, true), "touch reset high");
    }
    if (err == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    return err;
}

i2c_master_bus_handle_t board_i2c_bus(void)
{
    return s_bus;
}

esp_err_t board_backlight(bool on)
{
    return exio_set(EXIO_BL, on);
}

static esp_err_t panel_init(esp_lv_adapter_tear_avoid_mode_t tear_mode,
                            esp_lcd_panel_handle_t *panel)
{
    const uint8_t num_fbs =
        esp_lv_adapter_get_required_frame_buffer_count(tear_mode, ESP_LV_ADAPTER_ROTATE_0);
    const esp_lcd_rgb_panel_config_t cfg = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .timings =
            {
                .pclk_hz = (uint32_t)CONFIG_DASH_PCLK_MHZ * 1000000U,
                .h_res = BOARD_LCD_H_RES,
                .v_res = BOARD_LCD_V_RES,
                .hsync_back_porch = 145U,
                .hsync_front_porch = 170U,
                .hsync_pulse_width = 30U,
                .vsync_back_porch = 23U,
                .vsync_front_porch = 12U,
                .vsync_pulse_width = 2U,
                .flags = {.pclk_active_neg = 1U},
            },
        .data_width = 16U,
        .in_color_format = LCD_COLOR_FMT_RGB565,
        .num_fbs = num_fbs,
#if defined(CONFIG_DASH_RGB_BOUNCE)
        .bounce_buffer_size_px = BOARD_LCD_H_RES * 10U,
#endif
        .dma_burst_size = 64U,
        .hsync_gpio_num = PIN_HSYNC,
        .vsync_gpio_num = PIN_VSYNC,
        .de_gpio_num = PIN_DE,
        .pclk_gpio_num = PIN_PCLK,
        .disp_gpio_num = GPIO_NUM_NC,
        .data_gpio_nums =
            {
                /* B3..B7, G2..G7, R3..R7 */
                GPIO_NUM_14,
                GPIO_NUM_38,
                GPIO_NUM_18,
                GPIO_NUM_17,
                GPIO_NUM_10,
                GPIO_NUM_39,
                GPIO_NUM_0,
                GPIO_NUM_45,
                GPIO_NUM_48,
                GPIO_NUM_47,
                GPIO_NUM_21,
                GPIO_NUM_1,
                GPIO_NUM_2,
                GPIO_NUM_42,
                GPIO_NUM_41,
                GPIO_NUM_40,
                /* a 16-bit bus: the rest of the 24 lines are unused */
                GPIO_NUM_NC,
                GPIO_NUM_NC,
                GPIO_NUM_NC,
                GPIO_NUM_NC,
                GPIO_NUM_NC,
                GPIO_NUM_NC,
                GPIO_NUM_NC,
                GPIO_NUM_NC,
            },
        .flags = {.fb_in_psram = 1U},
    };
    ESP_LOGI(BOARD_TAG, "RGB panel %ux%u, %u frame buffers", BOARD_LCD_H_RES, BOARD_LCD_V_RES,
             (unsigned int)num_fbs);
    esp_err_t err = step(esp_lcd_new_rgb_panel(&cfg, panel), "rgb panel");
    if (err == ESP_OK) {
        err = step(esp_lcd_panel_init(*panel), "panel init");
    }
    return err;
}

static esp_err_t touch_init(esp_lcd_touch_handle_t *touch)
{
    esp_lcd_panel_io_handle_t tp_io = NULL;
    esp_lcd_panel_io_i2c_config_t tp_io_cfg = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    tp_io_cfg.scl_speed_hz = I2C_HZ;
    const esp_lcd_touch_config_t tp_cfg = {
        .x_max = BOARD_LCD_H_RES,
        .y_max = BOARD_LCD_V_RES,
        .rst_gpio_num = GPIO_NUM_NC,
        .int_gpio_num = GPIO_NUM_NC,
    };
    esp_err_t err = touch_reset();
    if (err == ESP_OK) {
        err = step(esp_lcd_new_panel_io_i2c(s_bus, &tp_io_cfg, &tp_io), "touch io");
    }
    if (err == ESP_OK) {
        err = step(esp_lcd_touch_new_i2c_gt911(tp_io, &tp_cfg, touch), "gt911");
    }
    return err;
}

esp_err_t board_init(esp_lv_adapter_tear_avoid_mode_t tear_mode, esp_lcd_panel_handle_t *panel,
                     esp_lcd_touch_handle_t *touch)
{
    esp_err_t err = i2c_init();
    if (err == ESP_OK) {
        err = step(ch422g_write(s_ch_out, s_exio), "exio"); /* backlight off until first frame */
    }
    if (err == ESP_OK) {
        err = panel_init(tear_mode, panel);
    }
    if (err == ESP_OK) {
        err = touch_init(touch);
    }
    return err;
}
