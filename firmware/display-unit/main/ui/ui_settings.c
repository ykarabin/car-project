/* Settings (after PIN): the sections on the left, the chosen one on the right; plus the theme and
 * demo-scene pickers. Only what the display really does is here: sections for the battery, remote
 * control and statistics come with their blocks (see the design prototype). Panel pixels here, not
 * the design coordinates of the gauge screens. */
#include <math.h>
#include <stdio.h>

#include "backlight.h"
#include "comfort_master.h"
#include "rtc.h"
#include "time_edit.h"
#include "ui_priv.h"

#define NAV_W 280
#define MX (NAV_W + 30)       /* the right column */
#define MW ((1024 - 30) - MX) /* its width */
#define PANE_Y 100
#define C_ZONE 0x4a3a14U       /* the "макс" end of a level slider */
#define I_CHECK "\xEF\x80\x8C" /* FontAwesome check */

static const char *const SEC_NAME[SEC_COUNT] = {"Статус",    "Швидкість", "Калібрування",
                                                "Підсвітка", "Час",       "Екран"};

static lv_obj_t *nav_item[SEC_COUNT];
static lv_obj_t *nav_bar[SEC_COUNT];
static lv_obj_t *nav_dot;
static lv_obj_t *pane[SEC_COUNT];
static lv_obj_t *head;
static set_sec_t cur = SEC_STATUS;
static uint32_t live_s = UINT32_MAX;

static lv_obj_t *text(lv_obj_t *p, const lv_font_t *f, uint32_t c, const char *t)
{
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0U);
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0U);
    lv_label_set_text(l, t);
    return l;
}

static lv_obj_t *text_at(lv_obj_t *p, const lv_font_t *f, uint32_t c, int x, int y, const char *t)
{
    lv_obj_t *l = text(p, f, c, t);
    lv_obj_set_pos(l, x, y);
    return l;
}

/* a label of fixed width, its text against the right edge */
static lv_obj_t *text_right(lv_obj_t *p, const lv_font_t *f, uint32_t c, int x, int y, int w)
{
    lv_obj_t *l = text_at(p, f, c, x, y, "");
    lv_obj_set_width(l, w);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0U);
    return l;
}

static lv_obj_t *rbox(lv_obj_t *p, int x, int y, int w, int h, int r, uint32_t c)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, r, 0U);
    lv_obj_set_style_bg_color(o, lv_color_hex(c), 0U);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0U);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static lv_obj_t *button(lv_obj_t *p, const lv_font_t *f, const char *t, int x, int y, int w, int h,
                        lv_event_cb_t cb, void *user)
{
    lv_obj_t *b = ui_button(p, f, t, cb, user);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    return b;
}

/* a card across the right column: a name and a muted note on the left, the control on the right */
static lv_obj_t *card(lv_obj_t *p, int y, int h, const char *name, const char *note,
                      lv_obj_t **note_lbl)
{
    lv_obj_t *c = rbox(p, 0, y, MW, h, 18, C_DIAL);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE); /* taps on the card must not reach the layer */
    const int name_y = (note != NULL) ? ((h / 2) - 30) : ((h / 2) - 14);
    (void)text_at(c, &font_r22, C_TEXT, 20, name_y, name);
    lv_obj_t *n = NULL;
    if (note != NULL) {
        n = text_at(c, &font_r16, C_MUTED, 20, (h / 2) + 4, note);
    }
    if (note_lbl != NULL) {
        *note_lbl = n;
    }
    return c;
}

static lv_obj_t *slider(lv_obj_t *p, int x, int y, int w, int32_t min, int32_t max,
                        lv_event_cb_t cb, void *user)
{
    lv_obj_t *s = lv_slider_create(p);
    lv_slider_set_range(s, min, max);
    lv_obj_set_pos(s, x, y);
    lv_obj_set_size(s, w, 12);
    lv_obj_set_style_bg_color(s, lv_color_hex(C_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s, lv_color_hex(C_RED), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_color(s, lv_color_hex(C_AMBER), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s, lv_color_hex(C_TEXT), LV_PART_KNOB);
    lv_obj_set_style_pad_all(s, 14, LV_PART_KNOB);
    lv_obj_set_style_shadow_width(s, 0, LV_PART_KNOB);
    lv_obj_set_ext_click_area(s, 20);
    (void)lv_obj_add_event_cb(s, cb, LV_EVENT_VALUE_CHANGED, user);
    return s;
}

/* "−  value  +" against the right edge of a card */
static lv_obj_t *stepper(lv_obj_t *c, int h, int val_w, lv_event_cb_t cb, int down, int up)
{
    const int x_plus = MW - 80;
    const int x_val = (x_plus - 10) - val_w;
    const int y = (h - 60) / 2;
    (void)button(c, &font_s32, "−", x_val - 70, y, 60, 60, cb, ui_tag(down));
    lv_obj_t *v = text_at(c, &font_r25, C_TEXT, x_val, (h / 2) - 15, "");
    lv_obj_set_width(v, val_w);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0U);
    (void)button(c, &font_s32, "+", x_plus, y, 60, 60, cb, ui_tag(up));
    return v;
}

/* "☐ name": a box that turns red with a tick, the whole of it one button */
typedef struct {
    lv_obj_t *box;
    lv_obj_t *tick;
} check_t;

static void check_create(lv_obj_t *c, check_t *k, const char *name, int x, lv_event_cb_t cb)
{
    lv_obj_t *b = button(c, &font_r20, name, x, 26, 170, 48, cb, NULL);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0U);
    lv_obj_set_style_border_width(b, 0, 0U);
    lv_obj_align(lv_obj_get_child(b, 0), LV_ALIGN_LEFT_MID, 44, 0);
    k->box = rbox(b, 6, 11, 26, 26, 7, C_DIAL);
    lv_obj_set_style_border_width(k->box, 2, 0U);
    lv_obj_set_style_border_color(k->box, lv_color_hex(C_LINE2), 0U);
    k->tick = text(k->box, &font_i24, C_TEXT, I_CHECK);
    lv_obj_center(k->tick);
}

