/* Charging screen: the car photo, charge, time to full. */
#include <math.h>
#include <stdio.h>

#include "ui_priv.h"

static lv_obj_t *ch_pct, *ch_state, *ch_bar, *ch_glow, *ch_eta, *ch_va;
static lv_point_precise_t cable_pts[14];

void charge_create(lv_obj_t *p)
{
    lv_obj_t *car = lv_image_create(p);
    lv_image_set_src(car, &img_car);
    lv_obj_set_pos(car, PX(233), PY(36));

    /* cable: quadratic curve M548,160 Q640,175 660,240 then L690,240 */
    for (int i = 0; i < 13; i++) {
        const float t = i / 12.0f, u = 1 - t;
        cable_pts[i].x = PX(u * u * 548 + 2 * u * t * 640 + t * t * 660);
        cable_pts[i].y = PY(u * u * 160 + 2 * u * t * 175 + t * t * 240);
    }
    cable_pts[13].x = PX(690);
    cable_pts[13].y = PY(240);
    lv_obj_t *cable = lv_line_create(p);
    lv_line_set_points(cable, cable_pts, 14);
    lv_obj_set_style_line_width(cable, 5, 0);
    lv_obj_set_style_line_color(cable, lv_color_hex(0x5b6069), 0);
    lv_obj_set_style_line_rounded(cable, true, 0);
    ui_box(p, 690, 228, 30, 24, 5, C_LINE2);

    ch_pct = ui_text(p, &font_s90, C_TEXT, ALIGN_C, 400, 320, "62%");
    ch_state = ui_text(p, &font_r20, C_MUTED, ALIGN_C, 400, 352, "заряджається");
    ui_box(p, 220, 378, 360, 22, 11, C_TRACK);
    ch_bar = ui_box(p, 220, 378, 223, 22, 11, C_GREEN);
    ch_glow = ui_box(p, 420, 378, 23, 22, 11, 0x7ee08f);
    lv_obj_set_style_border_width(ch_glow, 0, 0);
    ch_eta = ui_text(p, &font_r22, C_TEXT, ALIGN_C, 400, 440, "");
    ch_va = ui_text(p, &font_r18, C_MUTED, ALIGN_R, 776, 40, "");
}

void charge_update(void)
{
    char b[96], n[12];
    const float bt = S.battery;
    snprintf(b, sizeof b, "%d%%", (int)lroundf(bt));
    ui_text_set(ch_pct, b);

    const int32_t bw = PS(fmaxf(22, 360 * bt / 100));
    if (lv_obj_get_width(ch_bar) != bw) {
        lv_obj_set_width(ch_bar, bw);
        lv_obj_set_x(ch_glow, PX(220) + bw - PS(23));
    }
    const bool full = bt >= 99.5f;
    ui_text_set(ch_state, full ? "заряджено" : "заряджається");
    lv_obj_set_flag(ch_glow, LV_OBJ_FLAG_HIDDEN, full);

    const int mins = (int)lroundf((100 - bt) / 100 * 12.5f * 60);
    if (full) ui_text_set(ch_eta, "можна їхати");
    else {
        snprintf(b, sizeof b, "до повного ≈ %d год %d хв", mins / 60, mins % 60);
        ui_text_set(ch_eta, b);
    }
    fmt_num(n, sizeof n, 21 + bt * 0.045f + 0.6f, 1);
    snprintf(b, sizeof b, "%s В · %s А", n, full ? "0,0" : "0,8");
    ui_text_set(ch_va, b);
}
