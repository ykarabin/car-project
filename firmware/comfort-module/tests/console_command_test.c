#undef NDEBUG
#include <assert.h>

#include "comfort_link.h"
#include "console_command.h"

static void expect(const char *line, console_action_t action, uint8_t cmd, int16_t arg);
static void expect_light_test(void)
{
    const console_command_t c = console_parse("lt test 255 0 128");
    assert(c.action == CONSOLE_LIGHT_TEST && c.rgb[0] == 255U && c.rgb[1] == 0U &&
           c.rgb[2] == 128U);
    assert(console_parse("lt test 256 0 0").action == CONSOLE_HELP);
    assert(console_parse("lt test 1 2").action == CONSOLE_HELP);
}

static void expect(const char *line, console_action_t action, uint8_t cmd, int16_t arg)
{
    const console_command_t c = console_parse(line);
    assert(c.action == action && c.cmd == cmd && c.arg == arg);
}

int main(void)
{
    expect("", CONSOLE_NONE, COMFORT_CMD_NONE, 0);
    expect("   ", CONSOLE_NONE, COMFORT_CMD_NONE, 0);
    expect("f 101.6", CONSOLE_RADIO, COMFORT_CMD_TUNE, 10160);
    expect("f 87.5", CONSOLE_RADIO, COMFORT_CMD_TUNE, 8750);
    expect("f 100", CONSOLE_RADIO, COMFORT_CMD_TUNE, 10000);
    expect("f 108.1", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("f 101.65", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("f abc", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("v 15", CONSOLE_RADIO, COMFORT_CMD_VOLUME, 15);
    expect("v 16", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("v -1", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect(" +", CONSOLE_RADIO, COMFORT_CMD_STEP, 1);
    expect("-", CONSOLE_RADIO, COMFORT_CMD_STEP, -1);
    expect("d", CONSOLE_RADIO, COMFORT_CMD_SEEK, -1);
    expect("n", CONSOLE_RADIO, COMFORT_CMD_STATION, 1);
    expect("m", CONSOLE_RADIO, COMFORT_CMD_MUTE, 2);
    expect("stop", CONSOLE_RADIO, COMFORT_CMD_SCAN, 0);
    expect("fav", CONSOLE_FAV, COMFORT_CMD_NONE, 0);
    expect("list", CONSOLE_LIST, COMFORT_CMD_NONE, 0);
    expect("st", CONSOLE_STATUS, COMFORT_CMD_NONE, 0);
    expect("scanx", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("lt", CONSOLE_LIGHT_STATUS, COMFORT_CMD_NONE, 0);
    expect("lt on", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("lt fx wave", CONSOLE_LIGHT, COMFORT_CMD_LIGHT_FX, COMFORT_FX_WAVE);
    expect("lt fx disco", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("lt c 11", CONSOLE_LIGHT, COMFORT_CMD_LIGHT_COLOUR, 11);
    expect("lt c 12", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("lt f 3", CONSOLE_LIGHT, COMFORT_CMD_LIGHT_COLOUR, 256 + 3);
    expect("lt b 10", CONSOLE_LIGHT, COMFORT_CMD_LIGHT_BRIGHTNESS, 10);
    expect("lt b 0", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("lt sync", CONSOLE_LIGHT, COMFORT_CMD_LIGHT_FEET_SYNC, 2);
    expect("lt cabin off", CONSOLE_LIGHT, COMFORT_CMD_LIGHT_POWER, 0);
    expect("lt feet on", CONSOLE_LIGHT, COMFORT_CMD_LIGHT_POWER, 256 + 1);
    expect("lt fb 4", CONSOLE_LIGHT, COMFORT_CMD_LIGHT_BRIGHTNESS, 256 + 4);
    expect("lt fb 11", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("lt feet maybe", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect("lt run", CONSOLE_LIGHT_RUN, COMFORT_CMD_NONE, 0);
    expect("lt stop", CONSOLE_LIGHT_STOP, COMFORT_CMD_NONE, 0);
    expect("ltx", CONSOLE_HELP, COMFORT_CMD_NONE, 0);
    expect_light_test();
    return 0;
}
