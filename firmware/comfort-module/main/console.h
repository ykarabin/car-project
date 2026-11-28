#ifndef COMFORT_MODULE_CONSOLE_H
#define COMFORT_MODULE_CONSOLE_H

#include "esp_err.h"

/* Bench console on the UART port: drives the radio without the display. */
esp_err_t console_start(void);

#endif
