#include "console_command.h"

#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "comfort_link.h"

#define MAX_NUMBERS 3U

typedef struct {
    const char *word;
    console_action_t action;
    comfort_cmd_t cmd;
    int16_t arg;
} word_t;

static console_command_t make(console_action_t action, comfort_cmd_t cmd, int16_t arg)
{
    const console_command_t c = {
        .action = action, .cmd = (uint8_t)cmd, .arg = arg, .rgb = {0U, 0U, 0U}};
    return c;
}

/* "12 0 255" -> numbers, all in lo..hi; false unless exactly count of them */
static bool parse_numbers(const char *text, long lo, long hi, long *out, size_t count)
{
    const char *at = text;
    for (size_t i = 0U; i < count; ++i) {
        char *end = NULL;
        errno = 0;
        const long value = strtol(at, &end, 10);
        if ((errno != 0) || (end == at) || (value < lo) || (value > hi)) {
            return false;
        }
        out[i] = value;
        at = end;
    }
    while (*at == ' ') {
        ++at;
    }
    return *at == '\0';
}

static console_command_t parse_light(const char *text)
{
    static const char *const FX[COMFORT_FX_COUNT] = {"solid", "rainbow", "wave", "speed"};
    long n[MAX_NUMBERS] = {0};
    const char *rest = text;
    while (*rest == ' ') {
        ++rest;
    }
    if (*rest == '\0') {
        return make(CONSOLE_LIGHT_STATUS, COMFORT_CMD_NONE, 0);
    }
    static const char *const ZONES[2] = {"cabin ", "feet "};
    for (size_t z = 0U; z < 2U; ++z) {
        const size_t len = strlen(ZONES[z]);
        if (strncmp(rest, ZONES[z], len) == 0) {
            const char *state = &rest[len];
            long value = -1L;
            if (strcmp(state, "on") == 0) {
                value = 1L;
            } else if (strcmp(state, "off") == 0) {
                value = 0L;
            } else {
                /* not a switch */
            }
            if (value >= 0L) {
                const long arg = ((long)z * 256L) + value;
                return make(CONSOLE_LIGHT, COMFORT_CMD_LIGHT_POWER, (int16_t)arg);
            }
        }
    }
    if (strcmp(rest, "sync") == 0) {
        return make(CONSOLE_LIGHT, COMFORT_CMD_LIGHT_FEET_SYNC, 2);
    }
    if (strcmp(rest, "run") == 0) {
        return make(CONSOLE_LIGHT_RUN, COMFORT_CMD_NONE, 0);
    }
    if (strcmp(rest, "stop") == 0) {
        return make(CONSOLE_LIGHT_STOP, COMFORT_CMD_NONE, 0);
    }
    if (strncmp(rest, "fx ", 3U) == 0) {
        for (size_t i = 0U; i < COMFORT_FX_COUNT; ++i) {
            if (strcmp(&rest[3], FX[i]) == 0) {
                return make(CONSOLE_LIGHT, COMFORT_CMD_LIGHT_FX, (int16_t)i);
            }
        }
    }
    const long colours = (long)COMFORT_LIGHT_COLOURS - 1L;
    if ((strncmp(rest, "c ", 2U) == 0) && parse_numbers(&rest[2], 0L, colours, n, 1U)) {
        return make(CONSOLE_LIGHT, COMFORT_CMD_LIGHT_COLOUR, (int16_t)n[0]);
    }
    if ((strncmp(rest, "f ", 2U) == 0) && parse_numbers(&rest[2], 0L, colours, n, 1U)) {
        const long arg = ((long)COMFORT_ZONE_FEET * 256L) + n[0];
        return make(CONSOLE_LIGHT, COMFORT_CMD_LIGHT_COLOUR, (int16_t)arg);
    }
    if ((strncmp(rest, "b ", 2U) == 0) &&
        parse_numbers(&rest[2], 1L, (long)COMFORT_LIGHT_BRIGHT_MAX, n, 1U)) {
        return make(CONSOLE_LIGHT, COMFORT_CMD_LIGHT_BRIGHTNESS, (int16_t)n[0]);
    }
    if ((strncmp(rest, "fb ", 3U) == 0) &&
        parse_numbers(&rest[3], 1L, (long)COMFORT_LIGHT_BRIGHT_MAX, n, 1U)) {
        const long arg = ((long)COMFORT_ZONE_FEET * 256L) + n[0];
        return make(CONSOLE_LIGHT, COMFORT_CMD_LIGHT_BRIGHTNESS, (int16_t)arg);
    }
    if ((strncmp(rest, "test ", 5U) == 0) && parse_numbers(&rest[5], 0L, 255L, n, 3U)) {
        console_command_t c = make(CONSOLE_LIGHT_TEST, COMFORT_CMD_NONE, 0);
        for (size_t i = 0U; i < 3U; ++i) {
            c.rgb[i] = (uint8_t)n[i];
        }
        return c;
    }
    return make(CONSOLE_HELP, COMFORT_CMD_NONE, 0);
}

