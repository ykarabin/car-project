#ifndef DISPLAY_UNIT_VEML7700_H
#define DISPLAY_UNIT_VEML7700_H

#include <stdint.h>

/* VEML7700 ambient light: 16-bit registers, little-endian, without ESP-IDF. Two ranges, both
 * with a 100 ms integration: gain 2 for the dark up to about 2 200 lx, gain 1/8 for daylight up
 * to about 35 000 lx. The resolution follows the datasheet's 0.0042 lx/count at gain 2 and 800 ms;
 * the cheap sensor is good for screen brightness, not for a light meter. */
#define VEML7700_ADDR 0x10U
#define VEML7700_REG_CONF 0x00U
#define VEML7700_REG_ALS 0x04U

typedef enum { VEML7700_DARK, VEML7700_DAY } veml7700_range_t;

uint16_t veml7700_conf(veml7700_range_t range); /* the ALS_CONF value: on, 100 ms */
float veml7700_lux(uint16_t counts, veml7700_range_t range);
/* the range for the next reading: up near the top of the dark one, down in the low part of the
 * day one (with a gap between, so it does not flip back and forth) */
veml7700_range_t veml7700_next_range(uint16_t counts, veml7700_range_t range);

#endif
