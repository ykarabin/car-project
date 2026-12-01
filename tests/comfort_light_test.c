#undef NDEBUG
#include <assert.h>

#include "comfort_light.h"

static comfort_light_t light(uint8_t fx)
{
    const comfort_light_t l = {.cabin_on = true,
                               .feet_on = true,
                               .fx = fx,
                               .cabin = 1U,
                               .feet = 9U,
                               .feet_sync = true,
                               .cabin_bright = 10U,
                               .feet_bright = 10U};
    return l;
}

static void test_solid_and_brightness(void)
{
    comfort_light_t l = light(COMFORT_FX_SOLID);
    const comfort_light_in_t in = {0};
    uint8_t rgb[3];
    comfort_light_cabin(&l, 500U, &in, rgb);
    /* red at full brightness: pure on the strips, the screen colour in the display's picture */
    assert(rgb[0] == 255U && rgb[1] == 0U && rgb[2] == 0U);
    const comfort_light_in_t still = {.still = true};
    comfort_light_cabin(&l, 500U, &still, rgb);
    assert(rgb[0] == 255U && rgb[1] == 59U && rgb[2] == 48U);
    l.cabin_bright = 5U;
    comfort_light_cabin(&l, 500U, &in, rgb);
    assert(rgb[0] == 127U);
    l.cabin_on = false;
    comfort_light_cabin(&l, 500U, &in, rgb);
    assert(rgb[0] == 0U && rgb[1] == 0U && rgb[2] == 0U);
    l.cabin_on = true;
    l.cabin = COMFORT_LIGHT_COLOURS; /* invalid settings stay dark */
    comfort_light_cabin(&l, 500U, &in, rgb);
    assert(rgb[0] == 0U);
}

static void test_rainbow_is_symmetric_in_u_and_moves(void)
{
    const comfort_light_t l = light(COMFORT_FX_RAINBOW);
    comfort_light_in_t in = {0};
    uint8_t a[3];
    uint8_t b[3];
    comfort_light_cabin(&l, 0U, &in, a);
    assert(a[0] == 255U && a[1] == 0U && a[2] == 0U); /* hue 0 in the middle at t = 0 */
    comfort_light_cabin(&l, 1000U, &in, b);
    assert(!(b[0] == a[0] && b[1] == a[1] && b[2] == a[2]));
    in.t_ms = 2000U; /* a quarter period later the middle has moved on */
    comfort_light_cabin(&l, 0U, &in, b);
    assert(!(b[0] == a[0] && b[1] == a[1] && b[2] == a[2]));
    in.t_ms = 8000U; /* a full period */
    comfort_light_cabin(&l, 0U, &in, b);
    assert(b[0] == a[0] && b[1] == a[1] && b[2] == a[2]);
}

static void test_wave_band_runs_and_reverses(void)
{
    const comfort_light_t l = light(COMFORT_FX_WAVE);
    comfort_light_in_t in = {.t_ms = 1250U}; /* the band is half way, u = 500 */
    uint8_t at[3];
    uint8_t off[3];
    comfort_light_cabin(&l, 500U, &in, at);
    comfort_light_cabin(&l, 100U, &in, off);
    assert(at[0] == 255U && off[0] == 51U); /* full in the band, 20 % elsewhere */
    in.reverse = true;
    in.t_ms = 250U; /* 10 % of the run, from the back: u = 900 */
    comfort_light_cabin(&l, 900U, &in, at);
    assert(at[0] == 255U);
    in.reverse = false;
    in.t_ms = 3400U; /* the pause after the run */
    comfort_light_cabin(&l, 950U, &in, at);
    assert(at[0] == 51U);
}

static void test_speed_and_calm(void)
{
    const comfort_light_t l = light(COMFORT_FX_SPEED);
    comfort_light_in_t in = {0};
    uint8_t rgb[3];
    comfort_light_cabin(&l, 300U, &in, rgb);
    assert(rgb[0] == 76U); /* parked: 30 % */
    in.speed = 128U;
    comfort_light_cabin(&l, 300U, &in, rgb);
    assert(rgb[0] > 76U && rgb[0] < 255U);
    in.calm = true; /* an alert: steady 30 % whatever the effect */
    comfort_light_cabin(&l, 300U, &in, rgb);
    assert(rgb[0] == 76U);
}

static void test_still_picture_is_readable(void)
{
    comfort_light_t l = light(COMFORT_FX_WAVE);
    l.cabin_bright = 1U;
    const comfort_light_in_t still = {.still = true};
    uint8_t rgb[3];
    comfort_light_cabin(&l, 100U, &still, rgb);
    assert(rgb[0] > 40U); /* a dim setting still shows on the display */
}

