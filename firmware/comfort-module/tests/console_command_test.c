#undef NDEBUG
#include <assert.h>

#include "comfort_link.h"
#include "console_command.h"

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
    return 0;
}
