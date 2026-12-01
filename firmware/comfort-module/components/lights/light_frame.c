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

/* The palette and the effects are screen colours (sRGB, as the display shows them); an LED gives
 * light in proportion to its value, so each channel goes through the sRGB curve (gamma 2.2) on its
 * way to the strips. Without it the small parts of a colour show far too strongly: the red
 * (255, 59, 48) looked pink. */
static const uint8_t TO_LIGHT[256] = {
    0U,   0U,   0U,   0U,   0U,   0U,   0U,   0U,   0U,   0U,   0U,   0U,   0U,   0U,   0U,   1U,
    1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   2U,   2U,   2U,   2U,   2U,   2U,   2U,
    3U,   3U,   3U,   3U,   3U,   4U,   4U,   4U,   4U,   5U,   5U,   5U,   5U,   6U,   6U,   6U,
    6U,   7U,   7U,   7U,   8U,   8U,   8U,   9U,   9U,   9U,   10U,  10U,  11U,  11U,  11U,  12U,
    12U,  13U,  13U,  13U,  14U,  14U,  15U,  15U,  16U,  16U,  17U,  17U,  18U,  18U,  19U,  19U,
    20U,  20U,  21U,  22U,  22U,  23U,  23U,  24U,  25U,  25U,  26U,  26U,  27U,  28U,  28U,  29U,
    30U,  30U,  31U,  32U,  33U,  33U,  34U,  35U,  35U,  36U,  37U,  38U,  39U,  39U,  40U,  41U,
    42U,  43U,  43U,  44U,  45U,  46U,  47U,  48U,  49U,  49U,  50U,  51U,  52U,  53U,  54U,  55U,
    56U,  57U,  58U,  59U,  60U,  61U,  62U,  63U,  64U,  65U,  66U,  67U,  68U,  69U,  70U,  71U,
    73U,  74U,  75U,  76U,  77U,  78U,  79U,  81U,  82U,  83U,  84U,  85U,  87U,  88U,  89U,  90U,
    91U,  93U,  94U,  95U,  97U,  98U,  99U,  100U, 102U, 103U, 105U, 106U, 107U, 109U, 110U, 111U,
    113U, 114U, 116U, 117U, 119U, 120U, 121U, 123U, 124U, 126U, 127U, 129U, 130U, 132U, 133U, 135U,
    137U, 138U, 140U, 141U, 143U, 145U, 146U, 148U, 149U, 151U, 153U, 154U, 156U, 158U, 159U, 161U,
    163U, 165U, 166U, 168U, 170U, 172U, 173U, 175U, 177U, 179U, 181U, 182U, 184U, 186U, 188U, 190U,
    192U, 194U, 196U, 197U, 199U, 201U, 203U, 205U, 207U, 209U, 211U, 213U, 215U, 217U, 219U, 221U,
    223U, 225U, 227U, 229U, 231U, 234U, 236U, 238U, 240U, 242U, 244U, 246U, 248U, 251U, 253U, 255U,
};

uint8_t light_gamma(uint8_t v)
{
    return TO_LIGHT[v];
}

static void to_light(uint8_t *rgb, uint32_t leds)
{
    for (uint32_t i = 0U; i < (leds * 3U); ++i) {
        rgb[i] = TO_LIGHT[rgb[i]];
    }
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

    to_light(dash, layout->dash);
    to_light(door, layout->door);
    to_light(feet, layout->feet);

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
