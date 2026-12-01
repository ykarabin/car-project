#undef NDEBUG
#include <assert.h>
#include <string.h>

#include "light_frame.h"

static const light_layout_t LAYOUT = {.dash = 80U,
                                      .door = 30U,
                                      .feet = 4U,
                                      .door_strips = 2U,
                                      .feet_strips = 2U,
                                      .ma_per_channel = 20U,
                                      .limit_ma = 4000U};

static uint8_t dash[80U * 3U];
static uint8_t door[30U * 3U];
static uint8_t feet[4U * 3U];

static void test_positions(void)
{
    /* half the dash is 40 LEDs against 30 on a door: the dash ends at u = 571 */
    assert(light_dash_u(&LAYOUT, 0U) == 571U && light_dash_u(&LAYOUT, 79U) == 571U);
    assert(light_dash_u(&LAYOUT, 39U) ==
           light_dash_u(&LAYOUT, 40U)); /* symmetric around the middle */
    assert(light_dash_u(&LAYOUT, 39U) < 10U);
    assert(light_door_u(&LAYOUT, 0U) > 571U && light_door_u(&LAYOUT, 29U) < 1000U);
    assert(light_door_u(&LAYOUT, 0U) < light_door_u(&LAYOUT, 15U));
}

static void test_mirror_symmetry(void)
{
    const comfort_light_t light = {.cabin_on = true,
                                   .feet_on = true,
                                   .fx = COMFORT_FX_RAINBOW,
                                   .cabin = 0U,
                                   .feet = 0U,
                                   .feet_sync = true,
                                   .cabin_bright = 3U,
                                   .feet_bright = 3U};
    const comfort_light_in_t in = {.t_ms = 1234U};
    (void)light_frame(&LAYOUT, &light, &in, dash, door, feet);
    for (uint32_t i = 0U; i < 40U; ++i) {
        assert(memcmp(&dash[i * 3U], &dash[(79U - i) * 3U], 3U) == 0);
    }
}

static void test_current_limit(void)
{
    const comfort_light_t white = {.cabin_on = true,
                                   .feet_on = true,
                                   .fx = COMFORT_FX_SOLID,
                                   .cabin = 6U,
                                   .feet = 6U,
                                   .feet_sync = true,
                                   .cabin_bright = 10U,
                                   .feet_bright = 10U};
    const comfort_light_in_t in = {0};
    /* cool white at full on 148 LEDs is about 8.3 A: the frame is dimmed to the 4 A limit */
    const uint32_t ma = light_frame(&LAYOUT, &white, &in, dash, door, feet);
    assert(ma <= 4000U && ma > 3800U);
    assert(dash[0] < 200U);

    const comfort_light_t dim = {.cabin_on = true,
                                 .feet_on = true,
                                 .fx = COMFORT_FX_SOLID,
                                 .cabin = 1U,
                                 .feet = 1U,
                                 .feet_sync = true,
                                 .cabin_bright = 2U,
                                 .feet_bright = 2U};
    const uint32_t low = light_frame(&LAYOUT, &dim, &in, dash, door, feet);
    /* under the limit: only the sRGB curve, 20 % of red is 3 % of its light */
    assert(low < 1000U && dash[0] == light_gamma(51U) && dash[0] == 7U);

    const comfort_light_t off = {.cabin_on = false,
                                 .feet_on = false,
                                 .fx = COMFORT_FX_SOLID,
                                 .cabin = 1U,
                                 .feet = 1U,
                                 .feet_sync = true,
                                 .cabin_bright = 10U,
                                 .feet_bright = 10U};
    assert(light_frame(&LAYOUT, &off, &in, dash, door, feet) == 0U);

    comfort_light_t feet_only = dim;
    feet_only.cabin_on = false;
    const uint32_t ma_feet = light_frame(&LAYOUT, &feet_only, &in, dash, door, feet);
    assert(ma_feet > 0U && dash[0] == 0U && door[0] == 0U && feet[0] == light_gamma(51U));
}

static void test_gamma(void)
{
    assert(light_gamma(0U) == 0U && light_gamma(255U) == 255U);
    for (uint32_t v = 1U; v < 256U; ++v) {
        assert(light_gamma((uint8_t)v) >= light_gamma((uint8_t)(v - 1U)));
    }
    assert(light_gamma(128U) > 50U &&
           light_gamma(128U) < 60U); /* half on screen, a fifth of light */

    /* the palette red reaches the strip as red, not pink: its green and blue all but go */
    const comfort_light_t red = {.cabin_on = true,
                                 .feet_on = true,
                                 .fx = COMFORT_FX_SOLID,
                                 .cabin = 1U,
                                 .feet = 1U,
                                 .feet_sync = true,
                                 .cabin_bright = 10U,
                                 .feet_bright = 10U};
    const comfort_light_in_t in = {0};
    (void)light_frame(&LAYOUT, &red, &in, dash, door, feet);
    assert(dash[0] == 255U && dash[1] < 12U && dash[2] < 8U);
}

int main(void)
{
    test_gamma();
    test_positions();
    test_mirror_symmetry();
    test_current_limit();
    return 0;
}
