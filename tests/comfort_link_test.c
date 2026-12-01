#undef NDEBUG
#include <assert.h>
#include <string.h>

#include "comfort_link.h"

static void test_crc(void)
{
    assert(comfort_crc16((const uint8_t *)"123456789", 9U) == UINT16_C(0x29B1));
}

static void test_request_round_trip(void)
{
    const comfort_request_t in = {.seq = 200U,
                                  .cmd = COMFORT_CMD_TUNE,
                                  .arg = 10160,
                                  .car = COMFORT_CAR_ALERT | COMFORT_CAR_LIGHTS,
                                  .speed = 200U,
                                  .want = COMFORT_MSG_STATION,
                                  .index = 7U,
                                  .ambient = 128U};
    uint8_t buf[COMFORT_FRAME_MAX];
    const int n = comfort_encode_request(buf, sizeof buf, &in);
    assert(n == 14);
    assert(buf[0] == COMFORT_SOF && comfort_frame_type(buf, (size_t)n) == COMFORT_MSG_REQUEST);
    comfort_request_t out;
    assert(comfort_decode_request(buf, (size_t)n, &out));
    assert(out.seq == in.seq && out.cmd == in.cmd && out.arg == in.arg && out.car == in.car);
    assert(out.want == in.want && out.index == in.index && out.speed == in.speed);
    assert(out.ambient == 128U);

    /* an older display sends eight bytes, without the ambient light */
    uint8_t old[COMFORT_FRAME_MAX] = {COMFORT_SOF, COMFORT_MSG_REQUEST, 8U, 5U, 0U, 0U, 0U, 1U,
                                      2U,          COMFORT_MSG_STATE,   0U};
    const uint16_t crc = comfort_crc16(&old[1], 10U);
    old[11] = (uint8_t)(crc >> 8U);
    old[12] = (uint8_t)(crc & 0xFFU);
    assert(comfort_decode_request(old, 13U, &out));
    assert(out.seq == 5U && out.car == 1U && out.speed == 2U);
    assert(out.ambient == COMFORT_AMBIENT_UNKNOWN);

    const comfort_request_t neg = {.cmd = COMFORT_CMD_STEP, .arg = -1};
    assert(comfort_encode_request(buf, sizeof buf, &neg) > 0);
    assert(comfort_decode_request(buf, sizeof buf, &out) && out.arg == -1);
}

static void test_state_round_trip_and_padding(void)
{
    comfort_state_t in = {.ack_seq = 3U,
                          .flags = COMFORT_ST_STEREO | COMFORT_ST_RDS | COMFORT_ST_READY,
                          .freq = 10160U,
                          .rssi = 42U,
                          .volume = 9U,
                          .list_count = 14U,
                          .list_version = 5U};
    strcpy(in.ps, "HVYLYA");
    memset(in.rt, 'x', COMFORT_RT_LEN);
    in.rt[COMFORT_RT_LEN] = '\0';
    uint8_t buf[COMFORT_FRAME_MAX];
    memset(buf, 0xEE, sizeof buf);
    const int n = comfort_encode_state(buf, sizeof buf, &in);
    assert(n > 0 && n <= (int)COMFORT_FRAME_MAX);
    comfort_state_t out;
    assert(comfort_decode_state(buf, sizeof buf, &out));
    assert(out.freq == in.freq && out.rssi == in.rssi && out.volume == in.volume &&
           out.flags == in.flags);
    assert(out.list_count == 14U && out.list_version == 5U && out.ack_seq == 3U);
    assert(strcmp(out.ps, "HVYLYA") == 0);
    assert(strlen(out.rt) == COMFORT_RT_LEN && strncmp(out.rt, in.rt, COMFORT_RT_LEN) == 0);
}

static void test_station_round_trip(void)
{
    comfort_station_t in = {.index = 2U, .flags = COMFORT_STATION_FAV, .freq = 8790U, .rssi = 30U};
    strcpy(in.ps, "12345678");
    uint8_t buf[COMFORT_FRAME_MAX];
    const int n = comfort_encode_station(buf, sizeof buf, &in);
    assert(n > 0);
    comfort_station_t out;
    assert(comfort_decode_station(buf, (size_t)n, &out));
    assert(out.index == 2U && out.flags == COMFORT_STATION_FAV && out.freq == 8790U &&
           out.rssi == 30U);
    assert(strcmp(out.ps, "12345678") == 0);
}

static void test_light_round_trip(void)
{
    const comfort_light_state_t in = {.ack_seq = 9U,
                                      .ready = true,
                                      .light = {.cabin_on = false,
                                                .feet_on = true,
                                                .fx = COMFORT_FX_WAVE,
                                                .cabin = 9U,
                                                .feet = 2U,
                                                .feet_sync = false,
                                                .cabin_bright = 7U,
                                                .feet_bright = 3U}};
    uint8_t buf[COMFORT_FRAME_MAX];
    const int n = comfort_encode_light(buf, sizeof buf, &in);
    assert(n > 0);
    comfort_light_state_t out;
    assert(comfort_decode_light(buf, sizeof buf, &out));
    assert(out.ack_seq == 9U && out.ready && !out.light.feet_sync);
    assert(!out.light.cabin_on && out.light.feet_on);
    assert(out.light.fx == COMFORT_FX_WAVE && out.light.cabin == 9U && out.light.feet == 2U &&
           out.light.cabin_bright == 7U && out.light.feet_bright == 3U);

    comfort_light_state_t bad = in;
    bad.light.cabin =
        COMFORT_LIGHT_COLOURS; /* out of range: the frame is fine, the content is not */
    assert(comfort_encode_light(buf, sizeof buf, &bad) > 0);
    assert(!comfort_decode_light(buf, sizeof buf, &out));
}

static void test_rejects_damage(void)
{
    const comfort_request_t in = {
        .seq = 1U, .cmd = COMFORT_CMD_VOLUME, .arg = 5, .want = COMFORT_MSG_STATE};
    uint8_t buf[COMFORT_FRAME_MAX];
    const int n = comfort_encode_request(buf, sizeof buf, &in);
    comfort_request_t out;
    comfort_state_t st;

    for (int i = 0; i < n; ++i) {
        for (int bit = 0; bit < 8; ++bit) {
            buf[i] ^= (uint8_t)(1U << bit);
            assert(!comfort_decode_request(buf, (size_t)n, &out));
            buf[i] ^= (uint8_t)(1U << bit);
        }
    }
    assert(comfort_decode_request(buf, (size_t)n, &out));
    assert(!comfort_decode_state(buf, (size_t)n, &st));
    assert(!comfort_decode_request(buf, (size_t)n - 1U, &out));
    assert(comfort_frame_type(NULL, 10U) == -1);
    memset(buf, 0xFF, sizeof buf); /* an idle I2C bus reads as 0xFF */
    assert(comfort_frame_type(buf, sizeof buf) == -1);
    memset(buf, 0x00, sizeof buf);
    assert(comfort_frame_type(buf, sizeof buf) == -1);
    assert(comfort_encode_request(buf, 5U, &in) == -1);
}

int main(void)
{
    test_crc();
    test_request_round_trip();
    test_state_round_trip_and_padding();
    test_station_round_trip();
    test_light_round_trip();
    test_rejects_damage();
    return 0;
}
