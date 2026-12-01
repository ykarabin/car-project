/* simulator stand-in for main/backlight.c: no backlight, so the UI dims with its veil */
#include "backlight.h"

void backlight_start(void) {}
bool backlight_ok(void) { return false; }
void backlight_set(int pct) { (void)pct; }
