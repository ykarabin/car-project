#ifndef DISPLAY_UNIT_STATE_H
#define DISPLAY_UNIT_STATE_H
/* Display unit data model. In the car these values will come from the CAN bus;
 * for now state_tick() simulates them (same model as the web prototype). Only the LVGL task
 * touches it. */

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef enum { GEAR_R, GEAR_N, GEAR_D } gear_t;
typedef enum { TURN_OFF, TURN_LEFT, TURN_RIGHT, TURN_HAZARD } turn_t;
typedef enum { ALERT_NONE, ALERT_LOWBAT, ALERT_OVERHEAT, ALERT_CAN } alert_t;

#define LEVELS 3
#define LIMIT_NONE 1000.0f /* a level that does not limit the speed */
#define TOP_MIN 5.0f
#define TOP_MAX 15.0f
#define REV_MAX 6.0f

typedef struct {
    /* inputs (CAN in the real car) */
    float pedal_kmh; /* requested speed, km/h */
    gear_t gear;
    int level;     /* 1..3, chosen by the parents */
    float battery; /* % */
    bool lights;
    bool remote;
    bool charging;
    bool can_lost;
    bool stop;    /* overheat alert: motors held */
    turn_t turn;  /* turn signals / hazard lights */
    bool fault;   /* generic error: lights the check-engine telltale */
    float temp_l; /* motor temperatures, C */
    float temp_r;

    /* settings (stored in NVS) */
    float limits[LEVELS]; /* km/h per level; LIMIT_NONE above the top speed: "макс" */
    float rev_limit;      /* km/h in reverse, never above the level's own */
    float top_speed;      /* km/h the car really reaches: the end of the scale (Калібрування) */
    int wheel_cm;
    int brightness;   /* %, set by hand */
    bool auto_bright; /* follow the light sensor instead */
    bool night_dim;   /* the comfort module dims the strips in the dark */
    int theme;        /* gauge theme, THEME_* in ui_priv.h */
    char pin[5];

    /* derived / simulated */
    float speed; /* actual, km/h */
    bool at_limit;
    float odo; /* km */
    float trip;
    float outdoor;   /* outside temperature, C (BME280) */
    bool outdoor_ok; /* the BME280 answers */
    float humidity;  /* % RH */
    float pressure;  /* hPa */
    float lux;       /* ambient light (VEML7700) */
    bool lux_ok;     /* the VEML7700 answers */
    bool demo;
    float demo_t;
} dash_state_t;

extern dash_state_t S;

void state_init(void);
esp_err_t state_save_settings(void);
/* advance the simulation by dt seconds; alerts and level changes come only from the demo scenes */
void state_tick(float dt, bool running);
float state_effective_limit(void); /* LIMIT_NONE when nothing limits */
float state_scale_end(void);      /* where the speed scale ends: the limit, at most the top speed */
bool state_no_limit(float limit); /* past the top speed: "макс" */
/* the screen brightness for the ambient light, 30..100 % in 5 % steps: 30 % in the dark, full at
 * 10 000 lx and up; it moves only when the light changes enough to be worth it */
int state_auto_brightness(float lux, int current);
/* the light sensor for the comfort module (COMFORT_AMBIENT_*): 0 without it or with night_dim off,
 * so the strips stay as chosen */
uint8_t state_ambient_level(void);

/* settings: a level's limit (past the top speed it becomes LIMIT_NONE; turtle <= hare <= cheetah
 * stays true), the reverse limit and the top speed (finite limits fit under it) */
void state_set_limit(int level_index, float kmh);
void state_set_rev_limit(float kmh);
void state_set_top_speed(float kmh);

#endif
