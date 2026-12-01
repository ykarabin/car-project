#ifndef DISPLAY_UNIT_FMT_H
#define DISPLAY_UNIT_FMT_H

#include <stddef.h>

/* v with a decimal comma: "3,5"; decimals < 0 drops ",0" ("12" but "11,7") */
void fmt_num(char *buf, size_t n, float v, int decimals);

#endif
