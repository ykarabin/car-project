#include "comfort_link.h"

#include <string.h>

#define HDR 3U /* SOF, type, len */
#define CRC 2U

uint16_t comfort_crc16(const uint8_t *data, size_t length)
{
    uint16_t crc = UINT16_C(0xFFFF);
    for (size_t i = 0U; i < length; ++i) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8U);
        for (uint32_t bit = 0U; bit < 8U; ++bit) {
            const bool high_bit = (crc & UINT16_C(0x8000)) != 0U;
            crc = (uint16_t)(crc << 1U);
            if (high_bit) {
                crc ^= UINT16_C(0x1021);
            }
        }
    }
    return crc;
}

static int frame_close(uint8_t *buf, size_t size, uint8_t type, size_t len)
{
    if ((buf == NULL) || (len > 255U) || ((HDR + len + CRC) > size) ||
        ((HDR + len + CRC) > COMFORT_FRAME_MAX)) {
        return -1;
    }
    buf[0] = COMFORT_SOF;
    buf[1] = type;
    buf[2] = (uint8_t)len;
    const uint16_t crc = comfort_crc16(&buf[1], 2U + len);
    buf[HDR + len] = (uint8_t)(crc >> 8U);
    buf[HDR + len + 1U] = (uint8_t)(crc & 0xFFU);
    const size_t total = HDR + len + CRC;
    return (int)total;
}

int comfort_frame_type(const uint8_t *buf, size_t size)
{
    if ((buf == NULL) || (size < (HDR + CRC)) || (buf[0] != COMFORT_SOF)) {
        return -1;
    }
    const size_t len = buf[2];
    if ((HDR + len + CRC) > size) {
        return -1;
    }
    const uint16_t crc = comfort_crc16(&buf[1], 2U + len);
    if ((buf[HDR + len] != (uint8_t)(crc >> 8U)) ||
        (buf[HDR + len + 1U] != (uint8_t)(crc & 0xFFU))) {
        return -1;
    }
    return buf[1];
}

static const uint8_t *payload(const uint8_t *buf, size_t size, uint8_t type, size_t len)
{
    if ((comfort_frame_type(buf, size) != (int)type) || (buf[2] != len)) {
        return NULL;
    }
    return &buf[HDR];
}

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)(v >> 8U);
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8U));
}

static void put_text(uint8_t *p, const char *s, size_t width)
{
    (void)memset(p, 0, width);
    for (size_t i = 0U; (s != NULL) && (i < width) && (s[i] != '\0'); ++i) {
        p[i] = (uint8_t)s[i];
    }
}

static void get_text(char *dst, const uint8_t *p, size_t width)
{
    (void)memcpy(dst, p, width);
    dst[width] = '\0';
}

#define REQ_LEN 7U

int comfort_encode_request(uint8_t *buf, size_t size, const comfort_request_t *req)
{
    if ((req == NULL) || (buf == NULL) || (size < (HDR + REQ_LEN + CRC))) {
        return -1;
    }
    uint8_t *p = &buf[HDR];
    p[0] = req->seq;
    p[1] = req->cmd;
    put16(&p[2], (uint16_t)req->arg);
    p[4] = req->car;
    p[5] = req->want;
    p[6] = req->index;
    return frame_close(buf, size, COMFORT_MSG_REQUEST, REQ_LEN);
}

bool comfort_decode_request(const uint8_t *buf, size_t size, comfort_request_t *req)
{
    const uint8_t *p = payload(buf, size, COMFORT_MSG_REQUEST, REQ_LEN);
    if ((p == NULL) || (req == NULL)) {
        return false;
    }
    req->seq = p[0];
    req->cmd = p[1];
    req->arg = (int16_t)get16(&p[2]);
    req->car = p[4];
    req->want = p[5];
    req->index = p[6];
    return true;
}

#define ST_LEN (8U + COMFORT_PS_LEN + COMFORT_RT_LEN)

int comfort_encode_state(uint8_t *buf, size_t size, const comfort_state_t *st)
{
    if ((st == NULL) || (buf == NULL) || (size < (HDR + ST_LEN + CRC))) {
        return -1;
    }
    uint8_t *p = &buf[HDR];
    p[0] = st->ack_seq;
    p[1] = st->flags;
    put16(&p[2], st->freq);
    p[4] = st->rssi;
    p[5] = st->volume;
    p[6] = st->list_count;
    p[7] = st->list_version;
    put_text(&p[8], st->ps, COMFORT_PS_LEN);
    put_text(&p[8U + COMFORT_PS_LEN], st->rt, COMFORT_RT_LEN);
    return frame_close(buf, size, COMFORT_MSG_STATE, ST_LEN);
}

bool comfort_decode_state(const uint8_t *buf, size_t size, comfort_state_t *st)
{
    const uint8_t *p = payload(buf, size, COMFORT_MSG_STATE, ST_LEN);
    if ((p == NULL) || (st == NULL)) {
        return false;
    }
    st->ack_seq = p[0];
    st->flags = p[1];
    st->freq = get16(&p[2]);
    st->rssi = p[4];
    st->volume = p[5];
    st->list_count = p[6];
    st->list_version = p[7];
    get_text(st->ps, &p[8], COMFORT_PS_LEN);
    get_text(st->rt, &p[8U + COMFORT_PS_LEN], COMFORT_RT_LEN);
    return true;
}

#define STN_LEN (5U + COMFORT_PS_LEN)

int comfort_encode_station(uint8_t *buf, size_t size, const comfort_station_t *stn)
{
    if ((stn == NULL) || (buf == NULL) || (size < (HDR + STN_LEN + CRC))) {
        return -1;
    }
    uint8_t *p = &buf[HDR];
    p[0] = stn->index;
    p[1] = stn->flags;
    put16(&p[2], stn->freq);
    p[4] = stn->rssi;
    put_text(&p[5], stn->ps, COMFORT_PS_LEN);
    return frame_close(buf, size, COMFORT_MSG_STATION, STN_LEN);
}

bool comfort_decode_station(const uint8_t *buf, size_t size, comfort_station_t *stn)
{
    const uint8_t *p = payload(buf, size, COMFORT_MSG_STATION, STN_LEN);
    if ((p == NULL) || (stn == NULL)) {
        return false;
    }
    stn->index = p[0];
    stn->flags = p[1];
    stn->freq = get16(&p[2]);
    stn->rssi = p[4];
    get_text(stn->ps, &p[5], COMFORT_PS_LEN);
    return true;
}
