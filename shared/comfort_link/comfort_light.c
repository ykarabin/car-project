#include "comfort_light.h"

#include <stddef.h>

#define PERMILLE 1000U
#define RAINBOW_PERIOD_MS 8000U
#define RAINBOW_SPAN 288U /* degrees of hue along the whole path */
#define WAVE_PERIOD_MS 3500U
#define WAVE_RUN_MS 2500U
#define SPEED_WAVE_PERIOD_MS 1500U
#define SPEED_WAVE_RUN_MS 1100U
#define BAND_HALF 120U
#define STILL_BAND_AT 550U
#define CALM_LEVEL 300U
#define SPEED_IDLE 13U   /* 5 % of the limit */
#define SPEED_LIMIT 242U /* 95 % of the limit */

const uint8_t COMFORT_LIGHT_RGB[COMFORT_LIGHT_COLOURS][3] = {
    {255U, 225U, 189U}, /* warm white */
    {255U, 59U, 48U},   /* red */
    {255U, 138U, 31U},  /* orange */
    {255U, 210U, 31U},  /* yellow */
    {180U, 240U, 42U},  /* lime */
    {63U, 217U, 90U},   /* green */
    {230U, 240U, 255U}, /* cool white */
    {31U, 224U, 192U},  /* turquoise */
    {53U, 208U, 255U},  /* light blue */
    {58U, 107U, 255U},  /* blue */
    {162U, 75U, 255U},  /* violet */
    {255U, 95U, 176U},  /* pink */
};

/* tuned for WS2812 by their light after the sRGB curve (in brackets) */
const uint8_t COMFORT_LIGHT_LED[COMFORT_LIGHT_COLOURS][3] = {
    {255U, 198U, 111U}, /* warm white (255, 147, 41) */
    {255U, 0U, 0U},     /* red */
    {255U, 132U, 0U},   /* orange (255, 60, 0) */
    {255U, 200U, 0U},   /* yellow (255, 150, 0) */
    {159U, 255U, 0U},   /* lime (90, 255, 0) */
    {0U, 255U, 0U},     /* green */
    {228U, 238U, 255U}, /* cool white (200, 220, 255) */
    {0U, 255U, 194U},   /* turquoise (0, 255, 140) */
    {0U, 194U, 255U},   /* light blue (0, 140, 255) */
    {0U, 0U, 255U},     /* blue */
    {174U, 0U, 255U},   /* violet (110, 0, 255) */
    {255U, 0U, 167U},   /* pink (255, 0, 100) */
};

/* the display's picture shows the screen colours, the strips get theirs */
static const uint8_t *colour_of(uint8_t index, const comfort_light_in_t *in)
{
    return in->still ? COMFORT_LIGHT_RGB[index] : COMFORT_LIGHT_LED[index];
}

bool comfort_light_valid(const comfort_light_t *light)
{
    return (light->fx < COMFORT_FX_COUNT) && (light->cabin < COMFORT_LIGHT_COLOURS) &&
           (light->feet < COMFORT_LIGHT_COLOURS) && (light->cabin_bright >= 1U) &&
           (light->cabin_bright <= COMFORT_LIGHT_BRIGHT_MAX) && (light->feet_bright >= 1U) &&
           (light->feet_bright <= COMFORT_LIGHT_BRIGHT_MAX);
}

bool comfort_light_equal(const comfort_light_t *a, const comfort_light_t *b)
{
    return (a->cabin_on == b->cabin_on) && (a->feet_on == b->feet_on) && (a->fx == b->fx) &&
           (a->cabin == b->cabin) && (a->feet == b->feet) && (a->feet_sync == b->feet_sync) &&
           (a->cabin_bright == b->cabin_bright) && (a->feet_bright == b->feet_bright);
}

#define AMBIENT_NIGHT 67U /* about 10 lx */
#define AMBIENT_DAY 191U  /* about 1 000 lx */
#define NIGHT_SCALE 350U

uint32_t comfort_light_ambient(uint8_t ambient)
{
    uint32_t scale = PERMILLE;
    if (ambient == 0U) {
        /* no sensor: as set */
    } else if (ambient <= AMBIENT_NIGHT) {
        scale = NIGHT_SCALE;
    } else if (ambient < AMBIENT_DAY) {
        const uint32_t into = (uint32_t)ambient - AMBIENT_NIGHT;
        scale = NIGHT_SCALE + (((PERMILLE - NIGHT_SCALE) * into) / (AMBIENT_DAY - AMBIENT_NIGHT));
    } else {
        /* daylight: as set */
    }
    return scale;
}

/* a brightness setting in per mille; a still picture never goes very dark and ignores the
 * light around */
static uint32_t scale_of(uint8_t brightness, const comfort_light_in_t *in)
{
    const uint32_t b = brightness;
    uint32_t scale = (PERMILLE * b) / COMFORT_LIGHT_BRIGHT_MAX;
    if (in->still) {
        scale = 350U + ((650U * b) / COMFORT_LIGHT_BRIGHT_MAX);
    } else {
        scale = (scale * comfort_light_ambient(in->ambient)) / PERMILLE;
    }
    return scale;
}

