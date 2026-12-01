#ifndef COMFORT_MODULE_LIGHT_FRAME_H
#define COMFORT_MODULE_LIGHT_FRAME_H

#include <stdint.h>

#include "comfort_light.h"

/* LEDs on each output. The doors and the feet share one output each between two strips, so their
 * light reaches twice as many LEDs as the output addresses: that counts for the current. */
typedef struct {
    uint32_t dash;
    uint32_t door;
    uint32_t feet;
    uint32_t door_strips;
    uint32_t feet_strips;
    uint32_t ma_per_channel; /* one colour channel of one LED at full */
    uint32_t limit_ma;
} light_layout_t;

/* u of dash LED i (0 at the left end) and door LED i (0 at the front end), per mille */
uint32_t light_dash_u(const light_layout_t *layout, uint32_t i);
uint32_t light_door_u(const light_layout_t *layout, uint32_t i);

/* a screen (sRGB) channel value as the LED value that gives the same light */
uint8_t light_gamma(uint8_t v);

/* One frame of the effect into RGB triplets (layout->dash, ->door, ->feet LEDs), already through
 * light_gamma(). Scales the whole frame down when it would draw more than limit_ma and returns the
 * current estimate after scaling.
 */
uint32_t light_frame(const light_layout_t *layout, const comfort_light_t *light,
                     const comfort_light_in_t *in, uint8_t *dash, uint8_t *door, uint8_t *feet);

#endif
