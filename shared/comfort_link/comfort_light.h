#ifndef COMFORT_LIGHT_H
#define COMFORT_LIGHT_H
/* Ambient light colours, shared so that the module's strips and the display's preview agree.
 * Effects are functions of u, the position along the strips in per mille: 0 in the middle of the
 * dash, the dash ends, then the doors from the front to their back ends at 1000. */

#include <stdbool.h>
#include <stdint.h>

#define COMFORT_LIGHT_COLOURS 12U
#define COMFORT_LIGHT_BRIGHT_MAX 10U
#define COMFORT_LIGHT_U_MAX 1000U

#define COMFORT_FX_SOLID 0U
#define COMFORT_FX_RAINBOW 1U
#define COMFORT_FX_WAVE 2U
#define COMFORT_FX_SPEED 3U
#define COMFORT_FX_COUNT 4U

#define COMFORT_ZONE_CABIN 0U
#define COMFORT_ZONE_FEET 1U

extern const uint8_t COMFORT_LIGHT_RGB[COMFORT_LIGHT_COLOURS][3];

/* two zones, each with its own switch and brightness: the cabin (dash and doors) and the feet */
typedef struct {
    bool cabin_on;
    bool feet_on;
    uint8_t fx;           /* COMFORT_FX_*, cabin only */
    uint8_t cabin;        /* colour index */
    uint8_t feet;         /* colour index */
    bool feet_sync;       /* the feet follow the cabin colour */
    uint8_t cabin_bright; /* 1..COMFORT_LIGHT_BRIGHT_MAX */
    uint8_t feet_bright;  /* 1..COMFORT_LIGHT_BRIGHT_MAX */
} comfort_light_t;

typedef struct {
    uint32_t t_ms;
    uint8_t speed; /* share of the speed limit, 255 = at the limit */
    bool reverse;
    bool calm;  /* an alert is up: steady colour at 30 %, nothing moves */
    bool still; /* a picture for the display: no time, brighter so dim choices stay readable */
} comfort_light_in_t;

bool comfort_light_valid(const comfort_light_t *light);
/* the same choices, field by field (memcmp would compare the padding too) */
bool comfort_light_equal(const comfort_light_t *a, const comfort_light_t *b);
void comfort_light_cabin(const comfort_light_t *light, uint32_t u, const comfort_light_in_t *in,
                         uint8_t rgb[3]);
void comfort_light_feet(const comfort_light_t *light, const comfort_light_in_t *in, uint8_t rgb[3]);

#endif