static void check_set(const check_t *k, bool on)
{
    ui_set_bg(k->box, on ? C_RED : C_DIAL);
    ui_set_color_cache(k->box, on ? C_RED : C_LINE2, 0U, false);
    ui_show(k->tick, on);
}

/* km/h for a limit: макс past the top speed */
static void lim_txt(char *b, size_t n, float v)
{
    if (state_no_limit(v)) {
        (void)snprintf(b, n, "макс");
    } else {
        char num[12];
        fmt_num(num, sizeof num, v, -1);
        (void)snprintf(b, n, "%s км/год", num);
    }
}

/* half km/h slider steps */
static float halves_to_kmh(int32_t v)
{
    return (float)v / 2.0f;
}

static int32_t kmh_to_halves(float kmh)
{
    return (int32_t)lroundf(kmh * 2.0f);
}

/* ---------------- Статус: faults, then what the display knows ---------------- */
enum { FAULT_COMFORT, FAULT_CLOCK, FAULT_SENSORS, FAULT_COUNT };
enum {
    CELL_COMFORT,
    CELL_RADIO,
    CELL_LIGHT,
    CELL_CLOCK,
    CELL_TEMP,
    CELL_HUM,
    CELL_PRESS,
    CELL_LUX,
    CELL_CAR,
    CELL_FW,
    CELL_COUNT
};
static lv_obj_t *fault_row[FAULT_COUNT];
static lv_obj_t *fault_sub[FAULT_COUNT];
static lv_obj_t *ok_row;
static lv_obj_t *cells[CELL_COUNT];
static lv_obj_t *cell_val[CELL_COUNT];

static lv_obj_t *status_row(lv_obj_t *p, uint32_t edge)
{
    lv_obj_t *r = rbox(p, 0, 0, MW, 50, 15, C_DIAL);
    lv_obj_set_style_border_side(r, LV_BORDER_SIDE_LEFT, 0U);
    lv_obj_set_style_border_width(r, 5, 0U);
    lv_obj_set_style_border_color(r, lv_color_hex(edge), 0U);
    return r;
}

static void status_create(lv_obj_t *p)
{
    static const char *const FAULT[FAULT_COUNT][2] = {
        {"Модуль комфорту не відповідає", "радіо й підсвітка недоступні"},
        {"Час не встановлено", "живлення зникало: виставте в розділі Час"},
        {"Датчик не відповідає", ""},
    };
    static const char *const CELL[CELL_COUNT] = {
        "Модуль комфорту", "Радіо", "Підсвітка",  "Годинник",  "Температура",
        "Вологість",       "Тиск",  "Освітлення", "Дані авто", "Прошивка"};
    for (int i = 0; i < FAULT_COUNT; i++) {
        fault_row[i] = status_row(p, C_AMBER);
        (void)text_at(fault_row[i], &font_r18, C_AMBER, 18, 13, FAULT[i][0]);
        fault_sub[i] = text_right(fault_row[i], &font_r16, C_MUTED, MW - 380, 15, 360);
        lv_label_set_text(fault_sub[i], FAULT[i][1]);
    }
    ok_row = status_row(p, C_GREEN);
    (void)text_at(ok_row, &font_i24, C_GREEN, 18, 13, I_CHECK);
    (void)text_at(ok_row, &font_r20, C_TEXT, 56, 13, "Помилок немає");
    const int w = (MW - 8) / 2;
    for (int i = 0; i < CELL_COUNT; i++) {
        cells[i] = rbox(p, 0, 0, w, 50, 15, C_DIAL);
        (void)text_at(cells[i], &font_r18, C_MUTED, 18, 14, CELL[i]);
        cell_val[i] = text_right(cells[i], &font_r20, C_TEXT, w - 188, 13, 170);
    }
}

static void radio_txt(char *b, size_t n, const comfort_view_t *v)
{
    if (!v->online) {
        (void)snprintf(b, n, "—");
    } else if ((v->st.flags & COMFORT_ST_MUTE) != 0U) {
        (void)snprintf(b, n, "тиша");
    } else {
        char f[12];
        fmt_num(f, sizeof f, (float)v->st.freq / 100.0f, 1);
        (void)snprintf(b, n, "%s FM", f);
    }
}

