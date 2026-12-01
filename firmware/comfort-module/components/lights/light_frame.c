#include "light_frame.h"

#include <stddef.h>

#define PERMILLE 1000U
#define SCALE_ONE 1024U

/* share of the effect path taken by half of the dash, per mille */
static uint32_t dash_share(const light_layout_t *layout)
{
    const uint32_t half = layout->dash / 2U;
    return ((half + layout->door) == 0U) ? 0U : ((half * PERMILLE) / (half + layout->door));
}

uint32_t light_dash_u(const light_layout_t *layout, uint32_t i)
{
    if (layout->dash < 2U) {
        return 0U;
    }
    const uint32_t last = layout->dash - 1U;
    const uint32_t twice = i * 2U;
    const uint32_t off = (twice > last) ? (twice - last) : (last - twice);
    return (off * dash_share(layout)) / last;
}

uint32_t light_door_u(const light_layout_t *layout, uint32_t i)
{
    const uint32_t share = dash_share(layout);
    if (layout->door == 0U) {
        return share;
    }
    return share + ((((i * 2U) + 1U) * (PERMILLE - share)) / (layout->door * 2U));
}

static uint32_t strip_ma(const light_layout_t *layout, const uint8_t *rgb, uint32_t leds)
{
    uint32_t sum = 0U;
    for (uint32_t i = 0U; i < (leds * 3U); ++i) {
        sum += rgb[i];
    }
    return (sum * layout->ma_per_channel) / 255U;
}

static void scale(uint8_t *rgb, uint32_t leds, uint32_t factor)
{
    for (uint32_t i = 0U; i < (leds * 3U); ++i) {
        rgb[i] = (uint8_t)(((uint32_t)rgb[i] * factor) / SCALE_ONE);
    }
}

uint32_t light_frame(const light_layout_t *layout, const comfort_light_t *light,
                     const comfort_light_in_t *in, uint8_t *dash, uint8_t *door, uint8_t *feet)
{
    for (uint32_t i = 0U; i < layout->dash; ++i) {
        comfort_light_cabin(light, light_dash_u(layout, i), in, &dash[i * 3U]);
    }
    for (uint32_t i = 0U; i < layout->door; ++i) {
        comfort_light_cabin(light, light_door_u(layout, i), in, &door[i * 3U]);
    }
    uint8_t foot[3];
    comfort_light_feet(light, in, foot);
    for (uint32_t i = 0U; i < layout->feet; ++i) {
        feet[i * 3U] = foot[0];
        feet[(i * 3U) + 1U] = foot[1];
        feet[(i * 3U) + 2U] = foot[2];
    }

    const uint32_t total = strip_ma(layout, dash, layout->dash) +
                           (strip_ma(layout, door, layout->door) * layout->door_strips) +
                           (strip_ma(layout, feet, layout->feet) * layout->feet_strips);
    if (total <= layout->limit_ma) {
        return total;
    }
    const uint32_t factor = (layout->limit_ma * SCALE_ONE) / total;
    scale(dash, layout->dash, factor);
    scale(door, layout->door, factor);
    scale(feet, layout->feet, factor);
    return (total * factor) / SCALE_ONE;
}
