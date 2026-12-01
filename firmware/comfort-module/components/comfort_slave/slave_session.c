#include "slave_session.h"

#include <string.h>

void slave_session_answer(slave_session_t *session, const comfort_slave_handlers_t *handlers,
                          const uint8_t *rx, size_t rx_len, uint8_t tx[COMFORT_FRAME_MAX])
{
    comfort_request_t req;
    (void)memset(&req, 0, sizeof(req));
    req.want = (uint8_t)COMFORT_MSG_STATE;
    if (rx != NULL) {
        if (comfort_decode_request(rx, rx_len, &req)) {
            ++session->requests;
            handlers->car(req.car, req.speed, req.ambient);
            const bool fresh = !session->have_seq || (req.seq != session->last_seq);
            if ((req.cmd != (uint8_t)COMFORT_CMD_NONE) && fresh) {
                handlers->command(req.cmd, req.arg);
            }
            session->last_seq = req.seq;
            session->have_seq = true;
        } else {
            ++session->bad;
            req.want = (uint8_t)COMFORT_MSG_STATE;
        }
    }

    (void)memset(tx, 0, COMFORT_FRAME_MAX);
    comfort_station_t station;
    if ((req.want == (uint8_t)COMFORT_MSG_STATION) && handlers->station(req.index, &station)) {
        (void)comfort_encode_station(tx, COMFORT_FRAME_MAX, &station);
    } else if (req.want == (uint8_t)COMFORT_MSG_LIGHT) {
        comfort_light_state_t light;
        handlers->light(&light);
        light.ack_seq = session->last_seq;
        (void)comfort_encode_light(tx, COMFORT_FRAME_MAX, &light);
    } else {
        comfort_state_t state;
        handlers->state(&state);
        state.ack_seq = session->last_seq;
        (void)comfort_encode_state(tx, COMFORT_FRAME_MAX, &state);
    }
}
