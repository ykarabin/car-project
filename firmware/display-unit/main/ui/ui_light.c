#include <string.h>

#include "cabin.h"
#include "comfort_master.h"
#include "esp_timer.h"
#include "ui_priv.h"

#define I_POWER "\xEF\x80\x91"
#define I_CHECK "\xEF\x80\x8C"
#define COLOURS COMFORT_LIGHT_COLOURS
#define SEGS COMFORT_LIGHT_BRIGHT_MAX
#define PREVIEW_STOPS 9
#define PENDING_US 800000
#define U_STEPS (COMFORT_LIGHT_U_MAX / 4 + 1)

static const char *const FX_NAMES[COMFORT_FX_COUNT] = {"Колір", "Веселка", "Хвиля", "Від швидкості"};
static const uint8_t OFF_RGB[3] = {70, 72, 78};

static comfort_view_t V;
static uint32_t v_change = UINT32_MAX;
static comfort_light_t L;   /* what the page shows: the module's state, or the last choice until it confirms it */
static int64_t pending_until;
static bool zone_feet;

static lv_obj_t *cab, *note, *b_pow, *b_dim, *b_bright, *seg[SEGS], *t_cabin, *t_feet;
static lv_obj_t *fx[COMFORT_FX_COUNT], *pv[COMFORT_FX_COUNT][PREVIEW_STOPS - 1], *sync_b, *sync_box, *sync_tick;
static lv_obj_t *sw[COLOURS], *rainbow_note;

static uint8_t *cab_buf;
static lv_image_dsc_t cab_dsc;
static comfort_light_t cab_shown, pv_shown;
static bool cab_valid, cab_ok, pv_valid;

