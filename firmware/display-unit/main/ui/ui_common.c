#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui_priv.h"

/* Origin of the parent being filled, in panel pixels: helpers that take design coordinates subtract
 * it, so children of a card can be written in the same design coordinates as everything else. */
static int32_t g_ox;
static int32_t g_oy;

void ui_origin(int32_t ox, int32_t oy)
{
    g_ox = ox;
    g_oy = oy;
}

lv_obj_t *ui_layer(lv_obj_t *parent, bool opaque)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, LV_PCT(100), LV_PCT(100));
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    if (opaque) {
        lv_obj_set_style_bg_color(o, lv_color_hex(C_BG), 0);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    }
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    return o;
}

lv_obj_t *ui_box(lv_obj_t *parent, int x, int y, int w, int h, int radius, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, PX(x) - g_ox, PY(y) - g_oy);
    lv_obj_set_size(o, PS(w), PS(h));
    lv_obj_set_style_radius(o, (radius >= 0) ? PS(radius) : LV_RADIUS_CIRCLE, 0U);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

void ui_text_move(lv_obj_t *l, halign_t align, int x, int y)
{
    const lv_font_t *f = lv_obj_get_style_text_font(l, 0);
    const int32_t top = PY(y) - (f->line_height - f->base_line);
    lv_obj_set_pos(l, PX(x) - g_ox, top - g_oy);
    /* anchor via translate so the label box stays tight (small redraw areas) */
    int32_t shift = 0;
    if (align == ALIGN_C) {
        shift = LV_PCT(-50);
    } else if (align == ALIGN_R) {
        shift = LV_PCT(-100);
    } else {
        /* anchored at the left */
    }
    lv_obj_set_style_translate_x(l, shift, 0U);
}

lv_obj_t *ui_text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, halign_t align, int x,
                  int y, const char *txt)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, txt);
    ui_text_move(l, align, x, y);
    return l;
}

void ui_text_set(lv_obj_t *l, const char *txt)
{
    if (strcmp(lv_label_get_text(l), txt) != 0) {
        lv_label_set_text(l, txt);
    }
}

void ui_set_color_cache(lv_obj_t *obj, uint32_t color, lv_style_selector_t sel, bool text)
{
    const lv_color_t c = lv_color_hex(color);
    if (text) {
        if (!lv_color_eq(lv_obj_get_style_text_color(obj, sel), c)) {
            lv_obj_set_style_text_color(obj, c, sel);
        }
    } else if (lv_obj_check_type(obj, &lv_arc_class)) {
        if (!lv_color_eq(lv_obj_get_style_arc_color(obj, sel), c)) {
            lv_obj_set_style_arc_color(obj, c, sel);
        }
    } else {
        if (!lv_color_eq(lv_obj_get_style_border_color(obj, sel), c)) {
            lv_obj_set_style_border_color(obj, c, sel);
        }
    }
}

