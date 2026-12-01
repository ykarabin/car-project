#include "pin_flow.h"

#include <string.h>

void pin_flow_start(pin_flow_t *f, pin_stage_t stage)
{
    f->stage = stage;
    (void)memset(f->first, 0, sizeof f->first);
}

pin_result_t pin_flow_entered(pin_flow_t *f, const char *entry, char pin[PIN_LEN + 1U])
{
    pin_result_t r = PIN_REJECTED;
    if (f->stage == PIN_FLOW_CHECK) {
        r = (strncmp(entry, pin, PIN_LEN) == 0) ? PIN_ACCEPTED : PIN_REJECTED;
    } else if (f->stage == PIN_FLOW_NEW) {
        (void)memcpy(f->first, entry, PIN_LEN);
        f->first[PIN_LEN] = '\0';
        f->stage = PIN_FLOW_CONFIRM;
        r = PIN_NEXT;
    } else if (strncmp(entry, f->first, PIN_LEN) == 0) {
        (void)memcpy(pin, f->first, PIN_LEN + 1U);
        pin_flow_start(f, PIN_FLOW_CHECK);
        r = PIN_CHANGED;
    } else {
        pin_flow_start(f, PIN_FLOW_NEW);
        r = PIN_MISMATCH;
    }
    return r;
}
