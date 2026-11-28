#ifndef COMFORT_MODULE_SI4703_H
#define COMFORT_MODULE_SI4703_H

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"

/* Europe: 87.5-108 MHz in 100 kHz steps; frequencies are in 10 kHz units */
#define SI4703_FREQ_MIN 8750U
#define SI4703_FREQ_MAX 10800U
#define SI4703_FREQ_STEP 10U
#define SI4703_VOLUME_MAX 15U
#define SI4703_RDS_BLOCKS 4U

typedef struct {
    gpio_num_t sda;
    gpio_num_t scl;
    gpio_num_t rst;
} si4703_pins_t;

/* Reads start at register 0x0A and writes at 0x02, so the driver keeps a shadow. */
typedef struct {
    i2c_master_bus_handle_t bus;
    i2c_master_dev_handle_t dev;
    uint16_t reg[16];
} si4703_t;

typedef bool (*si4703_seek_poll_t)(uint16_t freq, void *context);

esp_err_t si4703_init(si4703_t *chip, const si4703_pins_t *pins);
/* 0x0A..0x0F only: bus traffic is audible in the tuner */
esp_err_t si4703_read_status(si4703_t *chip);
esp_err_t si4703_tune(si4703_t *chip, uint16_t freq);
/* poll returning true aborts; returns true when a station was found */
bool si4703_seek(si4703_t *chip, bool up, bool wrap, si4703_seek_poll_t poll, void *context);
esp_err_t si4703_set_volume(si4703_t *chip, uint8_t volume);
esp_err_t si4703_set_mute(si4703_t *chip, bool mute);

uint16_t si4703_freq(const si4703_t *chip);
uint8_t si4703_rssi(const si4703_t *chip);
bool si4703_stereo(const si4703_t *chip);
/* the last RDS group and its block error counts (0 = clean); false when no new group is ready */
bool si4703_rds_group(const si4703_t *chip, uint16_t block[SI4703_RDS_BLOCKS],
                      uint8_t errors[SI4703_RDS_BLOCKS]);

#endif
