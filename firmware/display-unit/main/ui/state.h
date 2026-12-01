#pragma once
/* Display unit data model. In the car these values will come from the CAN bus;
 * for now state_tick() simulates them (same model as the web prototype). */

#include <stdbool.h>
#include <stdint.h>

typedef enum { GEAR_R, GEAR_N, GEAR_D } gear_t;
typedef enum { TURN_OFF, TURN_LEFT, TURN_RIGHT, TURN_HAZARD } turn_t;
typedef enum { ALERT_NONE, ALERT_LOWBAT, ALERT_OVERHEAT, ALERT_CAN } alert_t;

#define LIMIT_NONE 1000.0f   /* a level that does not limit the speed */
#define TOP_MIN 5.0f
#define TOP_MAX 15.0f
#define REV_MAX 6.0f

typedef struct {
    /* inputs (CAN in the real car) */
    float pedal;          /* requested speed, km/h */
    gear_t gear;
    int level;            /* 1..3, chosen by the parents */
    float battery;        /* % */
    bool lights, remote, charging, can_lost;
    bool stop;            /* overheat alert: motors held */
    turn_t turn;          /* turn signals / hazard lights */
    bool fault;           /* generic error: lights the check-engine telltale */
    float temp_l, temp_r; /* motor temperature, C */

    /* settings (stored in NVS) */
    float limits[3];      /* km/h per level; LIMIT_NONE above the top speed: "макс" */
    float rev_limit;      /* km/h in reverse, never above the level's own */
    float top_speed;      /* km/h the car really reaches: the end of the scale (Калібрування) */
    int wheel_cm;
    int brightness;       /* % */
    int theme;            /* gauge theme, see theme_t in ui_priv.h */
    char pin[5];

    /* derived / simulated */
    float speed;          /* actual, km/h */
    bool at_limit;
    float odo, trip;      /* km */
    float outdoor;        /* outside temperature, C */
    bool outdoor_ok;      /* an outdoor sensor is connected */
    bool demo;
    float demo_t;
} dash_state_t;

extern dash_state_t S;

void state_init(void);
void state_save_settings(void);
/* advance the simulation by dt seconds; alerts and level changes come only from the demo scenes */
void state_tick(float dt, bool running);
float state_effective_limit(void);   /* LIMIT_NONE when nothing limits */
float state_scale_end(void);         /* where the speed scale ends: the limit, at most the top speed */
