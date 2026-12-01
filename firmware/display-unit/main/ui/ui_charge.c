/* Charging screen: the car photo, charge, time to full. */
#include <math.h>
#include <stdio.h>

#include "ui_priv.h"

#define CABLE_STEPS 13

static lv_obj_t *ch_pct;
static lv_obj_t *ch_state;
static lv_obj_t *ch_bar;
static lv_obj_t *ch_glow;
static lv_obj_t *ch_eta;
static lv_obj_t *ch_va;

/* design coordinates to panel pixels for a line point, cut to whole pixels like PX() and PY() */
static lv_value_precise_t px_f(float x)
{
    const float f = 12.0f + ((x * 5.0f) / 4.0f);
    const int32_t v = (int32_t)f;
    return (lv_value_precise_t)v;
}

static lv_value_precise_t py_f(float y)
{
    const float f = (y * 5.0f) / 4.0f;
    const int32_t v = (int32_t)f;
    return (lv_value_precise_t)v;
}

void charge_create(lv_obj_t *p)
{
    lv_obj_t *car = lv_image_create(p);
    lv_image_set_src(car, &img_car);
    lv_obj_set_pos(car, PX(233), PY(36));

    /* cable: quadratic curve M548,160 Q640,175 660,240 then L690,240 */
    static lv_point_precise_t cable_pts[CABLE_STEPS + 1];
    for (int i = 0; i < CABLE_STEPS; i++) {
        const float t = (float)i / 12.0f; /* CABLE_STEPS - 1 */
        const float u = 1.0f - t;
        cable_pts[i].x = px_f(((u * u) * 548.0f) + ((2.0f * u * t) * 640.0f) + ((t * t) * 660.0f));
        cable_pts[i].y = py_f(((u * u) * 160.0f) + ((2.0f * u * t) * 175.0f) + ((t * t) * 240.0f));
    }
    cable_pts[CABLE_STEPS].x = px_f(690.0f);
    cable_pts[CABLE_STEPS].y = py_f(240.0f);
    lv_obj_t *cable = lv_line_create(p);
    lv_line_set_points(cable, cable_pts, (uint32_t)CABLE_STEPS + 1U);
    lv_obj_set_style_line_width(cable, 5, 0);
    lv_obj_set_style_line_color(cable, lv_color_hex(0x5b6069), 0);
    lv_obj_set_style_line_rounded(cable, true, 0);
    (void)ui_box(p, 690, 228, 30, 24, 5, C_LINE2);

    ch_pct = ui_text(p, &font_s90, C_TEXT, ALIGN_C, 400, 320, "62%");
    ch_state = ui_text(p, &font_r20, C_MUTED, ALIGN_C, 400, 352, "заряджається");
    (void)ui_box(p, 220, 378, 360, 22, 11, C_TRACK);
    ch_bar = ui_box(p, 220, 378, 223, 22, 11, C_GREEN);
    ch_glow = ui_box(p, 420, 378, 23, 22, 11, 0x7ee08f);
    lv_obj_set_style_border_width(ch_glow, 0, 0);
    ch_eta = ui_text(p, &font_r22, C_TEXT, ALIGN_C, 400, 440, "");
    ch_va = ui_text(p, &font_r18, C_MUTED, ALIGN_R, 776, 40, "");
}

void charge_update(void)
{
    char b[96];
    char n[12];
    const float bt = S.battery;
    (void)snprintf(b, sizeof b, "%d%%", (int)lroundf(bt));
    ui_text_set(ch_pct, b);

    const float bar = fmaxf(22.0f, (360.0f * bt) / 100.0f);
    const float bar_px = (bar * 5.0f) / 4.0f;
    const int32_t bw = (int32_t)bar_px;
    if (lv_obj_get_width(ch_bar) != bw) {
        lv_obj_set_width(ch_bar, bw);
        lv_obj_set_x(ch_glow, (PX(220) + bw) - PS(23));
    }
    const bool charged = bt >= 99.5f;
    ui_text_set(ch_state, charged ? "заряджено" : "заряджається");
    lv_obj_set_flag(ch_glow, LV_OBJ_FLAG_HIDDEN, charged);

    /* 12,5 h from empty to full */
    const int mins = (int)lroundf(((100.0f - bt) / 100.0f) * 12.5f * 60.0f);
    if (charged) {
        ui_text_set(ch_eta, "можна їхати");
    } else {
        (void)snprintf(b, sizeof b, "до повного ≈ %d год %d хв", mins / 60, mins % 60);
        ui_text_set(ch_eta, b);
    }
    fmt_num(n, sizeof n, 21.0f + (bt * 0.045f) + 0.6f, 1);
    (void)snprintf(b, sizeof b, "%s В · %s А", n, charged ? "0,0" : "0,8");
    ui_text_set(ch_va, b);
}
