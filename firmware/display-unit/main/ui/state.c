#include "state.h"

#include <math.h>
#include <string.h>

#include "nvs.h"

#define NVS_NAMESPACE "dash"
#define NO_LIMIT_BYTE 0xFFU /* a packed limit that does not limit */
#define THEMES 3U           /* THEME_COUNT in ui_priv.h */

dash_state_t S;

static float clampf(float v, float lo, float hi)
{
    float r = v;
    if (v < lo) {
        r = lo;
    } else if (v > hi) {
        r = hi;
    } else {
        /* in range */
    }
    return r;
}

/* settings are stored in half km/h steps */
static uint32_t to_halves(float kmh)
{
    return (uint32_t)lroundf(kmh * 2.0f);
}

static float from_halves(uint32_t halves)
{
    return (float)halves / 2.0f;
}

/* three limits in the low bytes, NO_LIMIT_BYTE for "макс" */
static uint32_t pack_limits(void)
{
    uint32_t packed = 0U;
    for (uint32_t i = 0U; i < (uint32_t)LEVELS; i++) {
        uint32_t b = NO_LIMIT_BYTE;
        if (S.limits[i] < LIMIT_NONE) {
            b = to_halves(S.limits[i]) & 0xFFU;
        }
        packed |= b << (8U * i);
    }
    return packed;
}

static void unpack_limits(uint32_t packed)
{
    for (uint32_t i = 0U; i < (uint32_t)LEVELS; i++) {
        const uint32_t b = (packed >> (8U * i)) & 0xFFU;
        const float kmh = from_halves(b);
        if ((b == NO_LIMIT_BYTE) || (kmh > S.top_speed)) {
            S.limits[i] = LIMIT_NONE;
        } else {
            S.limits[i] = clampf(kmh, 1.0f, S.top_speed);
        }
    }
}

static void load_settings(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    uint8_t v = 0U;
    if (nvs_get_u8(h, "top", &v) == ESP_OK) {
        S.top_speed = clampf(from_halves(v), TOP_MIN, TOP_MAX);
    }
    if (nvs_get_u8(h, "revlim", &v) == ESP_OK) {
        S.rev_limit = clampf(from_halves(v), 1.0f, REV_MAX);
    }
    uint32_t packed = 0U;
    if (nvs_get_u32(h, "limits", &packed) == ESP_OK) {
        unpack_limits(packed);
    }
    if ((nvs_get_u8(h, "wheel", &v) == ESP_OK) && (v >= 10U) && (v <= 30U)) {
        S.wheel_cm = (int)v;
    }
    if ((nvs_get_u8(h, "bright", &v) == ESP_OK) && (v >= 30U) && (v <= 100U)) {
        S.brightness = (int)v;
    }
    if (nvs_get_u8(h, "autobr", &v) == ESP_OK) {
        S.auto_bright = v != 0U;
    }
    if (nvs_get_u8(h, "ndim", &v) == ESP_OK) {
        S.night_dim = v != 0U;
    }
    if ((nvs_get_u8(h, "theme", &v) == ESP_OK) && (v < THEMES)) {
        S.theme = (int)v;
    }
    char pin[sizeof S.pin];
    size_t n = sizeof pin;
    if (nvs_get_str(h, "pin", pin, &n) == ESP_OK) {
        (void)memcpy(S.pin, pin, sizeof S.pin);
    }
    nvs_close(h);
}

void state_init(void)
{
    (void)memset(&S, 0, sizeof(S));
    S.pedal_kmh = 4.0f;
    S.gear = GEAR_D;
    S.level = 2;
    S.battery = 78.0f;
    S.lights = true;
    S.temp_l = 38.0f;
    S.temp_r = 41.0f;
    S.limits[0] = 3.0f;
    S.limits[1] = 5.0f;
    S.limits[2] = LIMIT_NONE;
    S.rev_limit = 3.0f;
    S.top_speed = 10.0f;
    S.wheel_cm = 18;
    S.brightness = 100;
    S.night_dim = true;
    (void)strcpy(S.pin, "1234");
    S.odo = 42.0f;
    S.trip = 1.4f;        /* demo value; the real one resets daily */
    S.outdoor_ok = false; /* until the BME280 answers */
    S.lux_ok = false;
    S.demo = true;
    load_settings();
}