lv_obj_t *ui_arc(lv_obj_t *parent, int cx, int cy, int r, int width, uint32_t color, bool rounded)
{
    lv_obj_t *a = lv_arc_create(parent);
    const int32_t size = (2 * PS(r)) + PS(width);
    lv_obj_set_size(a, size, size);
    lv_obj_set_pos(a, PX(cx) - (size / 2), PY(cy) - (size / 2));
    lv_arc_set_bg_angles(a, 150, 30);
    lv_arc_set_range(a, 0, 1000);
    lv_arc_set_value(a, 0);
    lv_obj_remove_style(a, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_pad_all(a, 0, 0);
    lv_obj_set_style_arc_width(a, PS(width), LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, PS(width), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(C_TRACK), LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, rounded, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(a, rounded, LV_PART_INDICATOR);
    return a;
}

void ui_arc_set_pct(lv_obj_t *a, float pct)
{
    const float p = fminf(100.0f, fmaxf(0.0f, pct));
    const int32_t v = (int32_t)lroundf(p * 10.0f);
    if (lv_arc_get_value(a) != v) {
        lv_arc_set_value(a, v);
    }
    /* a zero-length rounded indicator would still draw a dot */
    const lv_opa_t opa = (p < 0.6f) ? LV_OPA_TRANSP : LV_OPA_COVER;
    if ((lv_anim_get(a, NULL) == NULL) && (lv_obj_get_style_arc_opa(a, LV_PART_INDICATOR) != opa)) {
        lv_obj_set_style_arc_opa(a, opa, LV_PART_INDICATOR);
    }
}

void ui_set_bg(lv_obj_t *obj, uint32_t color)
{
    const lv_color_t c = lv_color_hex(color);
    if (!lv_color_eq(lv_obj_get_style_bg_color(obj, 0), c)) {
        lv_obj_set_style_bg_color(obj, c, 0);
    }
}

static void btn_style(lv_obj_t *b)
{
    lv_obj_set_style_bg_color(b, lv_color_hex(C_DIAL), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_TRACK), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_radius(b, PS(14), 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_text_color(b, lv_color_hex(C_TEXT), 0);
    lv_obj_set_style_opa(b, LV_OPA_40, LV_STATE_DISABLED);
}

lv_obj_t *ui_button(lv_obj_t *parent, const lv_font_t *font, const char *txt, lv_event_cb_t cb,
                    void *user)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    btn_style(b);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, font, 0);
    lv_label_set_text(l, txt);
    lv_obj_center(l);
    if (cb != NULL) {
        (void)lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    }
    return b;
}

lv_obj_t *ui_button_at(lv_obj_t *parent, int x, int y, int w, int h, const lv_font_t *font,
                       const char *txt, lv_event_cb_t cb, void *user)
{
    lv_obj_t *b = ui_button(parent, font, txt, cb, user);
    lv_obj_set_pos(b, PX(x), PY(y));
    lv_obj_set_size(b, PS(w), PS(h));
    return b;
}

/* LVGL hands an event's user data back as void *: the screens pass small integers in it. These two
 * are the only conversions between the two. */
void *ui_tag(int v)
{
    /* cppcheck-suppress misra-c2012-11.6 ; an integer carried in LVGL's void * user data */
    return (void *)(intptr_t)v;
}

int ui_tag_of(lv_event_t *e)
{
    /* cppcheck-suppress misra-c2012-11.6 ; the integer ui_tag() put in the user data */
    const intptr_t v = (intptr_t)lv_event_get_user_data(e);
    return (int)v;
}

void ui_button_on(lv_obj_t *b, bool on)
{
    const lv_color_t c = lv_color_hex(on ? C_RED : C_DIAL);
    if (!lv_color_eq(lv_obj_get_style_bg_color(b, 0), c)) {
        lv_obj_set_style_bg_color(b, c, 0);
        lv_obj_set_style_border_color(b, lv_color_hex(on ? C_RED : C_LINE), 0);
    }
}

void ui_enable(lv_obj_t *o, bool on)
{
    if (lv_obj_has_state(o, LV_STATE_DISABLED) == on) {
        lv_obj_set_state(o, LV_STATE_DISABLED, !on);
    }
}

void ui_show(lv_obj_t *o, bool on)
{
    if (on == lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_set_flag(o, LV_OBJ_FLAG_HIDDEN, !on);
    }
}

static void pulse_arc_cb(void *obj, int32_t v)
{
    lv_obj_set_style_arc_opa(obj, (lv_opa_t)v, LV_PART_INDICATOR);
}
static void pulse_border_cb(void *obj, int32_t v)
{
    lv_obj_set_style_border_opa(obj, (lv_opa_t)v, 0);
}
static void pulse_line_cb(void *obj, int32_t v)
{
    lv_obj_set_style_line_opa(obj, (lv_opa_t)v, 0);
}

void ui_pulse(lv_obj_t *obj, bool on, lv_style_selector_t part)
{
    lv_anim_exec_xcb_t cb = pulse_border_cb;
    if (lv_obj_check_type(obj, &lv_line_class)) {
        cb = pulse_line_cb;
    } else if (part == (lv_style_selector_t)LV_PART_INDICATOR) {
        cb = pulse_arc_cb;
    } else {
        /* a ring: its border pulses */
    }
    const bool running = lv_anim_get(obj, cb) != NULL;
    if (on == running) {
        return;
    }
    if (!on) {
        (void)lv_anim_delete(obj, cb);
        cb(obj, LV_OPA_COVER);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, cb);
    /* a 2 Hz blink instead of a smooth fade: every step repaints the whole arc/ring,
     * which costs ~100 ms on the S3, so only two repaints per second */
    /* a polyline overlaps itself at the joints, so it blinks fully on/off instead */
    lv_anim_set_values(&a, (int32_t)LV_OPA_COVER,
                       (cb == pulse_line_cb) ? (int32_t)LV_OPA_TRANSP : 110);
    lv_anim_set_duration(&a, 500);
    lv_anim_set_reverse_duration(&a, 500);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_step);
    (void)lv_anim_start(&a);
}

