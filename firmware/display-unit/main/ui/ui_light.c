/* Світло: the child's page for the comfort module's ambient light. The open cabin from above with
 * its glows tinted in the light colours, the effects, the colours, and power and brightness for the
 * zone of the open tab (cabin or feet). */
#include <string.h>

#include "cabin.h"
#include "comfort_master.h"
#include "esp_timer.h"
#include "ui_priv.h"

#define I_POWER "\xEF\x80\x91"
#define I_CHECK "\xEF\x80\x8C"
#define COLOURS ((int)COMFORT_LIGHT_COLOURS)
#define SEGS ((int)COMFORT_LIGHT_BRIGHT_MAX)
#define FX_COUNT ((int)COMFORT_FX_COUNT)
#define PREVIEW_STOPS 9
#define PENDING_US 800000
#define U_STEPS ((COMFORT_LIGHT_U_MAX / 4U) + 1U)
#define PIXELS (CABIN_W * CABIN_H)

static comfort_view_t light_view;
static uint32_t light_change = UINT32_MAX;
/* what the page shows: the module's state, or the last choice until it confirms it */
static comfort_light_t shown;
static int64_t pending_until;
static bool zone_feet;

static lv_obj_t *cab;
static lv_obj_t *note;
static lv_obj_t *b_pow;
static lv_obj_t *b_dim;
static lv_obj_t *b_bright;
static lv_obj_t *seg[SEGS];
static lv_obj_t *t_cabin;
static lv_obj_t *t_feet;
static lv_obj_t *fx[FX_COUNT];
static lv_obj_t *pv[FX_COUNT][PREVIEW_STOPS - 1];
static lv_obj_t *sync_b;
static lv_obj_t *sync_box;
static lv_obj_t *sync_tick;
static lv_obj_t *sw[COLOURS];
static lv_obj_t *rainbow_note;

static uint32_t clamp_255(uint32_t v)
{
    return (v > 255U) ? 255U : v;
}

/* adds a colour to one RGB565 pixel (two bytes, low first), k per 25500 */
static void tint(uint8_t *px, const uint8_t c[3], uint32_t k)
{
    const uint32_t v = (uint32_t)px[0] | ((uint32_t)px[1] << 8U);
    const uint32_t r = clamp_255(((v >> 11U) << 3U) + (((uint32_t)c[0] * k) / 25500U));
    const uint32_t g = clamp_255((((v >> 5U) & 0x3FU) << 2U) + (((uint32_t)c[1] * k) / 25500U));
    const uint32_t b = clamp_255(((v & 0x1FU) << 3U) + (((uint32_t)c[2] * k) / 25500U));
    const uint32_t out = ((r >> 3U) << 11U) | ((g >> 2U) << 5U) | (b >> 3U);
    px[0] = (uint8_t)(out & 0xFFU);
    px[1] = (uint8_t)(out >> 8U);
}

/* the cabin picture with its glows in the light colours; once per change, the frame only blits
 * it */