static const char *light_txt(const comfort_view_t *v)
{
    const char *t = "—";
    if (v->online && v->light_ok) {
        t = v->light_ready ? "працює" : "стрічки не під'єднано";
    }
    return t;
}

/* a temperature with its sign: "+12,3°", "−4°" */
static void temp_txt(char *b, size_t n, float c)
{
    char num[12];
    fmt_num(num, sizeof num, fabsf(c), -1);
    const char *sign = "";
    if (c >= 0.05f) {
        sign = "+";
    } else if (c <= -0.05f) {
        sign = "\xe2\x88\x92"; /* U+2212 minus */
    } else {
        /* zero has no sign */
    }
    (void)snprintf(b, n, "%s%s°", sign, num);
}

static void sensor_cells(void)
{
    char b[32];
    if (S.outdoor_ok) {
        temp_txt(b, sizeof b, S.outdoor);
        ui_text_set(cell_val[CELL_TEMP], b);
        (void)snprintf(b, sizeof b, "%d %%", (int)lroundf(S.humidity));
        ui_text_set(cell_val[CELL_HUM], b);
        (void)snprintf(b, sizeof b, "%d гПа", (int)lroundf(S.pressure));
        ui_text_set(cell_val[CELL_PRESS], b);
    } else {
        ui_text_set(cell_val[CELL_TEMP], "—");
        ui_text_set(cell_val[CELL_HUM], "—");
        ui_text_set(cell_val[CELL_PRESS], "—");
    }
    if (S.lux_ok) {
        char n[12];
        fmt_num(n, sizeof n, S.lux, (S.lux < 10.0f) ? 1 : 0);
        (void)snprintf(b, sizeof b, "%s лк", n);
        ui_text_set(cell_val[CELL_LUX], b);
    } else {
        ui_text_set(cell_val[CELL_LUX], "—");
    }
    const char *which = "VEML7700: освітлення";
    if (!S.outdoor_ok && !S.lux_ok) {
        which = "BME280 і VEML7700";
    } else if (!S.outdoor_ok) {
        which = "BME280: температура, вологість, тиск";
    } else {
        /* only the light sensor is missing */
    }
    ui_text_set(fault_sub[FAULT_SENSORS], which);
}

static bool status_refresh(void)
{
    static comfort_view_t v; /* the station list makes it too big for the stack */
    comfort_master_get(&v);
    rtc_time_t t;
    const bool clock_ok = rtc_now(&t);
    const bool fault[FAULT_COUNT] = {!v.online, !clock_ok, !S.outdoor_ok || !S.lux_ok};
    int y = 0;
    for (int i = 0; i < FAULT_COUNT; i++) {
        ui_show(fault_row[i], fault[i]);
        if (fault[i]) {
            lv_obj_set_y(fault_row[i], y);
            y += 58;
        }
    }
    ui_show(ok_row, y == 0);
    if (y == 0) {
        y = 58;
    }
    for (int i = 0; i < CELL_COUNT; i++) {
        lv_obj_set_pos(cells[i], (i % 2) * ((MW + 8) / 2), (y + 6) + ((i / 2) * 58));
    }

    char b[32];
    ui_text_set(cell_val[CELL_COMFORT], v.online ? "на зв'язку" : "немає");
    radio_txt(b, sizeof b, &v);
    ui_text_set(cell_val[CELL_RADIO], b);
    ui_text_set(cell_val[CELL_LIGHT], light_txt(&v));
    if (clock_ok) {
        (void)snprintf(b, sizeof b, "%02d:%02d", t.hour, t.min);
        ui_text_set(cell_val[CELL_CLOCK], b);
    } else {
        ui_text_set(cell_val[CELL_CLOCK], "не встановлено");
    }
    ui_text_set(cell_val[CELL_CAR], "демо, без CAN");
    rtc_time_t bt;
    time_edit_build(&bt, __DATE__, __TIME__);
    (void)snprintf(b, sizeof b, "%02d.%02d.%04d", bt.day, bt.month, bt.year);
    ui_text_set(cell_val[CELL_FW], b);
    sensor_cells();
    return fault[FAULT_COMFORT] || fault[FAULT_CLOCK] || fault[FAULT_SENSORS];
}

/* ---------------- Швидкість: three levels and reverse ---------------- */
#define LIM_X 230
#define LIM_W 300

static lv_obj_t *lim_slider[LEVELS];
static lv_obj_t *lim_zone[LEVELS];
static lv_obj_t *lim_val[LEVELS];
static lv_obj_t *rev_slider;
static lv_obj_t *rev_val;