const lv_image_dsc_t *ui_char_img(int level, char size)
{
    static const lv_image_dsc_t *const s[] = {&img_turtle_s, &img_hare_s,
                                              &img_cheetah_s}; /* settings rows (alpha) */
    static const lv_image_dsc_t *const t[] = {&img_turtle_t, &img_hare_t,
                                              &img_cheetah_t}; /* top bar, opaque */
    static const lv_image_dsc_t *const c[] = {&img_turtle_lc, &img_hare_lc, &img_cheetah_lc};
    static const lv_image_dsc_t *const k[] = {&img_turtle_lk, &img_hare_lk, &img_cheetah_lk};
    int i = 0;
    if (level > 3) {
        i = 2;
    } else if (level > 1) {
        i = level - 1;
    } else {
        /* the turtle */
    }
    const lv_image_dsc_t *img = s[i];
    if (size == 'c') {
        img = c[i];
    } else if (size == 'k') {
        img = k[i];
    } else if (size == 't') {
        img = t[i];
    } else {
        /* the settings row sprite */
    }
    return img;
}

/* Mirrored copy of a sprite, built in RAM when reverse gear needs it and freed when it ends.
 * LVGL 9.4 has no cheap image flip (a transform redraws every pixel through the slow path), and a
 * stored mirrored copy would cost 35 KB (small) or 129 KB (Kids) per character for a rare state.
 * RGB565A8 layout: the RGB565 plane (w*h*2 bytes) followed by the A8 plane (w*h bytes); RGB565 has
 * no alpha plane. Two descriptors alternate, so LVGL always sees a new source pointer when the
 * content changes (a level change while reversing). */
typedef struct {
    lv_image_dsc_t dsc[2];
    uint8_t *buf;
    int level;
    int idx;
} flip_t;
static flip_t flip_small;
static flip_t flip_big;

/* mirrors one plane of bpp bytes per pixel */
static void mirror(uint8_t *dst, const uint8_t *src, uint32_t w, uint32_t h, uint32_t bpp)
{
    for (uint32_t y = 0U; y < h; y++) {
        for (uint32_t x = 0U; x < w; x++) {
            const uint32_t to = ((y * w) + x) * bpp;
            const uint32_t from = ((y * w) + ((w - 1U) - x)) * bpp;
            for (uint32_t b = 0U; b < bpp; b++) {
                dst[to + b] = src[from + b];
            }
        }
    }
}

static const lv_image_dsc_t *flip_get(flip_t *f, const lv_image_dsc_t *src, int level)
{
    const uint32_t w = src->header.w;
    const uint32_t h = src->header.h;
    const bool alpha = src->header.cf == (uint32_t)LV_COLOR_FORMAT_RGB565A8;
    if ((f->buf != NULL) && (f->level == level)) {
        return &f->dsc[f->idx];
    }
    if (f->buf == NULL) {
        /* cppcheck-suppress misra-c2012-11.5 ; LVGL's allocator returns void * */
        f->buf = lv_malloc(w * h * (alpha ? 3U : 2U));
        if (f->buf == NULL) {
            return src; /* out of memory: show the unmirrored sprite */
        }
    }
    mirror(f->buf, src->data, w, h, 2U);
    if (alpha) {
        mirror(&f->buf[w * h * 2U], &src->data[w * h * 2U], w, h, 1U);
    }
    f->idx = (f->idx == 0) ? 1 : 0;
    f->dsc[f->idx] = *src;
    f->dsc[f->idx].data = f->buf;
    f->level = level;
    return &f->dsc[f->idx];
}

const lv_image_dsc_t *ui_char_flipped(int level, bool big)
{
    return big ? flip_get(&flip_big, ui_char_img(level, 'k'), level) :
                 flip_get(&flip_small, ui_char_img(level, 't'), level);
}

void ui_char_flip_release(bool big)
{
    flip_t *f = big ? &flip_big : &flip_small;
    if (f->buf == NULL) {
        return;
    }
    lv_free(f->buf);
    f->buf = NULL;
    f->level = 0;
}
