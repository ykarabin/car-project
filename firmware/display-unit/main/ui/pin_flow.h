#ifndef DISPLAY_UNIT_PIN_FLOW_H
#define DISPLAY_UNIT_PIN_FLOW_H

/* What a typed PIN means on the PIN screen, without LVGL: the parent's PIN to open the settings,
 * or a new PIN typed twice to change it. */
#define PIN_LEN 4U

typedef enum { PIN_FLOW_CHECK, PIN_FLOW_NEW, PIN_FLOW_CONFIRM } pin_stage_t;
typedef enum {
    PIN_ACCEPTED, /* the right PIN: open the settings */
    PIN_REJECTED, /* a wrong one */
    PIN_NEXT,     /* the new PIN is taken: now again to confirm */
    PIN_MISMATCH, /* the two new ones differ: start the new PIN again */
    PIN_CHANGED,  /* confirmed: pin now holds the new PIN */
} pin_result_t;

typedef struct {
    pin_stage_t stage;
    char first[PIN_LEN + 1U]; /* the new PIN, until it is confirmed */
} pin_flow_t;

void pin_flow_start(pin_flow_t *f, pin_stage_t stage);
/* entry: PIN_LEN digits; pin: the parent's PIN, replaced on PIN_CHANGED */
pin_result_t pin_flow_entered(pin_flow_t *f, const char *entry, char pin[PIN_LEN + 1U]);

#endif
