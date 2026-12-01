#undef NDEBUG
#include <assert.h>
#include <string.h>

#include "fmt.h"

int main(void)
{
    char b[16];
    fmt_num(b, sizeof b, 3.5f, 1);
    assert(strcmp(b, "3,5") == 0);
    fmt_num(b, sizeof b, 12.0f, -1); /* drops ",0" */
    assert(strcmp(b, "12") == 0);
    fmt_num(b, sizeof b, 11.7f, -1);
    assert(strcmp(b, "11,7") == 0);
    fmt_num(b, sizeof b, 101.6f, 1);
    assert(strcmp(b, "101,6") == 0);
    fmt_num(b, sizeof b, 7.0f, 0);
    assert(strcmp(b, "7") == 0);
    fmt_num(b, 4U, 1234.5f, 1); /* cut to the buffer, still terminated */
    assert(strlen(b) == 3U);
    return 0;
}
