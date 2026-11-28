#ifndef COMFORT_MODULE_CONSOLE_COMMAND_H
#define COMFORT_MODULE_CONSOLE_COMMAND_H

#include <stdint.h>

typedef enum {
    CONSOLE_NONE = 0, /* empty line */
    CONSOLE_RADIO,    /* cmd and arg are a comfort_cmd_t command */
    CONSOLE_FAV,      /* toggle the current station */
    CONSOLE_LIST,
    CONSOLE_STATUS,
    CONSOLE_HELP /* not understood */
} console_action_t;

typedef struct {
    console_action_t action;
    uint8_t cmd;
    int16_t arg;
} console_command_t;

/* f 101.6 | + | - | u | d | n | p | v 0..15 | m | scan | stop | fav | list | st */
console_command_t console_parse(const char *line);

#endif
