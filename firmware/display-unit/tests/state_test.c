#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <string.h>

#include "nvs.h"
#include "state.h"

static int near(float a, float b)
{
    return fabsf(a - b) < 0.001f;
}

static void test_defaults(void)
{
    fake_nvs_reset();
    state_init();
    assert(near(S.limits[0], 3.0f) && near(S.limits[1], 5.0f));
    assert(state_no_limit(S.limits[2])); /* the cheetah starts at "макс" */
    assert(near(S.top_speed, 10.0f) && near(S.rev_limit, 3.0f));
    assert(strcmp(S.pin, "1234") == 0);
}

static void test_limits_keep_order_and_snap_to_max(void)
{
    fake_nvs_reset();
    state_init();
    state_set_limit(0, 7.0f); /* the turtle above the hare pushes the hare up */
    assert(near(S.limits[0], 7.0f) && near(S.limits[1], 7.0f) && state_no_limit(S.limits[2]));
    state_set_limit(2, 4.0f); /* the cheetah below both pulls them down */
    assert(near(S.limits[0], 4.0f) && near(S.limits[1], 4.0f) && near(S.limits[2], 4.0f));
    state_set_limit(1, 10.5f); /* past the top speed: "макс", and the cheetah follows */
    assert(state_no_limit(S.limits[1]) && state_no_limit(S.limits[2]) && near(S.limits[0], 4.0f));
    state_set_limit(0, 0.0f); /* never below 1 km/h */
    assert(near(S.limits[0], 1.0f));
    state_set_limit(3, 5.0f); /* no fourth level: nothing changes */
    assert(near(S.limits[0], 1.0f));
}

static void test_top_speed(void)
{
    fake_nvs_reset();
    state_init();
    state_set_limit(1, 8.0f);
    state_set_top_speed(6.5f); /* finite limits fit under it, "макс" stays */
    assert(near(S.top_speed, 6.5f) && near(S.limits[0], 3.0f) && near(S.limits[1], 6.5f));
    assert(state_no_limit(S.limits[2]));
    state_set_top_speed(2.0f);
    assert(near(S.top_speed, TOP_MIN));
    state_set_top_speed(40.0f);
    assert(near(S.top_speed, TOP_MAX));
}

static void test_effective_limit_and_scale(void)
{
    fake_nvs_reset();
    state_init();
    S.level = 3;
    S.gear = GEAR_D;
    assert(state_no_limit(state_effective_limit()));
    assert(near(state_scale_end(), 10.0f)); /* "макс": the scale ends at the top speed */
    S.gear = GEAR_R;
    assert(near(state_effective_limit(), 3.0f)); /* reverse keeps its own limit */
    state_set_rev_limit(9.0f);
    assert(near(S.rev_limit, REV_MAX));
    S.level = 1;
    assert(near(state_effective_limit(), 3.0f)); /* and is never faster than the level */
}

static void test_save_and_load(void)
{
    fake_nvs_reset();
    state_init();
    state_set_top_speed(12.0f);
    state_set_limit(0, 2.5f);
    state_set_limit(1, 11.5f);
    state_set_limit(2, 12.5f); /* "макс" */
    state_set_rev_limit(4.5f);
    S.wheel_cm = 22;
    S.brightness = 60;
    S.theme = 2;
    assert(state_save_settings() == ESP_OK);

    state_init(); /* defaults first, then what NVS holds */
    assert(near(S.top_speed, 12.0f) && near(S.rev_limit, 4.5f));
    assert(near(S.limits[0], 2.5f) && near(S.limits[1], 11.5f) && state_no_limit(S.limits[2]));
    assert(S.wheel_cm == 22 && S.brightness == 60 && S.theme == 2);
}

static void test_bad_values_are_ignored(void)
{
    fake_nvs_reset();
    fake_nvs_put_u8("wheel", 99U);
    fake_nvs_put_u8("bright", 5U);
    fake_nvs_put_u8("theme", 7U);
    fake_nvs_put_u8("top", 60U); /* 30 km/h: clamped to the top */
    state_init();
    assert(S.wheel_cm == 18 && S.brightness == 100 && S.theme == 0);
    assert(near(S.top_speed, TOP_MAX));
}

static void test_failed_save_is_reported(void)
{
    fake_nvs_reset();
    state_init();
    fake_nvs_fail_writes(1);
    assert(state_save_settings() != ESP_OK);
}

static void test_speed_follows_the_limit(void)
{
    fake_nvs_reset();
    state_init();
    S.demo = false;
    S.level = 1;
    S.pedal_kmh = 8.0f;
    for (int i = 0; i < 200; i++) {
        state_tick(0.05f, true);
    }
    assert(near(S.speed, 3.0f) && S.at_limit);
    S.gear = GEAR_N;
    for (int i = 0; i < 200; i++) {
        state_tick(0.05f, true);
    }
    assert(S.speed == 0.0f && !S.at_limit);
}

static void test_auto_brightness(void)
{
    assert(state_auto_brightness(0.0f, 100) == 30);     /* dark */
    assert(state_auto_brightness(20000.0f, 30) == 100); /* daylight */
    assert(state_auto_brightness(300.0f, 30) == 75);    /* a room */
    assert(state_auto_brightness(300.0f, 73) == 73);    /* close enough: no step */
    assert(state_auto_brightness(-5.0f, 50) == 30);
    int last = 0;
    for (float lux = 0.5f; lux < 50000.0f; lux *= 2.0f) { /* more light, never darker */
        const int b = state_auto_brightness(lux, last);
        assert(b >= last && b >= 30 && b <= 100 && (b % 5) == 0);
        last = b;
    }
}

static void test_ambient_level(void)
{
    fake_nvs_reset();
    state_init();
    assert(state_ambient_level() == 0U); /* no sensor */
    S.lux_ok = true;
    S.lux = 0.0f;
    assert(state_ambient_level() == 1U);
    S.lux = 1.0f;
    assert(state_ambient_level() >= 19U && state_ambient_level() <= 21U);
    S.lux = 100.0f;
    assert(state_ambient_level() >= 127U && state_ambient_level() <= 129U);
    S.lux = 50000.0f;
    assert(state_ambient_level() == 255U);
    S.night_dim = false; /* the parents turned it off: the strips stay as chosen */
    assert(state_ambient_level() == 0U);
    assert(state_save_settings() == ESP_OK);
    state_init();
    assert(!S.night_dim);
}

static void test_auto_brightness_is_saved(void)
{
    fake_nvs_reset();
    state_init();
    assert(!S.auto_bright && !S.outdoor_ok && !S.lux_ok); /* no demo values for the sensors */
    assert(S.night_dim);
    S.auto_bright = true;
    assert(state_save_settings() == ESP_OK);
    state_init();
    assert(S.auto_bright);
}

int main(void)
{
    test_auto_brightness();
    test_ambient_level();
    test_auto_brightness_is_saved();
    test_defaults();
    test_limits_keep_order_and_snap_to_max();
    test_top_speed();
    test_effective_limit_and_scale();
    test_save_and_load();
    test_bad_values_are_ignored();
    test_failed_save_is_reported();
    test_speed_follows_the_limit();
    return 0;
}