static void test_feet(void)
{
    comfort_light_t l = light(COMFORT_FX_WAVE);
    const comfort_light_in_t in = {.t_ms = 1250U};
    uint8_t rgb[3];
    comfort_light_feet(&l, &in, rgb);
    assert(rgb[0] == 255U && rgb[1] == 0U); /* synced: the cabin colour, steady */
    l.feet_sync = false;
    comfort_light_feet(&l, &in, rgb);
    assert(rgb[0] == 0U && rgb[2] == 255U); /* own colour: blue */
    l.fx = COMFORT_FX_RAINBOW;
    l.feet_sync = true;
    comfort_light_feet(&l, &in, rgb);
    uint8_t mid[3];
    comfort_light_cabin(&l, 0U, &in, mid);
    assert(rgb[0] == mid[0] && rgb[1] == mid[1] && rgb[2] == mid[2]);
}

static void test_zone_switches(void)
{
    comfort_light_t l = light(COMFORT_FX_RAINBOW);
    const comfort_light_in_t in = {.t_ms = 500U};
    uint8_t cabin[3];
    uint8_t feet[3];
    comfort_light_cabin(&l, 0U, &in, cabin);
    l.feet_on = false;
    comfort_light_feet(&l, &in, feet);
    assert(feet[0] == 0U && feet[1] == 0U && feet[2] == 0U);
    l.feet_on = true;
    l.cabin_on = false;
    uint8_t dark[3];
    comfort_light_cabin(&l, 0U, &in, dark);
    assert(dark[0] == 0U && dark[1] == 0U && dark[2] == 0U);
    comfort_light_feet(&l, &in, feet); /* still the rainbow colour under the dark dash */
    assert(feet[0] == cabin[0] && feet[1] == cabin[1] && feet[2] == cabin[2]);
}

static void test_zone_brightness(void)
{
    comfort_light_t l = light(COMFORT_FX_SOLID);
    l.feet_bright = 5U;
    const comfort_light_in_t in = {0};
    uint8_t cabin[3];
    uint8_t feet[3];
    comfort_light_cabin(&l, 0U, &in, cabin);
    comfort_light_feet(&l, &in, feet); /* the cabin colour at the feet's own brightness */
    assert(cabin[0] == 255U && feet[0] == 127U);
    l.fx = COMFORT_FX_RAINBOW;
    l.cabin_bright = 2U;
    l.feet_bright = 10U;
    comfort_light_feet(&l, &in, feet);
    assert(feet[0] == 255U);
}

static void test_ambient(void)
{
    assert(comfort_light_ambient(COMFORT_AMBIENT_UNKNOWN) == 1000U);
    assert(comfort_light_ambient(20U) == 350U);   /* about 1 lx */
    assert(comfort_light_ambient(255U) == 1000U); /* daylight */
    const uint32_t room = comfort_light_ambient(128U);
    assert(room > 350U && room < 1000U);
    uint32_t last = 0U;
    for (uint32_t a = 1U; a <= 255U; ++a) {
        const uint32_t s = comfort_light_ambient((uint8_t)a);
        assert(s >= last);
        last = s;
    }

    /* at night the strips dim, a still picture for the display does not */
    const comfort_light_t l = light(COMFORT_FX_SOLID);
    comfort_light_in_t in = {0};
    uint8_t day[3];
    uint8_t night[3];
    comfort_light_cabin(&l, 500U, &in, day);
    in.ambient = 20U;
    comfort_light_cabin(&l, 500U, &in, night);
    assert(night[0] < day[0] && (night[0] * 100U) / day[0] <= 36U);
    comfort_light_in_t still = {.still = true};
    comfort_light_cabin(&l, 500U, &still, day);
    still.ambient = 20U;
    comfort_light_cabin(&l, 500U, &still, night);
    assert(night[0] == day[0]);
}

static void test_led_colours_are_clean(void)
{
    /* where the screen colour has a small part, the strip colour has none */
    for (uint32_t i = 0U; i < COMFORT_LIGHT_COLOURS; ++i) {
        for (uint32_t c = 0U; c < 3U; ++c) {
            const uint8_t v = COMFORT_LIGHT_LED[i][c];
            assert((v == 0U) || (v >= 100U));
        }
    }
}

static void test_equal(void)
{
    const comfort_light_t a = light(COMFORT_FX_WAVE);
    comfort_light_t b = a;
    assert(comfort_light_equal(&a, &b));
    b.feet_bright = 9U;
    assert(!comfort_light_equal(&a, &b));
    b = a;
    b.feet_sync = false;
    assert(!comfort_light_equal(&a, &b));
}

int main(void)
{
    test_equal();
    test_led_colours_are_clean();
    test_ambient();
    test_solid_and_brightness();
    test_zone_switches();
    test_zone_brightness();
    test_rainbow_is_symmetric_in_u_and_moves();
    test_wave_band_runs_and_reverses();
    test_speed_and_calm();
    test_still_picture_is_readable();
    test_feet();
    return 0;
}