static void tint(uint16_t *px, const uint8_t c[3], uint32_t k)
{
    const uint16_t v = *px;
    uint32_t r = (v >> 11) << 3, g = ((v >> 5) & 0x3F) << 2, b = (v & 0x1F) << 3;
    r += c[0] * k / 25500;
    g += c[1] * k / 25500;
    b += c[2] * k / 25500;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    *px = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

/* the cabin picture with its glows in the light colours; once per change, the frame only blits it */
static void compose(const comfort_light_t *l, bool ok)
{
    const bool cabin_on = ok && l->cabin_on, feet_on = ok && l->feet_on;
    if (!cab_buf) {
        cab_buf = lv_malloc(CABIN_W * CABIN_H * 2);
        if (!cab_buf) return;   /* out of memory: the plain picture stays */
        cab_dsc = img_cabin;
        cab_dsc.data = cab_buf;
    }
    static uint8_t pal[U_STEPS][3];
    uint8_t feet[3];
    const comfort_light_in_t in = {.still = true};
    for (uint32_t i = 0; i < U_STEPS; i++) {
        if (cabin_on) comfort_light_cabin(l, i * 4, &in, pal[i]);
        else memcpy(pal[i], OFF_RGB, 3);
    }
    if (feet_on) comfort_light_feet(l, &in, feet);
    else memcpy(feet, OFF_RGB, 3);
    /* per cent of the mask, as in the prototype; a zone that is off stays a faint grey */
    const uint32_t cabin_gain = cabin_on ? 120 : 42, feet_gain = feet_on ? 120 : 42;

    memcpy(cab_buf, img_cabin.data, img_cabin.data_size);
    uint16_t *px = (uint16_t *)cab_buf;
    for (uint32_t p = 0; p < CABIN_W * CABIN_H; p++) {
        if (cabin_strips_a8[p]) tint(&px[p], pal[cabin_strips_u[p]], cabin_strips_a8[p] * cabin_gain);
        if (cabin_feet_a8[p]) tint(&px[p], feet, cabin_feet_a8[p] * feet_gain);
    }
    if (lv_image_get_src(cab) != &cab_dsc) lv_image_set_src(cab, &cab_dsc);
    else lv_obj_invalidate(cab);
}

static void previews(const comfort_light_t *l)
{
    const comfort_light_in_t in = {.still = true};
    for (int f = 0; f < COMFORT_FX_COUNT; f++) {
        comfort_light_t x = *l;
        x.cabin_on = true;
        x.fx = (uint8_t)f;
        uint8_t c[PREVIEW_STOPS][3];
        for (int i = 0; i < PREVIEW_STOPS; i++)
            comfort_light_cabin(&x, (uint32_t)i * COMFORT_LIGHT_U_MAX / (PREVIEW_STOPS - 1), &in, c[i]);
        for (int i = 0; i < PREVIEW_STOPS - 1; i++) {
            lv_obj_set_style_bg_color(pv[f][i], lv_color_make(c[i][0], c[i][1], c[i][2]), 0);
            lv_obj_set_style_bg_grad_color(pv[f][i], lv_color_make(c[i + 1][0], c[i + 1][1], c[i + 1][2]), 0);
        }
    }
}

static bool online(void) { return V.online && V.light_ok; }

static void send(uint8_t cmd, int arg)
{
    comfort_master_cmd(cmd, (int16_t)arg);
    pending_until = esp_timer_get_time() + PENDING_US;
    v_change = UINT32_MAX;
}

/* the power and brightness controls act on the zone of the open tab */
static bool *zone_on(void) { return zone_feet ? &L.feet_on : &L.cabin_on; }
static uint8_t *zone_bright(void) { return zone_feet ? &L.feet_bright : &L.cabin_bright; }
static int zone_arg(int value) { return (zone_feet ? COMFORT_ZONE_FEET : COMFORT_ZONE_CABIN) * 256 + value; }

static void power_cb(lv_event_t *e)
{
    (void)e;
    *zone_on() = !*zone_on();
    send(COMFORT_CMD_LIGHT_POWER, zone_arg(*zone_on()));
}

static void set_brightness(int b)
{
    if (b < 1) b = 1;
    if (b > (int)SEGS) b = SEGS;
    *zone_bright() = (uint8_t)b;
    send(COMFORT_CMD_LIGHT_BRIGHTNESS, zone_arg(b));
}

static void step_cb(lv_event_t *e) { set_brightness(*zone_bright() + (int)(intptr_t)lv_event_get_user_data(e)); }
static void seg_cb(lv_event_t *e) { set_brightness((int)(intptr_t)lv_event_get_user_data(e)); }

static void zone_cb(lv_event_t *e)
{
    zone_feet = (int)(intptr_t)lv_event_get_user_data(e);
    v_change = UINT32_MAX;
}

static void fx_cb(lv_event_t *e)
{
    L.fx = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    send(COMFORT_CMD_LIGHT_FX, L.fx);
}

static void sync_cb(lv_event_t *e)
{
    (void)e;
    L.feet_sync = !L.feet_sync;
    send(COMFORT_CMD_LIGHT_FEET_SYNC, L.feet_sync);
}

static void swatch_cb(lv_event_t *e)
{
    const int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (zone_feet) L.feet = (uint8_t)i;
    else L.cabin = (uint8_t)i;
    send(COMFORT_CMD_LIGHT_COLOUR, zone_arg(i));
}

static void outline(lv_obj_t *o, bool on)
{
    ui_set_color_cache(o, on ? C_RED : C_LINE, 0, false);
}

void light_create(lv_obj_t *p)
{
    ui_box(p, 24, 80, 352, 300, 16, C_DIAL);
    cab = lv_image_create(p);
    lv_image_set_src(cab, &img_cabin);
    lv_obj_set_pos(cab, PX(32), PY(116));
    note = ui_text(p, &font_r16, C_MUTED, ALIGN_C, 200, 106, "");

    b_pow = ui_button_at(p, 24, 408, 52, 52, &font_i24, I_POWER, power_cb, NULL);
    b_dim = ui_button_at(p, 84, 408, 52, 52, &font_s32, "−", step_cb, (void *)(intptr_t)-1);
    b_bright = ui_button_at(p, 324, 408, 52, 52, &font_s32, "+", step_cb, (void *)(intptr_t)1);
    for (int i = 0; i < SEGS; i++) {
        const int h = 14 + i * 4;
        seg[i] = ui_box(p, 148 + i * 17, 460 - h, 11, h, 3, C_TRACK);
        lv_obj_add_flag(seg[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(seg[i], PS(3));
        lv_obj_add_event_cb(seg[i], seg_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(i + 1));
    }

    t_cabin = ui_button_at(p, 392, 80, 184, 44, &font_r20, "Салон", zone_cb, (void *)(intptr_t)0);
    t_feet = ui_button_at(p, 592, 80, 184, 44, &font_r20, "Ноги", zone_cb, (void *)(intptr_t)1);

    for (int f = 0; f < COMFORT_FX_COUNT; f++) {
        lv_obj_t *b = ui_button_at(p, 392 + (f % 2) * 200, 136 + (f / 2) * 84, 184, 76, &font_r18, FX_NAMES[f], fx_cb,
                                   (void *)(intptr_t)f);
        lv_obj_set_style_border_width(b, 2, 0);
        lv_obj_align(lv_obj_get_child(b, 0), LV_ALIGN_LEFT_MID, PS(16), PS(11));
        lv_obj_t *bar = lv_obj_create(b);
        lv_obj_remove_style_all(bar);
        lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(bar, PS(150), PS(12));
        lv_obj_align(bar, LV_ALIGN_LEFT_MID, PS(16), -PS(11));
        lv_obj_set_style_radius(bar, PS(6), 0);
        lv_obj_set_style_clip_corner(bar, true, 0);
        const int32_t w = PS(150);
        for (int i = 0; i < PREVIEW_STOPS - 1; i++) {
            lv_obj_t *s = lv_obj_create(bar);
            lv_obj_remove_style_all(s);
            lv_obj_remove_flag(s, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_pos(s, w * i / (PREVIEW_STOPS - 1), 0);
            lv_obj_set_size(s, w * (i + 1) / (PREVIEW_STOPS - 1) - w * i / (PREVIEW_STOPS - 1), PS(12));
            lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_grad_dir(s, LV_GRAD_DIR_HOR, 0);
            pv[f][i] = s;
        }
        fx[f] = b;
    }

    sync_b = ui_button_at(p, 392, 136, 384, 64, &font_r20, "Як у салоні", sync_cb, NULL);
    lv_obj_set_style_border_width(sync_b, 2, 0);
    lv_obj_align(lv_obj_get_child(sync_b, 0), LV_ALIGN_LEFT_MID, PS(58), 0);
    sync_box = lv_obj_create(sync_b);
    lv_obj_remove_style_all(sync_box);
    lv_obj_remove_flag(sync_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(sync_box, PS(26), PS(26));
    lv_obj_align(sync_box, LV_ALIGN_LEFT_MID, PS(18), 0);
    lv_obj_set_style_radius(sync_box, PS(7), 0);
    lv_obj_set_style_border_width(sync_box, 2, 0);
    lv_obj_set_style_border_color(sync_box, lv_color_hex(C_LINE2), 0);
    lv_obj_set_style_bg_color(sync_box, lv_color_hex(C_RED), 0);
    sync_tick = lv_label_create(sync_box);
    lv_obj_set_style_text_font(sync_tick, &font_i24, 0);
    lv_obj_set_style_text_color(sync_tick, lv_color_hex(C_TEXT), 0);
    lv_label_set_text(sync_tick, I_CHECK);
    lv_obj_center(sync_tick);

    for (int i = 0; i < COLOURS; i++) {
        const uint8_t *c = COMFORT_LIGHT_RGB[i];
        lv_obj_t *s = ui_box(p, 392 + i % 6 * 332 / 5, 312 + i / 6 * 64, 52, 52, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(s, lv_color_make(c[0], c[1], c[2]), 0);
        lv_obj_set_style_border_width(s, 3, 0);
        lv_obj_set_style_border_color(s, lv_color_hex(C_BG), 0);
        lv_obj_set_style_outline_width(s, 2, 0);
        lv_obj_set_style_outline_color(s, lv_color_hex(C_TEXT), 0);
        lv_obj_set_style_outline_opa(s, LV_OPA_TRANSP, 0);
        lv_obj_set_style_opa(s, LV_OPA_30, LV_STATE_DISABLED);
        lv_obj_add_flag(s, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(s, swatch_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        sw[i] = s;
    }
    rainbow_note = ui_text(p, &font_r16, C_MUTED, ALIGN_L, 392, 458, "Веселка сама міняє кольори");
}

static void render(void)
{
    const bool ok = online();
    const bool live = ok && *zone_on();   /* the open tab's zone is lit */
    const int bright = *zone_bright();

    ui_text_set(note, !V.online ? "немає зв'язку з модулем" : !V.light_ok ? "чекаю на модуль"
                      : !V.light_ready ? "стрічки не відповідають" : "");
    ui_enable(b_pow, ok);
    ui_button_on(b_pow, live);
    ui_enable(b_dim, live && bright > 1);
    ui_enable(b_bright, live && bright < SEGS);
    for (int i = 0; i < SEGS; i++) {
        ui_set_bg(seg[i], ok && i < bright ? (live ? C_TEXT : C_DIM) : C_TRACK);
        ui_enable(seg[i], live);
    }

    ui_button_on(t_cabin, !zone_feet);
    ui_button_on(t_feet, zone_feet);
    if (!pv_valid || L.cabin != pv_shown.cabin || L.cabin_bright != pv_shown.cabin_bright) {
        previews(&L);
        pv_shown = L;
        pv_valid = true;
    }
    for (int f = 0; f < COMFORT_FX_COUNT; f++) {
        ui_show(fx[f], !zone_feet);
        ui_enable(fx[f], live);
        outline(fx[f], L.fx == f);
    }
    ui_show(sync_b, zone_feet);
    ui_enable(sync_b, live);
    outline(sync_b, L.feet_sync);
    lv_obj_set_style_bg_opa(sync_box, L.feet_sync ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    ui_set_color_cache(sync_box, L.feet_sync ? C_RED : C_LINE2, 0, false);
    ui_show(sync_tick, L.feet_sync);

    const int sel = zone_feet ? L.feet : L.cabin;
    const bool locked = zone_feet ? L.feet_sync : L.fx == COMFORT_FX_RAINBOW;
    const int32_t y0 = PY(zone_feet ? 236 : 312);
    for (int i = 0; i < COLOURS; i++) {
        const int32_t y = y0 + PS(i / 6 * 64);
        if (lv_obj_get_y(sw[i]) != y) lv_obj_set_y(sw[i], y);
        lv_obj_set_style_outline_opa(sw[i], i == sel ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        ui_enable(sw[i], live && !locked);
    }
    ui_show(rainbow_note, !zone_feet && live && L.fx == COMFORT_FX_RAINBOW);

    if (!cab_valid || ok != cab_ok || memcmp(&L, &cab_shown, sizeof L) != 0) {
        compose(&L, ok);
        cab_shown = L;
        cab_ok = ok;
        cab_valid = true;
    }
}

void light_update(void)
{
    const int64_t now = esp_timer_get_time();
    if (pending_until && now >= pending_until) {
        pending_until = 0;
        v_change = UINT32_MAX;   /* the module had its time to confirm: show what it has */
    }
    const uint32_t c = comfort_master_change();
    if (c == v_change) return;
    v_change = c;
    comfort_master_get(&V);
    if (pending_until && V.light_ok && memcmp(&V.light, &L, sizeof L) == 0) pending_until = 0;   /* confirmed */
    if (!pending_until && V.light_ok) L = V.light;
    else if (!V.light_ok && !L.cabin_bright)
        L = (comfort_light_t){.cabin_on = true, .feet_on = true, .fx = COMFORT_FX_SOLID, .cabin = 9, .feet = 9, .feet_sync = true,
                              .cabin_bright = 6, .feet_bright = 6};
    render();
}