static void speed_sync(void)
{
    const int32_t top2 = kmh_to_halves(S.top_speed);
    const int32_t max2 = top2 + 2; /* two half-steps of "макс" */
    const int32_t zx = (LIM_W * (top2 - 2)) / (max2 - 2);
    const int32_t stop = (255 * zx) / LIM_W;
    char b[24];
    for (int i = 0; i < LEVELS; i++) {
        const bool none = state_no_limit(S.limits[i]);
        lv_slider_set_range(lim_slider[i], 2, max2);
        lv_slider_set_value(lim_slider[i], none ? max2 : kmh_to_halves(S.limits[i]), LV_ANIM_OFF);
        lv_obj_set_pos(lim_zone[i], LIM_X + zx, lv_obj_get_y(lim_slider[i]));
        lv_obj_set_width(lim_zone[i], LIM_W - zx);
        /* past the top speed the bar turns amber where the zone begins */
        lv_obj_set_style_bg_grad_dir(lim_slider[i], none ? LV_GRAD_DIR_HOR : LV_GRAD_DIR_NONE,
                                     LV_PART_INDICATOR);
        lv_obj_set_style_bg_main_stop(lim_slider[i], stop, LV_PART_INDICATOR);
        lv_obj_set_style_bg_grad_stop(lim_slider[i], stop, LV_PART_INDICATOR);
        lim_txt(b, sizeof b, S.limits[i]);
        lv_label_set_text(lim_val[i], b);
        lv_obj_set_style_text_color(lim_val[i], lv_color_hex(none ? C_AMBER : C_TEXT), 0U);
    }
    lv_slider_set_value(rev_slider, kmh_to_halves(S.rev_limit), LV_ANIM_OFF);
    lim_txt(b, sizeof b, S.rev_limit);
    lv_label_set_text(rev_val, b);
}

static void lim_cb(lv_event_t *e)
{
    /* the amber zone past the top speed snaps to "макс" */
    state_set_limit(ui_tag_of(e), halves_to_kmh(lv_slider_get_value(lv_event_get_target_obj(e))));
    speed_sync();
}

static void rev_cb(lv_event_t *e)
{
    state_set_rev_limit(halves_to_kmh(lv_slider_get_value(lv_event_get_target_obj(e))));
    speed_sync();
}

static void speed_row(lv_obj_t *p, int i)
{
    static const char *const NAME[LEVELS + 1] = {"Черепаха", "Зайчик", "Гепард", "Задній хід"};
    const int y = 40 + (80 * i);
    if (i < LEVELS) {
        lv_obj_t *ic = lv_image_create(p);
        lv_image_set_src(ic, ui_char_img(i + 1, 's'));
        lv_image_set_scale(ic, 140U);
        lv_image_set_pivot(ic, 0, 0);
        lv_obj_set_pos(ic, 0, y + 12);
    } else {
        lv_obj_t *ring = rbox(p, 10, y + 16, 50, 50, LV_RADIUS_CIRCLE, C_BG);
        lv_obj_set_style_border_width(ring, 5, 0U);
        lv_obj_set_style_border_color(ring, lv_color_hex(C_LINE2), 0U);
        lv_obj_center(text(ring, &font_s28, C_TEXT, "R"));
    }
    (void)text_at(p, &font_r22, C_TEXT, 82, y + 28, NAME[i]);
    lv_obj_t *val = text_right(p, &font_r25, C_TEXT, MW - 140, y + 26, 140);
    if (i < LEVELS) {
        (void)rbox(p, LIM_X, y + 36, LIM_W, 12, 6, C_TRACK);
        lim_zone[i] = rbox(p, LIM_X, y + 36, LIM_W, 12, 6, C_ZONE);
        lim_slider[i] = slider(p, LIM_X, y + 36, LIM_W, 2, 22, lim_cb, ui_tag(i));
        /* the boxes below are the track */
        lv_obj_set_style_bg_opa(lim_slider[i], LV_OPA_TRANSP, LV_PART_MAIN);
        lim_val[i] = val;
    } else {
        rev_slider = slider(p, LIM_X, y + 36, LIM_W, 2, kmh_to_halves(REV_MAX), rev_cb, NULL);
        rev_val = val;
    }
}

static void speed_create(lv_obj_t *p)
{
    lv_obj_t *sub = text_at(p, &font_r16, C_MUTED, 0, 0,
                            "Найбільша швидкість на кожному рівні. Жовта зона в кінці — макс: "
                            "рівень не обмежує швидкість.");
    lv_obj_set_width(sub, MW);
    for (int i = 0; i <= LEVELS; i++) {
        speed_row(p, i);
    }
    lv_obj_t *foot = text_at(p, &font_r16, C_MUTED, 0, 372,
                             "Вищий рівень не буває повільнішим за нижчий. Задній хід — не "
                             "швидше за свій ліміт і за активний рівень.");
    lv_obj_set_width(foot, MW);
}

/* ---------------- Калібрування: wheel and top speed ---------------- */
enum { CAL_WHEEL_DOWN, CAL_WHEEL_UP, CAL_TOP_DOWN, CAL_TOP_UP };
static lv_obj_t *wheel_val;
static lv_obj_t *top_val;

static void calib_sync(void)
{
    char b[24];
    char n[12];
    (void)snprintf(b, sizeof b, "%d см", S.wheel_cm);
    lv_label_set_text(wheel_val, b);
    fmt_num(n, sizeof n, S.top_speed, -1);
    (void)snprintf(b, sizeof b, "%s км/год", n);
    lv_label_set_text(top_val, b);
}

