#ifndef COMFORT_MODULE_CONSOLE_COMMAND_H
#define COMFORT_MODULE_CONSOLE_COMMAND_H

#include <stdint.h>

typedef enum {
    CONSOLE_NONE = 0, /* empty line */
    CONSOLE_RADIO,    /* cmd and arg are a comfort_cmd_t command */
    CONSOLE_FAV,      /* toggle the current station */
    CONSOLE_LIST,
    CONSOLE_STATUS,
    CONSOLE_LIGHT, /* cmd and arg are a light command */
    CONSOLE_LIGHT_STATUS,
    CONSOLE_LIGHT_TEST, /* every LED in rgb */
    CONSOLE_LIGHT_RUN,  /* one LED running along each strip */
    CONSOLE_LIGHT_STOP, /* back to the effect */
    CONSOLE_HELP        /* not understood */
} console_action_t;

typedef struct {
    console_action_t action;
    uint8_t cmd;
    int16_t arg;
    uint8_t rgb[3];
} console_command_t;

/* radio: f 101.6 | + | - | u | d | n | p | v 0..15 | m | scan | stop | fav | list | st
 * light: lt | lt cabin on|off | lt feet on|off | lt fx solid|rainbow|wave|speed |
 * lt c 0..11 | lt f 0..11 | lt sync | lt b 1..10 | lt fb 1..10 | lt test R G B | lt run | lt stop
 */
console_command_t console_parse(const char *line);

#endif
