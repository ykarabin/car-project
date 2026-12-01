#ifndef DISPLAY_UNIT_PCF85063_H
#define DISPLAY_UNIT_PCF85063_H

#include <stdint.h>

#include "rtc_time.h"

/* PCF85063A registers and the time block (Seconds 0x04 .. Years 0x0A), without ESP-IDF. */
#define PCF85063_ADDR 0x51U
#define PCF85063_REG_CTRL1 0x00U
#define PCF85063_REG_CTRL2 0x01U
#define PCF85063_REG_SECONDS 0x04U
#define PCF85063_REG_TIMER_MODE 0x11U
#define PCF85063_CTRL1_STOP 0x20U
#define PCF85063_CTRL1_12H 0x02U
#define PCF85063_CTRL2_IRQ 0xF8U /* AIE, AF, MI, HMI, TF: alarm, minute and timer interrupts */
#define PCF85063_TIMER_IRQ 0x06U /* TE, TIE */
#define PCF85063_TIME_LEN 7U

typedef enum {
    PCF85063_TIME_OK,
    PCF85063_POWER_LOST, /* the oscillator stopped: the time is wrong */
    PCF85063_NO_DATE,    /* the registers hold no valid date */
} pcf85063_time_t;

/* The seven time registers to the wall time. */
pcf85063_time_t pcf85063_decode(const uint8_t regs[PCF85063_TIME_LEN], rtc_time_t *t);

/* The wall time to the seven time registers; the power-loss flag cleared. */
void pcf85063_encode(const rtc_time_t *t, uint8_t regs[PCF85063_TIME_LEN]);

#endif