static void compose(const comfort_light_t *l, bool ok)
{
    static const uint8_t OFF_RGB[3] = {70U, 72U, 78U};
    static uint8_t *cab_buf;
    static lv_image_dsc_t cab_dsc;
    static uint8_t palette[U_STEPS][3];
    const bool cabin_on = ok && l->cabin_on;
    const bool feet_on = ok && l->feet_on;
    if (cab_buf == NULL) {
        /* cppcheck-suppress misra-c2012-11.5 ; LVGL's allocator returns void * */
        cab_buf = lv_malloc(PIXELS * 2U);
        if (cab_buf == NULL) {
            return; /* out of memory: the plain picture stays */
        }
        cab_dsc = img_cabin;
        cab_dsc.data = cab_buf;
    }
    uint8_t feet[3];
    const comfort_light_in_t in = {.still = true};
    for (uint32_t i = 0U; i < U_STEPS; i++) {
        if (cabin_on) {
            comfort_light_cabin(l, i * 4U, &in, palette[i]);
        } else {
            (void)memcpy(palette[i], OFF_RGB, sizeof OFF_RGB);
        }
    }
    if (feet_on) {
        comfort_light_feet(l, &in, feet);
    } else {
        (void)memcpy(feet, OFF_RGB, sizeof OFF_RGB);
    }
    /* per cent of the mask, as in the prototype; a zone that is off stays a faint grey */
    const uint32_t cabin_gain = cabin_on ? 120U : 42U;
    const uint32_t feet_gain = feet_on ? 120U : 42U;

    (void)memcpy(cab_buf, img_cabin.data, img_cabin.data_size);
    for (uint32_t p = 0U; p < PIXELS; p++) {
        if (cabin_strips_a8[p] != 0U) {
            tint(&cab_buf[p * 2U], palette[cabin_strips_u[p]],
                 (uint32_t)cabin_strips_a8[p] * cabin_gain);
        }
        if (cabin_feet_a8[p] != 0U) {
            tint(&cab_buf[p * 2U], feet, (uint32_t)cabin_feet_a8[p] * feet_gain);
        }
    }
    if (lv_image_get_src(cab) != &cab_dsc) {
        lv_image_set_src(cab, &cab_dsc);
    } else {
        lv_obj_invalidate(cab);
    }
}

static void previews(const comfort_light_t *l)
{
    const comfort_light_in_t in = {.still = true};
    for (int f = 0; f < FX_COUNT; f++) {
        comfort_light_t x = *l;
        x.cabin_on = true;
        x.fx = (uint8_t)f;
        uint8_t c[PREVIEW_STOPS][3];
        for (int i = 0; i < PREVIEW_STOPS; i++) {
            const uint32_t spans = (uint32_t)PREVIEW_STOPS - 1U;
            const uint32_t u = ((uint32_t)i * COMFORT_LIGHT_U_MAX) / spans;
            comfort_light_cabin(&x, u, &in, c[i]);
        }
        for (int i = 0; i < (PREVIEW_STOPS - 1); i++) {
            lv_obj_set_style_bg_color(pv[f][i], lv_color_make(c[i][0], c[i][1], c[i][2]), 0U);
            lv_obj_set_style_bg_grad_color(
                pv[f][i], lv_color_make(c[i + 1][0], c[i + 1][1], c[i + 1][2]), 0U);
        }
    }
}

static bool online(void)
{
    return light_view.online && light_view.light_ok;
}

static void send(uint8_t cmd, int arg)
{
    comfort_master_cmd(cmd, (int16_t)arg);
    pending_until = esp_timer_get_time() + PENDING_US;
    light_change = UINT32_MAX;
}

/* the power and brightness controls act on the zone of the open tab */
static bool *zone_on(void)
{
    return zone_feet ? &shown.feet_on : &shown.cabin_on;
}

static uint8_t *zone_bright(void)
{
    return zone_feet ? &shown.feet_bright : &shown.cabin_bright;
}

static int zone_arg(int value)
{
    const int zone = zone_feet ? (int)COMFORT_ZONE_FEET : (int)COMFORT_ZONE_CABIN;
    return (zone * 256) + value;
}

static void power_cb(lv_event_t *e)
{
    (void)e;
    *zone_on() = !*zone_on();
    send(COMFORT_CMD_LIGHT_POWER, zone_arg(*zone_on() ? 1 : 0));
}

static void set_brightness(int level)
{
    int b = level;
    if (b < 1) {
        b = 1;
    }
    if (b > SEGS) {
        b = SEGS;
    }
    *zone_bright() = (uint8_t)b;
    send(COMFORT_CMD_LIGHT_BRIGHTNESS, zone_arg(b));
}

static void light_step_cb(lv_event_t *e)
{
    set_brightness((int)*zone_bright() + ui_tag_of(e));
}

static void seg_cb(lv_event_t *e)
{
    set_brightness(ui_tag_of(e));
}

