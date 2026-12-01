#ifndef COMFORT_MODULE_LIGHTS_H
#define COMFORT_MODULE_LIGHTS_H

#include <stdint.h>

#include "comfort_link.h"
#include "esp_err.h"

/* Ambient light: the dash strip, both doors on one output, the feet on another. One task renders
 * the effect; these calls only queue commands or copy the state. */
esp_err_t lights_start(void);
void lights_command(uint8_t cmd, int16_t arg);
/* the car's state, its speed and the light around it (COMFORT_AMBIENT_*), from the display */
void lights_set_car(uint8_t car, uint8_t speed, uint8_t ambient);
void lights_get_state(comfort_light_state_t *state);

/* Bench: every LED one colour (current measurement), or one LED running along each strip (counting
 * LEDs). lights_test_off() goes back to the effect. */
void lights_test_solid(uint8_t red, uint8_t green, uint8_t blue);
void lights_test_run(void);
void lights_test_off(void);
uint32_t lights_current_ma(void); /* estimate of the last frame */
uint8_t lights_ambient(void);     /* the light around the car, as the display last sent it */

#endif