static void calib_cb(lv_event_t *e)
{
    const int code = ui_tag_of(e);
    if (code == CAL_WHEEL_DOWN) {
        S.wheel_cm = (S.wheel_cm > 10) ? (S.wheel_cm - 1) : 10;
    } else if (code == CAL_WHEEL_UP) {
        S.wheel_cm = (S.wheel_cm < 30) ? (S.wheel_cm + 1) : 30;
    } else {
        /* a level at "макс" stays there; the others fit under the new top */
        state_set_top_speed(S.top_speed + ((code == CAL_TOP_UP) ? 0.5f : -0.5f));
    }
    calib_sync();
}

static void calib_create(lv_obj_t *p)
{
    lv_obj_t *c = card(p, 0, 100, "Діаметр колеса", "для швидкості й пробігу", NULL);
    wheel_val = stepper(c, 100, 120, calib_cb, CAL_WHEEL_DOWN, CAL_WHEEL_UP);
    c = card(p, 112, 100, "Найбільша швидкість", "кінець шкали спідометра, вище — макс", NULL);
    top_val = stepper(c, 100, 150, calib_cb, CAL_TOP_DOWN, CAL_TOP_UP);
    lv_obj_t *foot =
        text_at(p, &font_r16, C_MUTED, 0, 228,
                "Стрілка впирається в кінець шкали, цифри показують справжню швидкість. "
                "Зафіксована найбільша швидкість з'явиться тут, коли дисплей отримуватиме "
                "швидкість по CAN.");
    lv_obj_set_width(foot, MW);
}

/* ---------------- Підсвітка: the comfort module's strips ---------------- */
static check_t dim_check;
static lv_obj_t *dim_note;

static void light_sync(void)
{
    char b[96];
    if (!S.night_dim) {
        (void)snprintf(b, sizeof b, "стрічки завжди такі, як вибрано");
    } else if (!S.lux_ok) {
        (void)snprintf(b, sizeof b, "датчик світла не відповідає: стрічки як вибрано");
    } else {
        const uint32_t pct = comfort_light_ambient(state_ambient_level()) / 10U;
        (void)snprintf(b, sizeof b, "уночі до 35 %% яскравості, зараз %u %%", (unsigned int)pct);
    }
    ui_text_set(dim_note, b);
    check_set(&dim_check, S.night_dim);
}

static void dim_cb(lv_event_t *e)
{
    (void)e;
    S.night_dim = !S.night_dim;
    light_sync();
}

static void light_create_pane(lv_obj_t *p)
{
    lv_obj_t *c = card(p, 0, 100, "Тьмяніше вночі", "", &dim_note);
    check_create(c, &dim_check, "Увімкнено", MW - 190, dim_cb);
    lv_obj_t *foot = text_at(p, &font_r16, C_MUTED, 0, 116,
                             "За датчиком світла дисплея: у темряві стрічки салону й ніг світять "
                             "слабше, вдень — як вибрала дитина на сторінці Світло.");
    lv_obj_set_width(foot, MW);
}

/* ---------------- Час ---------------- */
static lv_obj_t *tm_val[TIME_FIELDS];
static lv_obj_t *tm_note;
static rtc_time_t edited;

static void tm_show(void)
{
    const int v[TIME_FIELDS] = {edited.hour, edited.min, edited.day, edited.month, edited.year};
    char b[12];
    for (int f = 0; f < (int)TIME_FIELDS; f++) {
        if (f == (int)TIME_YEAR) {
            (void)snprintf(b, sizeof b, "%d", v[f]);
        } else {
            (void)snprintf(b, sizeof b, "%02d", v[f]);
        }
        lv_label_set_text(tm_val[f], b);
    }
}

static void tm_load(void)
{
    const bool known = rtc_now(&edited);
    if (!known) {
        time_edit_build(&edited, __DATE__, __TIME__);
    }
    lv_label_set_text(tm_note, known ?
                                   "Годинник на платі тримає час і без живлення, поки стоїть "
                                   "батарейка." :
                                   "Час невідомий: живлення зникало. Виставте час і збережіть.");
    lv_obj_set_style_text_color(tm_note, lv_color_hex(known ? C_MUTED : C_AMBER), 0U);
    tm_show();
}

/* user data: field * 2 + 1 to step up, field * 2 to step down */
static void tm_step_cb(lv_event_t *e)
{
    const int code = ui_tag_of(e);
    const int field = code / 2;
    time_edit_step(&edited, (time_field_t)field, ((code % 2) == 1) ? 1 : -1);
    tm_show();
}

typedef struct {
    int x;
    int y;
    int w;
    int h;
} rect_t;

