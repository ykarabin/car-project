#include "console_command.h"

#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "comfort_link.h"

typedef struct {
    const char *word;
    console_action_t action;
    comfort_cmd_t cmd;
    int16_t arg;
} word_t;

static console_command_t make(console_action_t action, comfort_cmd_t cmd, int16_t arg)
{
    const console_command_t c = {.action = action, .cmd = (uint8_t)cmd, .arg = arg};
    return c;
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