static void zone_cb(lv_event_t *e)
{
    zone_feet = ui_tag_of(e) != 0;
    light_change = UINT32_MAX;
}

static void fx_cb(lv_event_t *e)
{
    shown.fx = (uint8_t)ui_tag_of(e);
    send(COMFORT_CMD_LIGHT_FX, (int)shown.fx);
}

static void sync_cb(lv_event_t *e)
{
    (void)e;
    shown.feet_sync = !shown.feet_sync;
    send(COMFORT_CMD_LIGHT_FEET_SYNC, shown.feet_sync ? 1 : 0);
}

static void swatch_cb(lv_event_t *e)
{
    const int i = ui_tag_of(e);
    if (zone_feet) {
        shown.feet = (uint8_t)i;
    } else {
        shown.cabin = (uint8_t)i;
    }
    send(COMFORT_CMD_LIGHT_COLOUR, zone_arg(i));
}

static void outline(lv_obj_t *o, bool on)
{
    ui_set_color_cache(o, on ? C_RED : C_LINE, 0U, false);
}

/* an effect button: its name over a strip of what it looks like */
static void fx_create(lv_obj_t *p, int f)
{
    static const char *const FX_NAMES[FX_COUNT] = {"Колір", "Веселка", "Хвиля", "Від швидкості"};
    lv_obj_t *b = ui_button_at(p, 392 + ((f % 2) * 200), 136 + ((f / 2) * 84), 184, 76, &font_r18,
                               FX_NAMES[f], fx_cb, ui_tag(f));
    lv_obj_set_style_border_width(b, 2, 0U);
    lv_obj_align(lv_obj_get_child(b, 0), LV_ALIGN_LEFT_MID, PS(16), PS(11));
    lv_obj_t *bar = lv_obj_create(b);
    lv_obj_remove_style_all(bar);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(bar, PS(150), PS(12));
    lv_obj_align(bar, LV_ALIGN_LEFT_MID, PS(16), -PS(11));
    lv_obj_set_style_radius(bar, PS(6), 0U);
    lv_obj_set_style_clip_corner(bar, true, 0U);
    const int32_t w = PS(150);
    for (int i = 0; i < (PREVIEW_STOPS - 1); i++) {
        lv_obj_t *s = lv_obj_create(bar);
        lv_obj_remove_style_all(s);
        lv_obj_remove_flag(s, LV_OBJ_FLAG_CLICKABLE);
        const int32_t x0 = (w * i) / (PREVIEW_STOPS - 1);
        const int32_t x1 = (w * (i + 1)) / (PREVIEW_STOPS - 1);
        lv_obj_set_pos(s, x0, 0);
        lv_obj_set_size(s, x1 - x0, PS(12));
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0U);
        lv_obj_set_style_bg_grad_dir(s, LV_GRAD_DIR_HOR, 0U);
        pv[f][i] = s;
    }
    fx[f] = b;
}