static void tm_button(lv_obj_t *p, const char *txt, int code, const rect_t *at)
{
    /* a short tap steps once, holding keeps stepping (a release after a hold is no extra step) */
    lv_obj_t *b = button(p, &font_s32, txt, at->x, at->y, at->w, at->h, NULL, NULL);
    (void)lv_obj_add_event_cb(b, tm_step_cb, LV_EVENT_SHORT_CLICKED, ui_tag(code));
    (void)lv_obj_add_event_cb(b, tm_step_cb, LV_EVENT_LONG_PRESSED_REPEAT, ui_tag(code));
}

static void tm_save_cb(lv_event_t *e)
{
    (void)e;
    edited.sec = 0;
    toast(rtc_set(&edited) ? "Час збережено" :
                             "Годинник на платі не відповідає: час іде лише до вимкнення");
    tm_load();
    live_s = UINT32_MAX;
}

static void time_create(lv_obj_t *p)
{
    static const char *const NAMES[3] = {"День", "Місяць", "Рік"};
    tm_note = text_at(p, &font_r16, C_MUTED, 0, 0, "");
    for (int f = (int)TIME_HOUR; f <= (int)TIME_MIN; f++) { /* hours : minutes, + above, − below */
        const int dx = (f == (int)TIME_HOUR) ? -90 : 90;
        const int cx = (MW / 2) + dx;
        const rect_t up = {cx - 50, 36, 100, 58};
        const rect_t down = {cx - 50, 182, 100, 58};
        tm_button(p, "+", (f * 2) + 1, &up);
        tm_val[f] = text_at(p, &font_s50, C_TEXT, cx - 70, 106, "");
        lv_obj_set_width(tm_val[f], 140);
        lv_obj_set_style_text_align(tm_val[f], LV_TEXT_ALIGN_CENTER, 0U);
        tm_button(p, "−", f * 2, &down);
    }
    lv_obj_t *colon = text_at(p, &font_s50, C_TEXT, (MW / 2) - 20, 101, ":");
    lv_obj_set_width(colon, 40);
    lv_obj_set_style_text_align(colon, LV_TEXT_ALIGN_CENTER, 0U);

    const int w = (MW - 24) / 3;
    for (int i = 0; i < 3; i++) {
        const int f = (int)TIME_DAY + i;
        lv_obj_t *c = rbox(p, i * (w + 12), 262, w, 108, 18, C_DIAL);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        (void)text_at(c, &font_r16, C_MUTED, 16, 10, NAMES[i]);
        const rect_t down = {12, 38, 56, 56};
        const rect_t up = {w - 68, 38, 56, 56};
        tm_button(c, "−", f * 2, &down);
        tm_val[f] = text_at(c, &font_r25, C_TEXT, 0, 52, "");
        lv_obj_set_width(tm_val[f], w);
        lv_obj_set_style_text_align(tm_val[f], LV_TEXT_ALIGN_CENTER, 0U);
        tm_button(c, "+", (f * 2) + 1, &up);
    }
    (void)button(p, &font_r22, "Зберегти", 0, 386, 200, 56, tm_save_cb, NULL);
}

/* ---------------- Екран: theme, brightness, PIN ---------------- */
static lv_obj_t *theme_note;
static lv_obj_t *bright_note;
static lv_obj_t *bright_slider;
static lv_obj_t *bright_val;
static check_t auto_check;

static const char *bright_how(void)
{
    const char *t = backlight_ok() ? "підсвітка екрана" : "затемненням зображення";
    if (S.auto_bright) {
        t = S.lux_ok ? "за датчиком світла" : "датчик світла не відповідає";
    }
    return t;
}

/* also once a second while open: the automatic brightness follows the light */
static void screen_sync(void)
{
    char b[12];
    const bool automatic = ui_brightness_auto();
    const int shown = automatic ? ui_brightness_shown() : S.brightness;
    ui_text_set(theme_note, THEME_NAMES[S.theme]);
    ui_text_set(bright_note, bright_how());
    if (lv_slider_get_value(bright_slider) != (int32_t)(shown / 5)) {
        lv_slider_set_value(bright_slider, shown / 5, LV_ANIM_OFF);
    }
    ui_enable(bright_slider, !automatic);
    (void)snprintf(b, sizeof b, "%d%%", shown);
    ui_text_set(bright_val, b);
    check_set(&auto_check, S.auto_bright);
}

static void auto_cb(lv_event_t *e)
{
    (void)e;
    S.auto_bright = !S.auto_bright;
    ui_apply_brightness();
    screen_sync();
}

static void bright_cb(lv_event_t *e)
{
    S.brightness = (int)lv_slider_get_value(lv_event_get_target_obj(e)) * 5;
    /* the backlight follows the finger; the veil covers the whole screen and redraws every pixel
     * when it changes, so that one only once the finger lifts */
    if (backlight_ok() || (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED)) {
        ui_set_brightness(S.brightness);
    }
    screen_sync();
}

static void theme_open_cb(lv_event_t *e)
{
    (void)e;
    ui_save_settings();
    themes_open();
}

static void pin_change_cb(lv_event_t *e)
{
    (void)e;
    ui_save_settings(); /* the other settings first, as when the settings close */
    pin_change_open();
}

