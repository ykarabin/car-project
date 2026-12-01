#include "fmt.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void fmt_num(char *buf, size_t n, float v, int decimals)
{
    int d = decimals;
    if (d < 0) {
        d = (fabsf(v - roundf(v)) > 0.01f) ? 1 : 0;
    }
    (void)snprintf(buf, n, "%.*f", d, (double)v);
    char *dot = strchr(buf, '.');
    if (dot != NULL) {
        *dot = ',';
    }
}