esp_err_t state_save_settings(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_u32(h, "limits", pack_limits());
    if (err == ESP_OK) {
        err = nvs_set_u8(h, "top", (uint8_t)to_halves(S.top_speed));
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(h, "revlim", (uint8_t)to_halves(S.rev_limit));
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(h, "wheel", (uint8_t)S.wheel_cm);
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(h, "bright", (uint8_t)S.brightness);
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(h, "autobr", S.auto_bright ? 1U : 0U);
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(h, "ndim", S.night_dim ? 1U : 0U);
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(h, "theme", (uint8_t)S.theme);
    }
    if (err == ESP_OK) {
        err = nvs_set_str(h, "pin", S.pin);
    }
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err;
}

float state_effective_limit(void)
{
    const float lim = S.limits[S.level - 1];
    return (S.gear == GEAR_R) ? fminf(lim, S.rev_limit) : lim;
}

float state_scale_end(void)
{
    return fminf(state_effective_limit(), S.top_speed);
}

int state_auto_brightness(float lux, int current)
{
    const float share = fminf(1.0f, log10f(1.0f + fmaxf(0.0f, lux)) / 4.0f);
    const float pct = 30.0f + (70.0f * share);
    if (fabsf(pct - (float)current) < 4.0f) {
        return current; /* a little less or more light: the screen stays */
    }
    const int b = (int)lroundf(pct / 5.0f) * 5;
    return (b < 30) ? 30 : ((b > 100) ? 100 : b);
}

uint8_t state_ambient_level(void)
{
    uint8_t level = 0U;
    if (S.lux_ok && S.night_dim) {
        const float share = fminf(1.0f, log10f(1.0f + fmaxf(0.0f, S.lux)) / 4.0f);
        const long v = 1L + lroundf(254.0f * share);
        level = (uint8_t)v;
    }
    return level;
}

bool state_no_limit(float limit)
{
    return limit > S.top_speed;
}

void state_set_limit(int level_index, float kmh)
{
    if ((level_index < 0) || (level_index >= LEVELS)) {
        return;
    }
    const float v = (kmh > S.top_speed) ? LIMIT_NONE : clampf(kmh, 1.0f, S.top_speed);
    S.limits[level_index] = v;
    for (int j = level_index + 1; j < LEVELS; j++) {
        S.limits[j] = fmaxf(S.limits[j], v);
    }
    for (int j = 0; j < level_index; j++) {
        S.limits[j] = fminf(S.limits[j], v);
    }
}

void state_set_rev_limit(float kmh)
{
    S.rev_limit = clampf(kmh, 1.0f, REV_MAX);
}

void state_set_top_speed(float kmh)
{
    S.top_speed = clampf(kmh, TOP_MIN, TOP_MAX);
    for (int i = 0; i < LEVELS; i++) {
        if (S.limits[i] < LIMIT_NONE) {
            S.limits[i] = fminf(S.limits[i], S.top_speed);
        }
    }
}

void state_tick(float dt, bool running)
{
    if (S.demo && running) {
        S.demo_t += dt;
        const float p = (4.5f + (4.0f * sinf(S.demo_t * 0.45f))) + (1.5f * sinf(S.demo_t * 1.3f));
        S.pedal_kmh = fmaxf(0.0f, roundf(p * 2.0f) / 2.0f);
    }

    const float eff = state_effective_limit();
    const bool moving = (S.gear != GEAR_N) && !S.charging && !S.can_lost && !S.stop;
    const float target = moving ? fminf(S.pedal_kmh, eff) : 0.0f;
    S.at_limit = moving && (S.pedal_kmh > (eff + 0.05f));
    S.speed += (target - S.speed) * fminf(1.0f, dt * 2.5f);
    if (S.speed < 0.02f) {
        S.speed = 0.0f;
    }

    if (running) {
        const float km = (S.speed * dt) / 3600.0f;
        S.trip += km;
        S.odo += km;
        if (S.demo) {
            S.battery = fmaxf(0.0f, S.battery - (S.speed * dt * 0.06f));
        }
        const float heat = 30.0f + (S.speed * 4.2f);
        S.temp_l += (heat - S.temp_l) * dt * 0.04f;
        S.temp_r += ((heat + 3.0f) - S.temp_r) * dt * 0.04f;
        if (S.charging) {
            S.battery = fminf(100.0f, S.battery + (dt * 0.8f));
        }
    }
    S.battery = clampf(S.battery, 0.0f, 100.0f);
}