static void screen_create(lv_obj_t *p)
{
    lv_obj_t *c = card(p, 0, 100, "Тема приладів", "", &theme_note);
    (void)button(c, &font_r20, "Змінити", MW - 170, 22, 150, 56, theme_open_cb, NULL);
    c = card(p, 112, 100, "Яскравість", "", &bright_note);
    check_create(c, &auto_check, "Авто", 240, auto_cb);
    bright_slider = slider(c, 370, 44, MW - 500, 6, 20, bright_cb, NULL);
    (void)lv_obj_add_event_cb(bright_slider, bright_cb, LV_EVENT_RELEASED, NULL);
    (void)lv_obj_add_event_cb(bright_slider, bright_cb, LV_EVENT_PRESS_LOST, NULL);
    bright_val = text_right(c, &font_r25, C_TEXT, MW - 110, 35, 90);
    c = card(p, 224, 100, "PIN-код", "вхід у налаштування", NULL);
    (void)button(c, &font_r20, "Змінити", MW - 170, 22, 150, 56, pin_change_cb, NULL);
}

/* ---------------- the frame: nav, header, panes ---------------- */
static void show_sec(set_sec_t s)
{
    cur = s;
    for (int i = 0; i < (int)SEC_COUNT; i++) {
        const bool on = i == (int)s;
        lv_obj_set_style_bg_opa(nav_item[i], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0U);
        lv_obj_set_style_text_color(nav_item[i], lv_color_hex(on ? C_TEXT : C_MUTED), 0U);
        ui_show(nav_bar[i], on);
        ui_show(pane[i], on);
    }
    lv_label_set_text(head, SEC_NAME[s]);
    if (s == SEC_TIME) {
        tm_load();
    }
    live_s = UINT32_MAX;
    settings_tick();
}

static void nav_cb(lv_event_t *e)
{
    show_sec((set_sec_t)ui_tag_of(e));
}

static void close_cb(lv_event_t *e)
{
    (void)e;
    ui_save_settings();
    N.modal = MODAL_NONE;
    ui_apply_layers();
}

static void nav_create(lv_obj_t *l)
{
    static const char *const ICON[SEC_COUNT] = {
        "\xEF\x88\x9E", "\xEF\x8F\xBD", "\xEF\x87\x9E",
        "\xEF\x83\xAB", "\xEF\x80\x97", "\xEF\x84\x88",
    }; /* heartbeat, tachometer, sliders, lightbulb, clock, desktop */
    lv_obj_t *nav = rbox(l, 0, 0, NAV_W, 600, 0, C_DIAL);
    lv_obj_set_style_border_side(nav, LV_BORDER_SIDE_RIGHT, 0U);
    lv_obj_set_style_border_width(nav, 1, 0U);
    lv_obj_set_style_border_color(nav, lv_color_hex(C_LINE), 0U);
    (void)text_at(nav, &font_s28, C_TEXT, 30, 28, "Налаштування");
    for (int i = 0; i < (int)SEC_COUNT; i++) {
        lv_obj_t *it = lv_button_create(nav);
        lv_obj_remove_style_all(it);
        lv_obj_set_pos(it, 15, 90 + (64 * i));
        lv_obj_set_size(it, NAV_W - 30, 60);
        lv_obj_set_style_radius(it, 15, 0U);
        lv_obj_set_style_bg_color(it, lv_color_hex(C_TRACK), 0U);
        (void)lv_obj_add_event_cb(it, nav_cb, LV_EVENT_CLICKED, ui_tag(i));
        nav_bar[i] = rbox(it, 0, 15, 5, 30, 3, C_RED);
        /* icon and name follow the item's text colour */
        lv_obj_t *ic = text_at(it, &font_i24, C_MUTED, 18, 17, ICON[i]);
        (void)lv_obj_remove_local_style_prop(ic, LV_STYLE_TEXT_COLOR, 0U);
        lv_obj_t *nm = text_at(it, &font_r22, C_MUTED, 58, 16, SEC_NAME[i]);
        (void)lv_obj_remove_local_style_prop(nm, LV_STYLE_TEXT_COLOR, 0U);
        nav_item[i] = it;
    }
    nav_dot = rbox(nav_item[SEC_STATUS], NAV_W - 62, 24, 12, 12, LV_RADIUS_CIRCLE, C_AMBER);
}

void settings_create(lv_obj_t *parent)
{
    N.l_settings = ui_layer(parent, true);
    lv_obj_t *l = N.l_settings;
    nav_create(l);
    head = text_at(l, &font_s32, C_TEXT, MX, 32, "");
    (void)button(l, &font_r22, "Закрити", 1024 - 180, 24, 150, 56, close_cb, NULL);

    for (int i = 0; i < (int)SEC_COUNT; i++) {
        pane[i] = lv_obj_create(l);
        lv_obj_remove_style_all(pane[i]);
        lv_obj_set_pos(pane[i], MX, PANE_Y);
        lv_obj_set_size(pane[i], MW, 600 - PANE_Y);
        lv_obj_remove_flag(pane[i], LV_OBJ_FLAG_SCROLLABLE);
    }
    status_create(pane[SEC_STATUS]);
    speed_create(pane[SEC_SPEED]);
    calib_create(pane[SEC_CALIB]);
    light_create_pane(pane[SEC_LIGHT]);
    time_create(pane[SEC_TIME]);
    screen_create(pane[SEC_SCREEN]);
}

