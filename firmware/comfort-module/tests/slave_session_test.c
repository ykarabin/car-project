#undef NDEBUG
#include <assert.h>
#include <string.h>

#include "slave_session.h"

static unsigned commands;
static uint8_t last_cmd;
static int16_t last_arg;
static uint8_t last_car;
static uint8_t last_speed;
static uint8_t last_ambient;

static void on_command(uint8_t cmd, int16_t arg)
{
    ++commands;
    last_cmd = cmd;
    last_arg = arg;
}

static void on_car(uint8_t car, uint8_t speed, uint8_t ambient)
{
    last_car = car;
    last_speed = speed;
    last_ambient = ambient;
}

static void on_light(comfort_light_state_t *light)
{
    (void)memset(light, 0, sizeof(*light));
    light->ready = true;
    light->light.cabin_on = true;
    light->light.fx = COMFORT_FX_RAINBOW;
    light->light.cabin_bright = 5U;
    light->light.feet_bright = 4U;
}

static void on_state(comfort_state_t *state)
{
    (void)memset(state, 0, sizeof(*state));
    state->freq = 10210U;
    state->list_count = 2U;
}

static bool on_station(uint8_t index, comfort_station_t *station)
{
    if (index >= 2U) {
        return false;
    }
    (void)memset(station, 0, sizeof(*station));
    station->index = index;
    station->freq = (uint16_t)(9000U + index);
    return true;
}

static const comfort_slave_handlers_t HANDLERS = {on_command, on_car, on_state, on_station,
                                                  on_light};

static size_t request(uint8_t *buf, uint8_t seq, uint8_t cmd, int16_t arg, uint8_t want,
                      uint8_t index)
{
    const comfort_request_t req = {.seq = seq,
                                   .cmd = cmd,
                                   .arg = arg,
                                   .car = COMFORT_CAR_ALERT,
                                   .speed = 99U,
                                   .want = want,
                                   .index = index,
                                   .ambient = 40U};
    const int n = comfort_encode_request(buf, COMFORT_FRAME_MAX, &req);
    assert(n > 0);
    return (size_t)n;
}

static void test_command_runs_once_per_seq(void)
{
    slave_session_t s;
    (void)memset(&s, 0, sizeof(s));
    uint8_t rx[COMFORT_FRAME_MAX];
    uint8_t tx[COMFORT_FRAME_MAX];
    comfort_state_t st;

    size_t n = request(rx, 7U, COMFORT_CMD_VOLUME, 9, COMFORT_MSG_STATE, 0U);
    slave_session_answer(&s, &HANDLERS, rx, n, tx);
    assert(commands == 1U && last_cmd == COMFORT_CMD_VOLUME && last_arg == 9 &&
           last_car == COMFORT_CAR_ALERT && last_speed == 99U && last_ambient == 40U);
    assert(comfort_decode_state(tx, sizeof(tx), &st) && st.ack_seq == 7U && st.freq == 10210U);

    slave_session_answer(&s, &HANDLERS, rx, n, tx); /* a retry of the same seq */
    assert(commands == 1U);

    n = request(rx, 8U, COMFORT_CMD_NONE, 0, COMFORT_MSG_STATE, 0U);
    slave_session_answer(&s, &HANDLERS, rx, n, tx);
    assert(commands == 1U && s.requests == 3U);
}

static void test_station_and_fallback(void)
{
    slave_session_t s;
    (void)memset(&s, 0, sizeof(s));
    uint8_t rx[COMFORT_FRAME_MAX];
    uint8_t tx[COMFORT_FRAME_MAX];
    comfort_station_t stn;
    comfort_state_t st;

    size_t n = request(rx, 1U, COMFORT_CMD_NONE, 0, COMFORT_MSG_STATION, 1U);
    slave_session_answer(&s, &HANDLERS, rx, n, tx);
    assert(comfort_decode_station(tx, sizeof(tx), &stn) && stn.index == 1U && stn.freq == 9001U);

    n = request(rx, 1U, COMFORT_CMD_NONE, 0, COMFORT_MSG_STATION,
                5U); /* past the list: the state */
    slave_session_answer(&s, &HANDLERS, rx, n, tx);
    assert(comfort_decode_state(tx, sizeof(tx), &st));

    slave_session_answer(&s, &HANDLERS, NULL, 0U, tx); /* a read without a request */
    assert(comfort_decode_state(tx, sizeof(tx), &st) && st.ack_seq == 1U);
}

static void test_light_answer(void)
{
    slave_session_t s;
    (void)memset(&s, 0, sizeof(s));
    uint8_t rx[COMFORT_FRAME_MAX];
    uint8_t tx[COMFORT_FRAME_MAX];
    comfort_light_state_t light;
    const size_t n = request(rx, 4U, COMFORT_CMD_LIGHT_FX, 1, COMFORT_MSG_LIGHT, 0U);
    slave_session_answer(&s, &HANDLERS, rx, n, tx);
    assert(last_cmd == COMFORT_CMD_LIGHT_FX && last_arg == 1);
    assert(comfort_decode_light(tx, sizeof(tx), &light) && light.ack_seq == 4U && light.ready);
    assert(light.light.fx == COMFORT_FX_RAINBOW && light.light.cabin_bright == 5U &&
           light.light.feet_bright == 4U);
}

static void test_bad_request(void)
{
    slave_session_t s;
    (void)memset(&s, 0, sizeof(s));
    uint8_t rx[COMFORT_FRAME_MAX];
    uint8_t tx[COMFORT_FRAME_MAX];
    comfort_state_t st;
    const unsigned before = commands;

    size_t n = request(rx, 3U, COMFORT_CMD_SCAN, 1, COMFORT_MSG_STATE, 0U);
    rx[4] ^= 0x01U;
    slave_session_answer(&s, &HANDLERS, rx, n, tx);
    assert(commands == before && s.bad == 1U && s.requests == 0U);
    assert(comfort_decode_state(tx, sizeof(tx), &st));
}

int main(void)
{
    test_command_runs_once_per_seq();
    test_station_and_fallback();
    test_light_answer();
    test_bad_request();
    return 0;
}