/* "101.6" -> 10160 (10 kHz units); false outside the band or with more than one decimal */
static bool parse_freq(const char *text, int16_t *freq)
{
    char *end = NULL;
    errno = 0;
    const long mhz = strtol(text, &end, 10);
    if (errno != 0) {
        return false;
    }
    long tenths = 0;
    if (*end == '.') {
        if ((end[1] < '0') || (end[1] > '9') || (end[2] != '\0')) {
            return false;
        }
        tenths = (long)end[1] - (long)'0';
    } else if (*end != '\0') {
        return false;
    } else {
        /* whole megahertz */
    }
    const long value = (mhz * 100L) + (tenths * 10L);
    if ((end == text) || (value < (long)COMFORT_FREQ_MIN) || (value > (long)COMFORT_FREQ_MAX)) {
        return false;
    }
    *freq = (int16_t)value;
    return true;
}

static bool parse_volume(const char *text, int16_t *volume)
{
    char *end = NULL;
    errno = 0;
    const long value = strtol(text, &end, 10);
    if (errno != 0) {
        return false;
    }
    if ((end == text) || (*end != '\0') || (value < 0L) || (value > (long)COMFORT_VOLUME_MAX)) {
        return false;
    }
    *volume = (int16_t)value;
    return true;
}

console_command_t console_parse(const char *line)
{
    static const word_t WORDS[] = {
        {"+", CONSOLE_RADIO, COMFORT_CMD_STEP, 1},    {"-", CONSOLE_RADIO, COMFORT_CMD_STEP, -1},
        {"u", CONSOLE_RADIO, COMFORT_CMD_SEEK, 1},    {"d", CONSOLE_RADIO, COMFORT_CMD_SEEK, -1},
        {"n", CONSOLE_RADIO, COMFORT_CMD_STATION, 1}, {"p", CONSOLE_RADIO, COMFORT_CMD_STATION, -1},
        {"m", CONSOLE_RADIO, COMFORT_CMD_MUTE, 2},    {"scan", CONSOLE_RADIO, COMFORT_CMD_SCAN, 1},
        {"stop", CONSOLE_RADIO, COMFORT_CMD_SCAN, 0}, {"fav", CONSOLE_FAV, COMFORT_CMD_NONE, 0},
        {"list", CONSOLE_LIST, COMFORT_CMD_NONE, 0},  {"st", CONSOLE_STATUS, COMFORT_CMD_NONE, 0},
    };
    const char *text = line;
    while (*text == ' ') {
        ++text;
    }
    if (*text == '\0') {
        return make(CONSOLE_NONE, COMFORT_CMD_NONE, 0);
    }
    if ((strncmp(text, "lt", 2U) == 0) && ((text[2] == '\0') || (text[2] == ' '))) {
        return parse_light(&text[2]);
    }
    int16_t arg = 0;
    if ((strncmp(text, "f ", 2U) == 0) && parse_freq(&text[2], &arg)) {
        return make(CONSOLE_RADIO, COMFORT_CMD_TUNE, arg);
    }
    if ((strncmp(text, "v ", 2U) == 0) && parse_volume(&text[2], &arg)) {
        return make(CONSOLE_RADIO, COMFORT_CMD_VOLUME, arg);
    }
    for (size_t i = 0U; i < (sizeof(WORDS) / sizeof(WORDS[0])); ++i) {
        if (strcmp(text, WORDS[i].word) == 0) {
            return make(WORDS[i].action, WORDS[i].cmd, WORDS[i].arg);
        }
    }
    return make(CONSOLE_HELP, COMFORT_CMD_NONE, 0);
}