void settings_open(set_sec_t sec)
{
    speed_sync();
    calib_sync();
    light_sync();
    screen_sync();
    N.modal = MODAL_SETTINGS;
    show_sec(sec);
    ui_apply_layers();
}

/* the status follows the car once a second while the settings are open */
void settings_tick(void)
{
    if (N.modal != MODAL_SETTINGS) {
        return;
    }
    const uint32_t s = lv_tick_get() / 1000U;
    if (s == live_s) {
        return;
    }
    live_s = s;
    ui_show(nav_dot, status_refresh());
    if (cur == SEC_SCREEN) {
        screen_sync();
    } else if (cur == SEC_LIGHT) {
        light_sync();
    } else {
        /* the other sections do not follow the sensors */
    }
}

/* ---------------- demo scene picker ---------------- */
static modal_t demo_from = MODAL_NONE;

static void scene_cb(lv_event_t *e)
{
    ui_scene((scene_t)ui_tag_of(e));
}

void demo_open(void)
{
    if (N.modal == MODAL_DEMO) {
        return;
    }
    if (N.modal == MODAL_SETTINGS) {
        ui_save_settings();
    }
    demo_from = N.modal;
    N.modal = MODAL_DEMO;
    ui_apply_layers();
}

static void back_cb(lv_event_t *e)
{
    (void)e;
    if (demo_from == MODAL_SETTINGS) {
        settings_open(cur);
    } else {
        N.modal = (demo_from == MODAL_PIN) ? MODAL_PIN : MODAL_NONE;
        ui_apply_layers();
    }
}

void demo_create(lv_obj_t *parent)
{
    N.l_demo = ui_layer(parent, true);
    lv_obj_t *l = N.l_demo;
    (void)text_at(l, &font_s32, C_TEXT, 35, 30, "Демо-сцени");
    (void)button(l, &font_r22, "Назад", 1024 - 185, 24, 150, 56, back_cb, NULL);
    (void)text_at(l, &font_r16, C_MUTED, 35, 100,
                  "Дані імітуються. На машині їх даватиме CAN-шина.");

    const int w = (1024 - 118) / 4; /* four columns, 16 px apart */
    for (int i = 0; i < (int)SCENE_COUNT; i++) {
        (void)button(l, &font_r22, UI_SCENES[i], 35 + ((i % 4) * (w + 16)), 140 + ((i / 4) * 80), w,
                     68, scene_cb, ui_tag(i));
    }
}

/* ---------------- theme picker (Settings -> Тема) ---------------- */
static lv_obj_t *th_card[THEME_COUNT];

static void themes_refresh(void)
{
    for (int t = 0; t < (int)THEME_COUNT; t++) {
        const bool on = S.theme == t;
        lv_obj_set_style_border_color(th_card[t], lv_color_hex(on ? C_RED : C_LINE), 0U);
        lv_obj_set_style_border_width(th_card[t], on ? 3 : 2, 0U);
    }
}

static void theme_pick_cb(lv_event_t *e)
{
    ui_set_theme(ui_tag_of(e), true);
    themes_refresh();
}

static void themes_back_cb(lv_event_t *e)
{
    (void)e;
    settings_open(SEC_SCREEN);
}

void themes_create(lv_obj_t *parent)
{
    static const char *const HINT[THEME_COUNT] = {"Три циферблати, як у Porsche",
                                                  "Великий персонаж і дорога",
                                                  "Фото авто й велика швидкість"};
    N.l_themes = ui_layer(parent, true);
    lv_obj_t *l = N.l_themes;
    (void)text_at(l, &font_s32, C_TEXT, 35, 30, "Тема приладів");
    (void)button(l, &font_r22, "Назад", 1024 - 185, 24, 150, 56, themes_back_cb, NULL);
    (void)text_at(l, &font_r16, C_MUTED, 35, 100,
                  "Вигляд головного екрана. Теми перемикає й свайп угору чи вниз на сторінці "
                  "Їзда.");

    const int w = (1024 - 102) / 3; /* three columns, 16 px apart, one row */
    for (int i = 0; i < (int)THEME_COUNT; i++) {
        lv_obj_t *c = button(l, &font_s28, THEME_NAMES[i], 35 + (i * (w + 16)), 170, w, 170,
                             theme_pick_cb, ui_tag(i));
        th_card[i] = c;
        lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_align(lv_obj_get_child(c, 0), LV_ALIGN_TOP_LEFT, 6, 10);
        lv_obj_t *d = text(c, &font_r18, C_MUTED, HINT[i]);
        lv_obj_set_width(d, w - 40);
        lv_obj_align(d, LV_ALIGN_TOP_LEFT, 6, 64);
    }
    themes_refresh();
}

void themes_open(void)
{
    themes_refresh();
    N.modal = MODAL_THEMES;
    ui_apply_layers();
}
