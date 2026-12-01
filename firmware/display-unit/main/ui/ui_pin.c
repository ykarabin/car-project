/* Parent PIN screen: 4 digits, 3 wrong tries -> 15 s lockout. The same keypad changes the PIN from
 * the settings: the new PIN twice. */
#include <stdio.h>
#include <string.h>

#include "esp_timer.h"
#include "pin_flow.h"
#include "ui_priv.h"

#define KEYS 12
#define LOCK_US 15000000
#define TRIES 3

static lv_obj_t *title;
static lv_obj_t *hint;
static lv_obj_t *dots_box;
static lv_obj_t *dots[PIN_LEN];
static lv_obj_t *msg;
static lv_obj_t *keys[KEYS];
static char entry[PIN_LEN + 1U];
static int64_t lock_until_us;
static lv_timer_t *lock_timer;
static pin_flow_t flow;

static void draw_dots(void)
{
    const size_t n = strlen(entry);
    for (size_t i = 0U; i < PIN_LEN; i++) {
        const bool f = i < n;
        lv_obj_set_style_bg_opa(dots[i], f ? LV_OPA_COVER : LV_OPA_TRANSP, 0U);
        lv_obj_set_style_border_color(dots[i], lv_color_hex(f ? C_TEXT : C_LINE2), 0U);
    }
}

/* the words above the dots follow the stage */
static void draw_stage(void)
{
    if (flow.stage == PIN_FLOW_CHECK) {
        lv_label_set_text(title, "Батьківський\nрежим");
        lv_label_set_text(hint, "Введіть PIN, щоб змінити\nналаштування");
    } else if (flow.stage == PIN_FLOW_NEW) {
        lv_label_set_text(title, "Новий\nPIN-код");
        lv_label_set_text(hint, "Введіть новий PIN\nіз чотирьох цифр");
    } else {
        lv_label_set_text(title, "Новий\nPIN-код");
        lv_label_set_text(hint, "Повторіть новий PIN,\nщоб не помилитися");
    }
}

static void shake_cb(void *o, int32_t v)
{
    lv_obj_set_style_translate_x(o, v, 0U);
}

static void shake_done(lv_anim_t *a)
{
    lv_obj_set_style_translate_x(a->var, 0, 0U);
    entry[0] = '\0';
    draw_dots();
}

/* the dots shake and clear: a wrong PIN or two different new ones */
static void shake(void)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, dots_box);
    lv_anim_set_exec_cb(&a, shake_cb);
    lv_anim_set_values(&a, -9, 9);
    lv_anim_set_duration(&a, 60U);
    lv_anim_set_reverse_duration(&a, 60U);
    lv_anim_set_repeat_count(&a, 4U);
    lv_anim_set_completed_cb(&a, shake_done);
    (void)lv_anim_start(&a);
}

static void lock_tick(lv_timer_t *t)
{
    (void)t;
    const int64_t left_us = (lock_until_us - esp_timer_get_time()) + 999999;
    const int left = (int)(left_us / 1000000);
    for (int i = 0; i < KEYS; i++) {
        if (keys[i] != NULL) {
            lv_obj_set_state(keys[i], LV_STATE_DISABLED, left > 0);
        }
    }
    if (left > 0) {
        char b[96];
        (void)snprintf(b, sizeof b, "Забагато спроб. Зачекайте %d с", left);
        lv_label_set_text(msg, b);
    } else {
        lv_label_set_text(msg, "");
        lv_timer_delete(lock_timer);
        lock_timer = NULL;
    }
}

static void wrong_pin(void)
{
    static int fails;
    fails++;
    shake();
    if (fails >= TRIES) {
        fails = 0;
        lock_until_us = esp_timer_get_time() + LOCK_US;
        if (lock_timer == NULL) {
            lock_timer = lv_timer_create(lock_tick, 250U, NULL);
        }
        lock_tick(NULL);
    } else {
        lv_label_set_text(msg, "Невірний PIN");
    }
}

/* the new PIN to NVS; the old one stays when that fails, so it still opens after a restart */
static void save_new_pin(const char *old)
{
    if (state_save_settings() == ESP_OK) {
        toast("PIN-код змінено");
    } else {
        (void)memcpy(S.pin, old, sizeof S.pin);
        toast("PIN-код не зберігся, лишився старий");
    }
    settings_open(SEC_SCREEN);
}

