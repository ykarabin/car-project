#undef NDEBUG
#include <assert.h>
#include <math.h>

#include "veml7700.h"

int main(void)
{
    assert(veml7700_conf(VEML7700_DARK) == 0x0800U); /* gain 2, 100 ms, on */
    assert(veml7700_conf(VEML7700_DAY) == 0x1000U);  /* gain 1/8, 100 ms, on */

    assert(veml7700_lux(0U, VEML7700_DARK) == 0.0f);
    assert(fabsf(veml7700_lux(10000U, VEML7700_DARK) - 336.0f) < 0.1f);
    /* the day range: about 16 times less sensitive, corrected at the top */
    const float day = veml7700_lux(2000U, VEML7700_DAY);
    assert(day > 1075.0f && day < 1200.0f);
    assert(veml7700_lux(65535U, VEML7700_DAY) > 35000.0f);

    /* both ranges agree where they overlap */
    const float dark = veml7700_lux(40000U, VEML7700_DARK);
    const float same = veml7700_lux(2500U, VEML7700_DAY);
    assert(fabsf(dark - same) / dark < 0.1f);

    assert(veml7700_next_range(50001U, VEML7700_DARK) == VEML7700_DAY);
    assert(veml7700_next_range(40000U, VEML7700_DARK) == VEML7700_DARK);
    assert(veml7700_next_range(1999U, VEML7700_DAY) == VEML7700_DARK);
    assert(veml7700_next_range(3000U, VEML7700_DAY) == VEML7700_DAY);
    return 0;
}
