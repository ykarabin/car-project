#undef NDEBUG
#include <assert.h>
#include <string.h>

#include "pin_flow.h"

static void test_check(void)
{
    pin_flow_t f;
    char pin[PIN_LEN + 1U] = "1234";
    pin_flow_start(&f, PIN_FLOW_CHECK);
    assert(pin_flow_entered(&f, "1234", pin) == PIN_ACCEPTED);
    assert(pin_flow_entered(&f, "1235", pin) == PIN_REJECTED);
    assert(strcmp(pin, "1234") == 0);
}

static void test_change(void)
{
    pin_flow_t f;
    char pin[PIN_LEN + 1U] = "1234";
    pin_flow_start(&f, PIN_FLOW_NEW);
    assert(pin_flow_entered(&f, "5678", pin) == PIN_NEXT && f.stage == PIN_FLOW_CONFIRM);
    assert(strcmp(pin, "1234") == 0); /* nothing changes before the confirmation */
    assert(pin_flow_entered(&f, "5678", pin) == PIN_CHANGED);
    assert(strcmp(pin, "5678") == 0 && f.stage == PIN_FLOW_CHECK);
    assert(pin_flow_entered(&f, "5678", pin) == PIN_ACCEPTED);
    assert(pin_flow_entered(&f, "1234", pin) == PIN_REJECTED);
}

static void test_mismatch_starts_again(void)
{
    pin_flow_t f;
    char pin[PIN_LEN + 1U] = "1234";
    pin_flow_start(&f, PIN_FLOW_NEW);
    assert(pin_flow_entered(&f, "5678", pin) == PIN_NEXT);
    assert(pin_flow_entered(&f, "5679", pin) == PIN_MISMATCH && f.stage == PIN_FLOW_NEW);
    assert(strcmp(pin, "1234") == 0);
    assert(pin_flow_entered(&f, "0000", pin) == PIN_NEXT);
    assert(pin_flow_entered(&f, "0000", pin) == PIN_CHANGED && strcmp(pin, "0000") == 0);
}

int main(void)
{
    test_check();
    test_change();
    test_mismatch_starts_again();
    return 0;
}
