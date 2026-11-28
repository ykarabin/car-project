#ifndef COMFORT_MODULE_SLAVE_SESSION_H
#define COMFORT_MODULE_SLAVE_SESSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "comfort_slave.h"

typedef struct {
    uint8_t last_seq;
    bool have_seq;
    uint32_t requests;
    uint32_t bad;
} slave_session_t;

/* Builds the answer to a request frame, or to a read without a fresh request (rx == NULL).
 * tx is COMFORT_FRAME_MAX bytes, zero padded after the frame. */
void slave_session_answer(slave_session_t *session, const comfort_slave_handlers_t *handlers,
                          const uint8_t *rx, size_t rx_len, uint8_t tx[COMFORT_FRAME_MAX]);

#endif