static void sync_create(lv_obj_t *p)
{
    sync_b = ui_button_at(p, 392, 136, 384, 64, &font_r20, "Як у салоні", sync_cb, NULL);
    lv_obj_set_style_border_width(sync_b, 2, 0U);
    lv_obj_align(lv_obj_get_child(sync_b, 0), LV_ALIGN_LEFT_MID, PS(58), 0);
    sync_box = lv_obj_create(sync_b);
    lv_obj_remove_style_all(sync_box);
    lv_obj_remove_flag(sync_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(sync_box, PS(26), PS(26));
    lv_obj_align(sync_box, LV_ALIGN_LEFT_MID, PS(18), 0);
    lv_obj_set_style_radius(sync_box, PS(7), 0U);
    lv_obj_set_style_border_width(sync_box, 2, 0U);
    lv_obj_set_style_border_color(sync_box, lv_color_hex(C_LINE2), 0U);
    lv_obj_set_style_bg_color(sync_box, lv_color_hex(C_RED), 0U);
    sync_tick = lv_label_create(sync_box);
    lv_obj_set_style_text_font(sync_tick, &font_i24, 0U);
    lv_obj_set_style_text_color(sync_tick, lv_color_hex(C_TEXT), 0U);
    lv_label_set_text(sync_tick, I_CHECK);
    lv_obj_center(sync_tick);
}

static void swatch_create(lv_obj_t *p, int i)
{
    const uint8_t *c = COMFORT_LIGHT_RGB[i];
    lv_obj_t *s =
        ui_box(p, 392 + (((i % 6) * 332) / 5), 312 + ((i / 6) * 64), 52, 52, LV_RADIUS_CIRCLE, 0U);
    lv_obj_set_style_bg_color(s, lv_color_make(c[0], c[1], c[2]), 0U);
    lv_obj_set_style_border_width(s, 3, 0U);
    lv_obj_set_style_border_color(s, lv_color_hex(C_BG), 0U);
    lv_obj_set_style_outline_width(s, 2, 0U);
    lv_obj_set_style_outline_color(s, lv_color_hex(C_TEXT), 0U);
    lv_obj_set_style_outline_opa(s, LV_OPA_TRANSP, 0U);
    lv_obj_set_style_opa(s, LV_OPA_30, LV_STATE_DISABLED);
    lv_obj_add_flag(s, LV_OBJ_FLAG_CLICKABLE);
    (void)lv_obj_add_event_cb(s, swatch_cb, LV_EVENT_CLICKED, ui_tag(i));
    sw[i] = s;
}

void light_create(lv_obj_t *p)
{
    (void)ui_box(p, 24, 80, 352, 300, 16, C_DIAL);
    cab = lv_image_create(p);
    lv_image_set_src(cab, &img_cabin);
    lv_obj_set_pos(cab, PX(32), PY(116));
    note = ui_text(p, &font_r16, C_MUTED, ALIGN_C, 200, 106, "");

    b_pow = ui_button_at(p, 24, 408, 52, 52, &font_i24, I_POWER, power_cb, NULL);
    b_dim = ui_button_at(p, 84, 408, 52, 52, &font_s32, "−", light_step_cb, ui_tag(-1));
    b_bright = ui_button_at(p, 324, 408, 52, 52, &font_s32, "+", light_step_cb, ui_tag(1));
    for (int i = 0; i < SEGS; i++) {
        const int h = 14 + (i * 4);
        seg[i] = ui_box(p, 148 + (i * 17), 460 - h, 11, h, 3, C_TRACK);
        lv_obj_add_flag(seg[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(seg[i], PS(3));
        (void)lv_obj_add_event_cb(seg[i], seg_cb, LV_EVENT_CLICKED, ui_tag(i + 1));
    }

    t_cabin = ui_button_at(p, 392, 80, 184, 44, &font_r20, "Салон", zone_cb, ui_tag(0));
    t_feet = ui_button_at(p, 592, 80, 184, 44, &font_r20, "Ноги", zone_cb, ui_tag(1));
    for (int f = 0; f < FX_COUNT; f++) {
        fx_create(p, f);
    }
    sync_create(p);
    for (int i = 0; i < COLOURS; i++) {
        swatch_create(p, i);
    }
    rainbow_note = ui_text(p, &font_r16, C_MUTED, ALIGN_L, 392, 458, "Веселка сама міняє кольори");
}

static const char *link_note(void)
{
    const char *t = "";
    if (!light_view.online) {
        t = "немає зв'язку з модулем";
    } else if (!light_view.light_ok) {
        t = "чекаю на модуль";
    } else if (!light_view.light_ready) {
        t = "стрічки не відповідають";
    } else {
        /* the strips run */
    }
    return t;
}

static void render_power(bool ok, bool live)
{
    const int bright = (int)*zone_bright();
    ui_text_set(note, link_note());
    ui_enable(b_pow, ok);
    ui_button_on(b_pow, live);
    ui_enable(b_dim, live && (bright > 1));
    ui_enable(b_bright, live && (bright < SEGS));
    for (int i = 0; i < SEGS; i++) {
        uint32_t c = C_TRACK;
        if (ok && (i < bright)) {
            c = live ? C_TEXT : C_DIM;
        }
        ui_set_bg(seg[i], c);
        ui_enable(seg[i], live);
    }
}

static void render_choices(bool live)
{
    static comfort_light_t pv_shown;
    static bool pv_valid;
    ui_button_on(t_cabin, !zone_feet);
    ui_button_on(t_feet, zone_feet);
    if (!pv_valid || (shown.cabin != pv_shown.cabin) ||
        (shown.cabin_bright != pv_shown.cabin_bright)) {
        previews(&shown);
        pv_shown = shown;
        pv_valid = true;
    }
    for (int f = 0; f < FX_COUNT; f++) {
        ui_show(fx[f], !zone_feet);
        ui_enable(fx[f], live);
        outline(fx[f], (int)shown.fx == f);
    }
    ui_show(sync_b, zone_feet);
    ui_enable(sync_b, live);
    outline(sync_b, shown.feet_sync);
    lv_obj_set_style_bg_opa(sync_box, shown.feet_sync ? LV_OPA_COVER : LV_OPA_TRANSP, 0U);
    ui_set_color_cache(sync_box, shown.feet_sync ? C_RED : C_LINE2, 0U, false);
    ui_show(sync_tick, shown.feet_sync);

    const bool rainbow = shown.fx == COMFORT_FX_RAINBOW;
    const int sel = zone_feet ? (int)shown.feet : (int)shown.cabin;
    const bool locked = zone_feet ? shown.feet_sync : rainbow;
    const int row = zone_feet ? 236 : 312; /* the feet have no effects above the colours */
    const int32_t y0 = PY(row);
    for (int i = 0; i < COLOURS; i++) {
        const int32_t y = y0 + PS((i / 6) * 64);
        if (lv_obj_get_y(sw[i]) != y) {
            lv_obj_set_y(sw[i], y);
        }
        lv_obj_set_style_outline_opa(sw[i], (i == sel) ? LV_OPA_COVER : LV_OPA_TRANSP, 0U);
        ui_enable(sw[i], live && !locked);
    }
    ui_show(rainbow_note, !zone_feet && live && rainbow);
}

static void light_render(void)
{
    static comfort_light_t cab_shown;
    static bool cab_valid;
    static bool cab_ok;
    const bool ok = online();
    const bool live = ok && *zone_on(); /* the open tab's zone is lit */
    render_power(ok, live);
    render_choices(live);
    if (!cab_valid || (ok != cab_ok) || !comfort_light_equal(&shown, &cab_shown)) {
        compose(&shown, ok);
        cab_shown = shown;
        cab_ok = ok;
        cab_valid = true;
    }
}

void light_update(void)
{
    const int64_t now = esp_timer_get_time();
    if ((pending_until != 0) && (now >= pending_until)) {
        pending_until = 0;
        light_change = UINT32_MAX; /* the module had its time to confirm: show what it has */
    }
    const uint32_t c = comfort_master_change();
    if (c == light_change) {
        return;
    }
    light_change = c;
    comfort_master_get(&light_view);
    if ((pending_until != 0) && light_view.light_ok &&
        comfort_light_equal(&light_view.light, &shown)) {
        pending_until = 0; /* confirmed */
    }
    if ((pending_until == 0) && light_view.light_ok) {
        shown = light_view.light;
    } else if (!light_view.light_ok && (shown.cabin_bright == 0U)) {
        shown = (comfort_light_t){.cabin_on = true,
                                  .feet_on = true,
                                  .fx = COMFORT_FX_SOLID,
                                  .cabin = 9U,
                                  .feet = 9U,
                                  .feet_sync = true,
                                  .cabin_bright = 6U,
                                  .feet_bright = 6U};
    } else {
        /* a choice waits for the module */
    }
    light_render();
}
