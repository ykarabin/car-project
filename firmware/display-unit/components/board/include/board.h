#ifndef DISPLAY_UNIT_BOARD_H
#define DISPLAY_UNIT_BOARD_H
/* Waveshare ESP32-S3-Touch-LCD-5B (SKU 28151): 5" IPS 1024x600 RGB, GT911 touch, CH422G IO
 * expander. */

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"
#include "esp_lv_adapter.h"

#define BOARD_LCD_H_RES 1024U
#define BOARD_LCD_V_RES 600U

esp_err_t board_init(esp_lv_adapter_tear_avoid_mode_t tear_mode, esp_lcd_panel_handle_t *panel,
                     esp_lcd_touch_handle_t *touch);

/* The board I2C (GPIO8/9): touch, CH422G, RTC and, through a level shifter, the terminal's SDA/SCL.
 */
i2c_master_bus_handle_t board_i2c_bus(void);

/* Backlight is a plain on/off line (CH422G EXIO2 -> AP3032 enable). */
esp_err_t board_backlight(bool on);

#endif