static void entered(void)
{
    char old[sizeof S.pin];
    (void)memcpy(old, S.pin, sizeof old);
    switch (pin_flow_entered(&flow, entry, S.pin)) {
    case PIN_ACCEPTED:
        entry[0] = '\0';
        settings_open(SEC_STATUS);
        break;
    case PIN_REJECTED: wrong_pin(); break;
    case PIN_NEXT:
        entry[0] = '\0';
        draw_dots();
        lv_label_set_text(msg, "");
        draw_stage();
        break;
    case PIN_MISMATCH:
        shake();
        lv_label_set_text(msg, "PIN не збігся, введіть новий ще раз");
        draw_stage();
        break;
    default:
        entry[0] = '\0';
        save_new_pin(old);
        break;
    }
}

static void key_cb(lv_event_t *e)
{
    const char k = (char)ui_tag_of(e);
    if (esp_timer_get_time() < lock_until_us) {
        return;
    }
    const size_t n = strlen(entry);
    if (n >= PIN_LEN) {
        return; /* shake in progress */
    }
    if (k == '<') {
        if (n > 0U) {
            entry[n - 1U] = '\0';
        }
    } else {
        entry[n] = k;
        entry[n + 1U] = '\0';
    }
    draw_dots();
    if (strlen(entry) == PIN_LEN) {
        entered();
    }
}

static void cancel_cb(lv_event_t *e)
{
    (void)e;
    if (flow.stage == PIN_FLOW_CHECK) {
        N.modal = MODAL_NONE;
        ui_apply_layers();
    } else {
        pin_flow_start(&flow, PIN_FLOW_CHECK);
        settings_open(SEC_SCREEN); /* the PIN stays as it was */
    }
}

static lv_obj_t *label(lv_obj_t *p, const lv_font_t *f, uint32_t c, int x, int y, const char *t)
{
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0U);
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0U);
    lv_label_set_text(l, t);
    lv_obj_set_pos(l, x, y);
    return l;
}

void pin_create(lv_obj_t *p)
{
    N.l_pin = ui_layer(p, true);
    lv_obj_t *L = N.l_pin;
    title = label(L, &font_s40, C_TEXT, 50, 140, "");
    hint = label(L, &font_r18, C_MUTED, 50, 250, "");

    dots_box = lv_obj_create(L);
    lv_obj_remove_style_all(dots_box);
    lv_obj_set_pos(dots_box, 50, 322);
    lv_obj_set_size(dots_box, 194, 30); /* four 27 px dots 22 px apart, and some room */
    for (int i = 0; i < (int)PIN_LEN; i++) {
        dots[i] = lv_obj_create(dots_box);
        lv_obj_remove_style_all(dots[i]);
        lv_obj_set_size(dots[i], 27, 27);
        lv_obj_set_pos(dots[i], i * 49, 0);
        lv_obj_set_style_radius(dots[i], LV_RADIUS_CIRCLE, 0U);
        lv_obj_set_style_border_width(dots[i], 3, 0U);
        lv_obj_set_style_bg_color(dots[i], lv_color_hex(C_TEXT), 0U);
    }
    msg = label(L, &font_r18, C_AMBER, 50, 368, "");

    lv_obj_t *cancel = ui_button(L, &font_r22, "Скасувати", cancel_cb, NULL);
    lv_obj_set_size(cancel, 190, 64);
    lv_obj_set_pos(cancel, 50, 420);

    /* a 3 x 4 keypad of 135 x 110 keys, 15 px apart, against the right edge */
    static const char K[KEYS] = {'1', '2', '3', '4', '5', '6', '7', '8', '9', '\0', '0', '<'};
    const int x0 = 1024 - 50 - 435;
    const int y0 = (600 - 485) / 2;
    for (int i = 0; i < KEYS; i++) {
        if (K[i] != '\0') {
            const char t[2] = {K[i], '\0'};
            const char *face = (K[i] == '<') ? LV_SYMBOL_BACKSPACE : t;
            keys[i] = ui_button(L, &font_s40, face, key_cb, ui_tag((int)K[i]));
            lv_obj_set_size(keys[i], 135, 110);
            lv_obj_set_pos(keys[i], x0 + ((i % 3) * 150), y0 + ((i / 3) * 125));
        }
    }
    pin_flow_start(&flow, PIN_FLOW_CHECK);
    draw_stage();
}

static void open_at(pin_stage_t stage)
{
    pin_flow_start(&flow, stage);
    entry[0] = '\0';
    draw_dots();
    draw_stage();
    if ((stage != PIN_FLOW_CHECK) || (esp_timer_get_time() >= lock_until_us)) {
        lv_label_set_text(msg, "");
    }
    N.modal = MODAL_PIN;
    ui_apply_layers();
}

void pin_open(void)
{
    open_at(PIN_FLOW_CHECK);
}

void pin_change_open(void)
{
    open_at(PIN_FLOW_NEW);
}
