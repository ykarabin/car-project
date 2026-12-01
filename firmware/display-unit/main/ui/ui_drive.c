/* Theme "Кластер": charge dial, speed dial with limit tick and character, range dial. */
#include <math.h>
#include <stdio.h>

#include "ui_priv.h"

#define TICKS 11

static lv_obj_t *batt_arc;
static lv_obj_t *cluster_batt;
static lv_obj_t *range_arc;
static lv_obj_t *cluster_range;
static lv_obj_t *speed_arc;
static lv_obj_t *cluster_speed;
static lv_obj_t *cluster_gear[3];

static lv_obj_t *dial(lv_obj_t *p, int cx, int cy, int r)
{
    lv_obj_t *c = ui_box(p, cx - r, cy - r, 2 * r, 2 * r, -1, C_DIAL);
    lv_obj_set_style_border_color(c, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_border_width(c, 2, 0);
    return c;
}

static void polar(lv_point_precise_t *pt, float deg, float r)
{
    const float a = (deg * (float)M_PI) / 180.0f;
    const float pr_f = (r * 5.0f) / 4.0f;
    const int32_t pr = (int32_t)pr_f; /* whole pixels, like PS() */
    const int32_t ox = PX(400);
    const int32_t oy = PY(270);
    pt->x = (float)ox + ((float)pr * cosf(a));
    pt->y = (float)oy + ((float)pr * sinf(a));
}

static lv_obj_t *line(lv_obj_t *p, lv_point_precise_t *pts, int width, uint32_t color)
{
    lv_obj_t *l = lv_line_create(p);
    lv_line_set_points(l, pts, 2);
    lv_obj_set_style_line_width(l, width, 0);
    lv_obj_set_style_line_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_line_rounded(l, true, 0);
    return l;
}

/* ---- static art baked into one bitmap ----
 * Anti-aliased big circles and wide arcs are the most expensive thing to draw in software
 * (~0.45 us/px on the S3 vs ~0.05 us/px for fills), and every value change on a gauge used to
 * redraw them. They never change, so they are rendered once at start-up into an RGB565
 * snapshot and only the coloured indicators are drawn live on top of it. */
#define BG_X 28
#define BG_Y 86
#define BG_W 968
#define BG_H 504

static lv_obj_t *track(lv_obj_t *p, int cx, int cy, int r, int w)
{
    lv_obj_t *a = ui_arc(p, cx, cy, r, w, C_TRACK, true);
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_INDICATOR);
    return a;
}

static lv_obj_t *indicator(lv_obj_t *p, int cx, int cy, int r, int w, uint32_t color)
{
    lv_obj_t *a = ui_arc(p, cx, cy, r, w, color, true);
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_MAIN); /* the track is in the bitmap */
    return a;
}

static void bake_background(lv_obj_t *layer)
{
    lv_obj_t *c = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, 1024, 600);
    lv_obj_set_style_bg_color(c, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);

    (void)dial(c, 114, 300, 100);
    (void)track(c, 114, 300, 74, 12);
    (void)ui_text(c, &font_r20, C_MUTED, ALIGN_C, 114, 334, "заряд");
    (void)dial(c, 686, 300, 100);
    (void)track(c, 686, 300, 74, 12);
    (void)ui_text(c, &font_r20, C_MUTED, ALIGN_C, 686, 334, "км запасу");
    /* speed dial last so its circle overlaps the side dials like the Porsche cluster; the side arcs
     * stay clear of it (centre distance 288 - arc outer radius 80 > 200), so no mask is needed */
    (void)dial(c, 400, 270, 200);
    static lv_point_precise_t tick_pts[TICKS][2];
    for (int i = 0; i < TICKS; i++) {
        const float deg = 150.0f + (24.0f * (float)i);
        polar(&tick_pts[i][0], deg, 180.0f);
        polar(&tick_pts[i][1], deg, 190.0f);
        (void)line(c, tick_pts[i], PS(4), C_LINE2);
    }
    (void)track(c, 400, 270, 165, 20);
    (void)ui_text(c, &font_r25, C_MUTED, ALIGN_C, 400, 366, "км/год");

    /* crop to the dials' bounding box (~0.95 MB instead of 1.2 MB for the full screen) */
    const int32_t children = (int32_t)lv_obj_get_child_count(c);
    for (int32_t i = 0; i < children; i++) {
        lv_obj_t *ch = lv_obj_get_child(c, i);
        lv_obj_set_pos(ch, lv_obj_get_style_x(ch, 0) - BG_X, lv_obj_get_style_y(ch, 0) - BG_Y);
    }
    lv_obj_set_size(c, BG_W, BG_H);
    lv_obj_update_layout(c);
    const lv_draw_buf_t *bg_snap = lv_snapshot_take(c, LV_COLOR_FORMAT_RGB565);
    lv_obj_delete(c);
    LV_ASSERT_MALLOC(bg_snap);

    lv_obj_t *img = lv_image_create(layer);
    lv_image_set_src(img, bg_snap);
    lv_obj_set_pos(img, BG_X, BG_Y);
}

void cluster_create(lv_obj_t *p)
{
    bake_background(p);

    batt_arc = indicator(p, 114, 300, 74, 12, C_GREEN);
    cluster_batt = ui_text(p, &font_s50, C_TEXT, ALIGN_C, 114, 306, "78%");

    range_arc = indicator(p, 686, 300, 74, 12, C_SILVER);
    cluster_range = ui_text(p, &font_s50, C_TEXT, ALIGN_C, 686, 306, "11,7");

    speed_arc = indicator(p, 400, 270, 165, 20, C_RED);

    gear_create(cluster_gear, p, 366, 34, 196);
    cluster_speed = ui_text(p, &font_s212, C_TEXT, ALIGN_C, 400, 334, "0");
}

void cluster_update(const drive_ctx_t *c)
{
    char b[96];
    const bool lost = c->lost;

    ui_arc_set_pct(speed_arc, c->frac * 100.0f); /* the arc's end is the effective limit */
    ui_set_color_cache(speed_arc, (S.gear == GEAR_R) ? C_SILVER : C_RED, LV_PART_INDICATOR, false);
    (void)snprintf(b, sizeof b, "%d", (int)lroundf(c->d_speed));
    ui_text_set(cluster_speed, lost ? "—" : b);

    ui_arc_set_pct(batt_arc, lost ? 0.0f : c->d_batt);
    ui_set_color_cache(batt_arc, c->low ? C_AMBER : C_GREEN, LV_PART_INDICATOR, false);
    (void)snprintf(b, sizeof b, "%d%%", (int)lroundf(c->d_batt));
    ui_text_set(cluster_batt, lost ? "—" : b);

    ui_arc_set_pct(range_arc, lost ? 0.0f : c->d_batt);
    ui_text_set(cluster_range, lost ? "—" : c->range_txt);

    gear_set(cluster_gear, 366, 34, 196, &font_s28, &font_r25);
}