static void set_scaled(uint8_t rgb[3], const uint8_t colour[3], uint32_t level, uint32_t scale)
{
    for (size_t i = 0U; i < 3U; ++i) {
        rgb[i] = (uint8_t)(((uint32_t)colour[i] * level * scale) / (PERMILLE * PERMILLE));
    }
}

static void hue_to_rgb(uint32_t hue, uint8_t rgb[3])
{
    const uint32_t h = hue % 360U;
    const uint32_t sector = h / 60U;
    const uint32_t rise = ((h % 60U) * 255U) / 60U;
    const uint32_t drop = 255U - rise;
    /* which channel takes the full, the changing and the zero value in each 60 degree sector */
    static const uint8_t ORDER[6][3] = {{0U, 1U, 2U}, {1U, 0U, 2U}, {1U, 2U, 0U},
                                        {2U, 1U, 0U}, {2U, 0U, 1U}, {0U, 2U, 1U}};
    uint8_t c[3] = {255U, 0U, 0U};
    c[1] = (uint8_t)(((sector % 2U) == 0U) ? rise : drop);
    for (size_t i = 0U; i < 3U; ++i) {
        rgb[ORDER[sector][i]] = c[i];
    }
}

/* a bright band running from the middle of the dash to the back of the doors, 0..1000 */
static uint32_t band(uint32_t u, const comfort_light_in_t *in, uint32_t period, uint32_t run)
{
    uint32_t pos = STILL_BAND_AT;
    if (!in->still) {
        pos = ((in->t_ms % period) * PERMILLE) / run;
        if (pos > (PERMILLE + BAND_HALF)) {
            return 0U;
        }
        if (in->reverse) {
            pos = (pos > PERMILLE) ? 0U : (PERMILLE - pos);
        }
    }
    const uint32_t dist = (u > pos) ? (u - pos) : (pos - u);
    return (dist >= BAND_HALF) ? 0U : (PERMILLE - ((dist * PERMILLE) / BAND_HALF));
}

/* the cabin effect whatever its switch says, at a given brightness: the feet follow it in their own
 */
static void cabin_colour(const comfort_light_t *light, uint32_t u, const comfort_light_in_t *in,
                         uint32_t scale, uint8_t rgb[3])
{
    const uint32_t at = (u > COMFORT_LIGHT_U_MAX) ? COMFORT_LIGHT_U_MAX : u;
    const uint8_t *colour = colour_of(light->cabin, in);
    const bool moving = !in->still && !in->calm;

    if (light->fx == COMFORT_FX_RAINBOW) {
        const uint32_t shift =
            moving ? (((in->t_ms % RAINBOW_PERIOD_MS) * 360U) / RAINBOW_PERIOD_MS) : 0U;
        uint8_t hue[3];
        hue_to_rgb(((at * RAINBOW_SPAN) / PERMILLE) + 360U - shift, hue);
        set_scaled(rgb, hue, in->calm ? CALM_LEVEL : PERMILLE, scale);
    } else if (in->calm) {
        set_scaled(rgb, colour, CALM_LEVEL, scale);
    } else if (light->fx == COMFORT_FX_WAVE) {
        const uint32_t base = in->still ? 450U : 200U;
        const uint32_t b = band(at, in, WAVE_PERIOD_MS, WAVE_RUN_MS);
        set_scaled(rgb, colour, base + (((PERMILLE - base) * b) / PERMILLE), scale);
    } else if (light->fx == COMFORT_FX_SPEED) {
        uint32_t level;
        if (in->still) {
            level = 800U;
        } else if (in->speed < SPEED_IDLE) {
            level = CALM_LEVEL;
        } else {
            level = 400U + ((600U * (uint32_t)in->speed) / 255U);
            if (in->speed >= SPEED_LIMIT) {
                const uint32_t floor = (level * 6U) / 10U;
                const uint32_t b = band(at, in, SPEED_WAVE_PERIOD_MS, SPEED_WAVE_RUN_MS);
                level = (b > floor) ? b : floor;
            }
        }
        set_scaled(rgb, colour, level, scale);
    } else {
        set_scaled(rgb, colour, PERMILLE, scale);
    }
}

void comfort_light_cabin(const comfort_light_t *light, uint32_t u, const comfort_light_in_t *in,
                         uint8_t rgb[3])
{
    rgb[0] = 0U;
    rgb[1] = 0U;
    rgb[2] = 0U;
    if (light->cabin_on && comfort_light_valid(light)) {
        cabin_colour(light, u, in, scale_of(light->cabin_bright, in), rgb);
    }
}

void comfort_light_feet(const comfort_light_t *light, const comfort_light_in_t *in, uint8_t rgb[3])
{
    rgb[0] = 0U;
    rgb[1] = 0U;
    rgb[2] = 0U;
    if (!light->feet_on || !comfort_light_valid(light)) {
        return;
    }
    const uint32_t scale = scale_of(light->feet_bright, in);
    if (light->feet_sync && (light->fx == COMFORT_FX_RAINBOW)) {
        cabin_colour(light, 0U, in, scale, rgb); /* the colour under the middle of the dash */
        return;
    }
    /* otherwise a steady colour: the feet never run an effect */
    const uint8_t colour = light->feet_sync ? light->cabin : light->feet;
    set_scaled(rgb, colour_of(colour, in), in->calm ? CALM_LEVEL : PERMILLE, scale);
}
