#ifndef COMFORT_LINK_H
#define COMFORT_LINK_H
/* Display <-> comfort module frames, the same over I2C and RS485: SOF, type, len, payload,
 * CRC-16/CCITT-FALSE (big-endian) over type..payload; payload fields are little-endian. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define COMFORT_I2C_ADDR 0x42U
#define COMFORT_FRAME_MAX 96U
#define COMFORT_SOF 0xA5U
#define COMFORT_PS_LEN 8U
#define COMFORT_RT_LEN 64U
#define COMFORT_FREQ_MIN 8750U /* 10 kHz units */
#define COMFORT_FREQ_MAX 10800U
#define COMFORT_FREQ_STEP 10U

/* The types are used by the module and display analyses, not by this file's own. */
/* cppcheck-suppress misra-c2012-2.4 */
typedef enum {
    COMFORT_MSG_REQUEST = 1,
    COMFORT_MSG_STATE = 2,
    COMFORT_MSG_STATION = 3
    /* cppcheck-suppress misra-c2012-2.3 */
} comfort_msg_t;

/* cppcheck-suppress misra-c2012-2.4 */
typedef enum {
    COMFORT_CMD_NONE = 0,
    COMFORT_CMD_TUNE = 1,    /* arg: frequency, 10 kHz units (10160 = 101.6 MHz) */
    COMFORT_CMD_STEP = 2,    /* arg: +1 / -1 channel (0.1 MHz) */
    COMFORT_CMD_SEEK = 3,    /* arg: +1 up / -1 down */
    COMFORT_CMD_STATION = 4, /* arg: +1 / -1 station of the list */
    COMFORT_CMD_VOLUME = 5,  /* arg: 0..COMFORT_VOLUME_MAX */
    COMFORT_CMD_MUTE = 6,    /* arg: 0 off, 1 on, 2 toggle */
    COMFORT_CMD_SCAN = 7,    /* arg: 1 start, 0 stop */
    COMFORT_CMD_FAV = 8      /* arg: frequency to toggle as a favourite */
    /* cppcheck-suppress misra-c2012-2.3 */
} comfort_cmd_t;

#define COMFORT_VOLUME_MAX 15U

#define COMFORT_CAR_ALERT 0x01U
#define COMFORT_CAR_REVERSE 0x02U
#define COMFORT_CAR_LIGHTS 0x04U
#define COMFORT_CAR_SLEEP 0x08U

typedef struct {
    uint8_t seq; /* the module runs a command once per new seq */
    uint8_t cmd;
    int16_t arg;
    uint8_t car;
    uint8_t want;
    uint8_t index;
} comfort_request_t;

#define COMFORT_ST_STEREO 0x01U
#define COMFORT_ST_MUTE 0x02U
#define COMFORT_ST_SEEKING 0x04U
#define COMFORT_ST_SCANNING 0x08U
#define COMFORT_ST_RDS 0x10U
#define COMFORT_ST_READY 0x20U
#define COMFORT_ST_FAV 0x40U

typedef struct {
    uint8_t ack_seq;
    uint8_t flags;
    uint16_t freq; /* 10 kHz units */
    uint8_t rssi;  /* dBuV */
    uint8_t volume;
    uint8_t list_count;
    uint8_t list_version; /* bumped whenever the station list changes */
    char ps[COMFORT_PS_LEN + 1U];
    char rt[COMFORT_RT_LEN + 1U];
} comfort_state_t;

#define COMFORT_STATION_FAV 0x01U

typedef struct {
    uint8_t index;
    uint8_t flags;
    uint16_t freq;
    uint8_t rssi;
    char ps[COMFORT_PS_LEN + 1U];
} comfort_station_t;

uint16_t comfort_crc16(const uint8_t *data, size_t length);

/* Encode one frame of the given message into buf. Returns its length or -1. */
int comfort_encode_request(uint8_t *buf, size_t size, const comfort_request_t *req);
int comfort_encode_state(uint8_t *buf, size_t size, const comfort_state_t *st);
int comfort_encode_station(uint8_t *buf, size_t size, const comfort_station_t *stn);

/* Check SOF, length and CRC; returns the message type (comfort_msg_t) or -1. */
int comfort_frame_type(const uint8_t *buf, size_t size);
bool comfort_decode_request(const uint8_t *buf, size_t size, comfort_request_t *req);
bool comfort_decode_state(const uint8_t *buf, size_t size, comfort_state_t *st);
bool comfort_decode_station(const uint8_t *buf, size_t size, comfort_station_t *stn);

#endif
