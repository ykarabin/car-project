/* Settings (after PIN): the sections on the left, the chosen one on the right; plus the theme and demo-scene pickers.
 * Only what the display really does is here: sections for the battery, remote control and statistics come with
 * their blocks (see the design prototype). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "backlight.h"
#include "comfort_master.h"
#include "rtc.h"
#include "ui_priv.h"

#define NAV_W  280
#define MX     (NAV_W + 30)        /* the right column, panel pixels */
#define MW     (1024 - 30 - MX)
#define PANE_Y 100
#define C_ZONE 0x4a3a14            /* the "макс" end of a level slider */

#define I_STATUS "\xEF\x88\x9E"
#define I_SPEED  "\xEF\x8F\xBD"
#define I_CALIB  "\xEF\x87\x9E"
#define I_TIME   "\xEF\x80\x97"
#define I_SCREEN "\xEF\x84\x88"
#define I_CHECK  "\xEF\x80\x8C"

static const char *const SEC_ICON[SEC_COUNT] = {I_STATUS, I_SPEED, I_CALIB, I_TIME, I_SCREEN};
static const char *const SEC_NAME[SEC_COUNT] = {"Статус", "Швидкість", "Калібрування", "Час", "Екран"};
static const char *const LEVEL_NAME[3] = {"Черепаха", "Зайчик", "Гепард"};

static lv_obj_t *nav_item[SEC_COUNT], *nav_bar[SEC_COUNT], *nav_dot, *pane[SEC_COUNT], *head;
static set_sec_t cur = SEC_STATUS;
static uint32_t live_s = UINT32_MAX;

static lv_obj_t *label(lv_obj_t *p, const lv_font_t *f, uint32_t c, const char *t)
{
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
    lv_label_set_text(l, t);
    return l;
}

static lv_obj_t *label_at(lv_obj_t *p, const lv_font_t *f, uint32_t c, int x, int y, const char *t)
{
    lv_obj_t *l = label(p, f, c, t);
    lv_obj_set_pos(l, x, y);
    return l;
}

/* a label of fixed width, its text against the right edge */
static lv_obj_t *label_r(lv_obj_t *p, const lv_font_t *f, uint32_t c, int x, int y, int w)
{
    lv_obj_t *l = label_at(p, f, c, x, y, "");
    lv_obj_set_width(l, w);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
    return l;
}

static lv_obj_t *rbox(lv_obj_t *p, int x, int y, int w, int h, int r, uint32_t c)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, r, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(c), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static lv_obj_t *button(lv_obj_t *p, const lv_font_t *f, const char *t, int x, int y, int w, int h, lv_event_cb_t cb,
                        void *user)
{
    lv_obj_t *b = ui_button(p, f, t, cb, user);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    return b;
}

/* a card across the right column: a name and a muted note on the left, the control on the right */
static lv_obj_t *card(lv_obj_t *p, int y, int h, const char *name, const char *note, lv_obj_t **note_lbl)
{
    lv_obj_t *c = rbox(p, 0, y, MW, h, 18, C_DIAL);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);   /* taps on the card must not fall through to the layer */
    label_at(c, &font_r22, C_TEXT, 20, note ? h / 2 - 30 : h / 2 - 14, name);
    lv_obj_t *n = note ? label_at(c, &font_r16, C_MUTED, 20, h / 2 + 4, note) : NULL;
    if (note_lbl) *note_lbl = n;
    return c;
}

static lv_obj_t *slider(lv_obj_t *p, int x, int y, int w, int32_t min, int32_t max, lv_event_cb_t cb, void *user)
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
    lv_obj_add_event_cb(s, cb, LV_EVENT_VALUE_CHANGED, user);
    return s;
}

/* "−  value  +" against the right edge of a card */
static lv_obj_t *stepper(lv_obj_t *c, int h, int val_w, lv_event_cb_t cb, int down, int up)
{
    const int x_plus = MW - 20 - 60, x_val = x_plus - 10 - val_w, y = (h - 60) / 2;
    button(c, &font_s32, "−", x_val - 10 - 60, y, 60, 60, cb, (void *)(intptr_t)down);
    lv_obj_t *v = label_at(c, &font_r25, C_TEXT, x_val, h / 2 - 15, "");
    lv_obj_set_width(v, val_w);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
    button(c, &font_s32, "+", x_plus, y, 60, 60, cb, (void *)(intptr_t)up);
    return v;
}

/* km/h for a limit: макс past the top speed */
static void lim_txt(char *b, size_t n, float v)
{
    char num[12];
    fmt_num(num, sizeof num, v, -1);
    if (v > S.top_speed) snprintf(b, n, "макс");
    else snprintf(b, n, "%s км/год", num);
}

/* the build date, dd.mm.yyyy, and the build time as a struct tm */
static void build_time(struct tm *t)
{
    static const char MON[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char m[4] = "";
    int d = 1, y = 2026, h = 0, mi = 0;
    sscanf(__DATE__, "%3s %d %d", m, &d, &y);
    sscanf(__TIME__, "%d:%d", &h, &mi);
    const char *at = strstr(MON, m);
    memset(t, 0, sizeof *t);
    t->tm_mon = at ? (int)(at - MON) / 3 : 0;
    t->tm_mday = d;
    t->tm_year = y - 1900;
    t->tm_hour = h;
    t->tm_min = mi;
}

/* ---------------- Статус: faults, then what the display knows ---------------- */
enum { FAULT_COMFORT, FAULT_CLOCK, FAULT_COUNT };
enum { CELL_COMFORT, CELL_RADIO, CELL_LIGHT, CELL_CLOCK, CELL_CAR, CELL_FW, CELL_COUNT };
static lv_obj_t *fault_row[FAULT_COUNT], *ok_row, *cell[CELL_COUNT], *cell_val[CELL_COUNT];

static lv_obj_t *status_row(lv_obj_t *p, uint32_t edge)
{
    lv_obj_t *r = rbox(p, 0, 0, MW, 50, 15, C_DIAL);
    lv_obj_set_style_border_side(r, LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_border_width(r, 5, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(edge), 0);
    return r;
}

static void status_create(lv_obj_t *p)
{
    static const char *const FAULT[FAULT_COUNT][2] = {
        {"Модуль комфорту не відповідає", "радіо й підсвітка недоступні"},
        {"Час не встановлено", "живлення зникало: виставте в розділі Час"},
    };
    static const char *const CELL[CELL_COUNT] = {"Модуль комфорту", "Радіо", "Підсвітка", "Годинник", "Дані авто", "Прошивка"};
    for (int i = 0; i < FAULT_COUNT; i++) {
        fault_row[i] = status_row(p, C_AMBER);
        label_at(fault_row[i], &font_r18, C_AMBER, 18, 13, FAULT[i][0]);
        lv_obj_t *s = label_r(fault_row[i], &font_r16, C_MUTED, MW - 20 - 360, 15, 360);
        lv_label_set_text(s, FAULT[i][1]);
    }
    ok_row = status_row(p, C_GREEN);
    label_at(ok_row, &font_i24, C_GREEN, 18, 13, I_CHECK);
    label_at(ok_row, &font_r20, C_TEXT, 56, 13, "Помилок немає");
    const int w = (MW - 8) / 2;
    for (int i = 0; i < CELL_COUNT; i++) {
        cell[i] = rbox(p, 0, 0, w, 50, 15, C_DIAL);
        label_at(cell[i], &font_r18, C_MUTED, 18, 14, CELL[i]);
        cell_val[i] = label_r(cell[i], &font_r20, C_TEXT, w - 18 - 170, 13, 170);
    }
}

static bool status_refresh(void)
{
    static comfort_view_t v;   /* the station list makes it too big for the stack */
    comfort_master_get(&v);
    struct tm t;
    const bool clock_ok = rtc_now(&t);
    const bool fault[FAULT_COUNT] = {!v.online, !clock_ok};
    int y = 0;
    for (int i = 0; i < FAULT_COUNT; i++) {
        ui_show(fault_row[i], fault[i]);
        if (fault[i]) {
            lv_obj_set_y(fault_row[i], y);
            y += 58;
        }
    }
    ui_show(ok_row, y == 0);
    if (y == 0) y = 58;
    for (int i = 0; i < CELL_COUNT; i++) lv_obj_set_pos(cell[i], (i % 2) * ((MW + 8) / 2), y + 6 + (i / 2) * 58);

    char b[32], f[12];
    ui_text_set(cell_val[CELL_COMFORT], v.online ? "на зв'язку" : "немає");
    if (!v.online) snprintf(b, sizeof b, "—");
    else if (v.st.flags & COMFORT_ST_MUTE) snprintf(b, sizeof b, "тиша");
    else {
        fmt_num(f, sizeof f, v.st.freq / 100.0f, 1);
        snprintf(b, sizeof b, "%s FM", f);
    }
    ui_text_set(cell_val[CELL_RADIO], b);
    ui_text_set(cell_val[CELL_LIGHT], !v.online || !v.light_ok ? "—" : (v.light_ready ? "працює" : "стрічки не під'єднано"));
    if (clock_ok) snprintf(b, sizeof b, "%02d:%02d", t.tm_hour, t.tm_min);
    ui_text_set(cell_val[CELL_CLOCK], clock_ok ? b : "не встановлено");
    ui_text_set(cell_val[CELL_CAR], "демо, без CAN");
    struct tm bt;
    build_time(&bt);
    snprintf(b, sizeof b, "%02d.%02d.%04d", bt.tm_mday, bt.tm_mon + 1, bt.tm_year + 1900);
    ui_text_set(cell_val[CELL_FW], b);
    return fault[FAULT_COMFORT] || fault[FAULT_CLOCK];
}

/* ---------------- Швидкість: three levels and reverse ---------------- */
static lv_obj_t *lim_slider[3], *lim_zone[3], *lim_val[3], *rev_slider, *rev_val;

#define LIM_X 230
#define LIM_W 300

static void speed_sync(void)
{
    const int32_t top2 = (int32_t)lroundf(S.top_speed * 2), max2 = top2 + 2;   /* two half-steps of "макс" */
    char b[24];
    for (int i = 0; i < 3; i++) {
        const bool none = S.limits[i] > S.top_speed;
        lv_slider_set_range(lim_slider[i], 2, max2);
        lv_slider_set_value(lim_slider[i], none ? max2 : (int32_t)lroundf(S.limits[i] * 2), LV_ANIM_OFF);
        const int zx = LIM_W * (top2 - 2) / (max2 - 2);
        lv_obj_set_pos(lim_zone[i], LIM_X + zx, lv_obj_get_y(lim_slider[i]));
        lv_obj_set_width(lim_zone[i], LIM_W - zx);
        /* past the top speed the bar turns amber where the zone begins */
        lv_obj_set_style_bg_grad_dir(lim_slider[i], none ? LV_GRAD_DIR_HOR : LV_GRAD_DIR_NONE, LV_PART_INDICATOR);
        lv_obj_set_style_bg_main_stop(lim_slider[i], (int32_t)(255 * zx / LIM_W), LV_PART_INDICATOR);
        lv_obj_set_style_bg_grad_stop(lim_slider[i], (int32_t)(255 * zx / LIM_W), LV_PART_INDICATOR);
        lim_txt(b, sizeof b, S.limits[i]);
        lv_label_set_text(lim_val[i], b);
        lv_obj_set_style_text_color(lim_val[i], lv_color_hex(none ? C_AMBER : C_TEXT), 0);
    }
    lv_slider_set_value(rev_slider, (int32_t)lroundf(S.rev_limit * 2), LV_ANIM_OFF);
    lim_txt(b, sizeof b, S.rev_limit);
    lv_label_set_text(rev_val, b);
}

static void lim_cb(lv_event_t *e)
{
    const int i = (int)(intptr_t)lv_event_get_user_data(e);
    const float raw = lv_slider_get_value(lv_event_get_target_obj(e)) / 2.0f;
    const float v = raw > S.top_speed ? LIMIT_NONE : raw;   /* the amber zone snaps to "макс" */
    S.limits[i] = v;
    for (int j = i + 1; j < 3; j++) if (S.limits[j] < v) S.limits[j] = v;   /* turtle <= hare <= cheetah */
    for (int j = i - 1; j >= 0; j--) if (S.limits[j] > v) S.limits[j] = v;
    speed_sync();
}

static void rev_cb(lv_event_t *e)
{
    S.rev_limit = lv_slider_get_value(lv_event_get_target_obj(e)) / 2.0f;
    speed_sync();
}

static void speed_create(lv_obj_t *p)
{
    lv_obj_t *sub = label_at(p, &font_r16, C_MUTED, 0, 0,
                             "Найбільша швидкість на кожному рівні. Жовта зона в кінці — макс: рівень не обмежує швидкість.");
    lv_obj_set_width(sub, MW);
    for (int i = 0; i < 4; i++) {
        const int y = 40 + 80 * i;
        if (i < 3) {
            lv_obj_t *ic = lv_image_create(p);
            lv_image_set_src(ic, ui_char_img(i + 1, 's'));
            lv_image_set_scale(ic, 140);
            lv_image_set_pivot(ic, 0, 0);
            lv_obj_set_pos(ic, 0, y + 12);
        } else {
            lv_obj_t *ring = rbox(p, 10, y + 16, 50, 50, LV_RADIUS_CIRCLE, C_BG);
            lv_obj_set_style_border_width(ring, 5, 0);
            lv_obj_set_style_border_color(ring, lv_color_hex(C_LINE2), 0);
            lv_obj_t *r = label(ring, &font_s28, C_TEXT, "R");
            lv_obj_center(r);
        }
        label_at(p, &font_r22, C_TEXT, 82, y + 28, i < 3 ? LEVEL_NAME[i] : "Задній хід");
        lv_obj_t *val = label_r(p, &font_r25, C_TEXT, MW - 140, y + 26, 140);
        if (i < 3) {
            rbox(p, LIM_X, y + 36, LIM_W, 12, 6, C_TRACK);
            lim_zone[i] = rbox(p, LIM_X, y + 36, LIM_W, 12, 6, C_ZONE);
            lim_slider[i] = slider(p, LIM_X, y + 36, LIM_W, 2, 22, lim_cb, (void *)(intptr_t)i);
            lv_obj_set_style_bg_opa(lim_slider[i], LV_OPA_TRANSP, LV_PART_MAIN);   /* the boxes below are the track */
            lim_val[i] = val;
        } else {
            rev_slider = slider(p, LIM_X, y + 36, LIM_W, 2, (int32_t)(REV_MAX * 2), rev_cb, NULL);
            rev_val = val;
        }
    }
    lv_obj_t *foot = label_at(p, &font_r16, C_MUTED, 0, 372,
                              "Вищий рівень не буває повільнішим за нижчий. Задній хід — не швидше за свій ліміт і за активний рівень.");
    lv_obj_set_width(foot, MW);
}

/* ---------------- Калібрування: wheel and top speed ---------------- */
static lv_obj_t *wheel_val, *top_val;

static void calib_sync(void)
{
    char b[24], n[12];
    snprintf(b, sizeof b, "%d см", S.wheel_cm);
    lv_label_set_text(wheel_val, b);
    fmt_num(n, sizeof n, S.top_speed, -1);
    snprintf(b, sizeof b, "%s км/год", n);
    lv_label_set_text(top_val, b);
}

/* user data: 0/1 wheel down/up, 2/3 top speed down/up */
static void calib_cb(lv_event_t *e)
{
    const int code = (int)(intptr_t)lv_event_get_user_data(e);
    const int d = (code & 1) ? 1 : -1;
    if (code < 2) {
        S.wheel_cm = S.wheel_cm + d < 10 ? 10 : (S.wheel_cm + d > 30 ? 30 : S.wheel_cm + d);
    } else {
        S.top_speed = fminf(TOP_MAX, fmaxf(TOP_MIN, S.top_speed + d * 0.5f));
        for (int i = 0; i < 3; i++)   /* a level at "макс" stays there; others fit under the new top */
            if (S.limits[i] < LIMIT_NONE) S.limits[i] = fminf(S.limits[i], S.top_speed);
    }
    calib_sync();
}

static void calib_create(lv_obj_t *p)
{
    lv_obj_t *c = card(p, 0, 100, "Діаметр колеса", "для швидкості й пробігу", NULL);
    wheel_val = stepper(c, 100, 120, calib_cb, 0, 1);
    c = card(p, 112, 100, "Найбільша швидкість", "кінець шкали спідометра, вище — макс", NULL);
    top_val = stepper(c, 100, 150, calib_cb, 2, 3);
    lv_obj_t *foot = label_at(p, &font_r16, C_MUTED, 0, 228,
                              "Стрілка впирається в кінець шкали, цифри показують справжню швидкість. Зафіксована найбільша "
                              "швидкість з'явиться тут, коли дисплей отримуватиме швидкість по CAN.");
    lv_obj_set_width(foot, MW);
}

/* ---------------- Час ---------------- */
enum { F_HOUR, F_MIN, F_DAY, F_MONTH, F_YEAR, F_COUNT };
static lv_obj_t *tm_val[F_COUNT], *tm_note;
static struct tm T;   /* being edited */

static int days_in(int mon, int year)
{
    static const uint8_t D[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return D[mon] + (mon == 1 && leap ? 1 : 0);
}

static int wrap(int v, int lo, int hi)
{
    return v < lo ? hi : (v > hi ? lo : v);
}

static void tm_show(void)
{
    const int v[F_COUNT] = {T.tm_hour, T.tm_min, T.tm_mday, T.tm_mon + 1, T.tm_year + 1900};
    char b[8];
    for (int f = 0; f < F_COUNT; f++) {
        snprintf(b, sizeof b, f == F_YEAR ? "%d" : "%02d", v[f]);
        lv_label_set_text(tm_val[f], b);
    }
}

static void tm_load(void)
{
    const bool known = rtc_now(&T);
    if (!known) build_time(&T);
    lv_label_set_text(tm_note, known ? "Годинник на платі тримає час і без живлення, поки стоїть батарейка."
                                     : "Час невідомий: живлення зникало. Виставте час і збережіть.");
    lv_obj_set_style_text_color(tm_note, lv_color_hex(known ? C_MUTED : C_AMBER), 0);
    tm_show();
}

/* user data: field * 2 + 1 to step up, field * 2 to step down */
static void tm_step_cb(lv_event_t *e)
{
    const int code = (int)(intptr_t)lv_event_get_user_data(e);
    const int d = (code & 1) ? 1 : -1;
    switch (code >> 1) {
    case F_HOUR: T.tm_hour = wrap(T.tm_hour + d, 0, 23); break;
    case F_MIN: T.tm_min = wrap(T.tm_min + d, 0, 59); break;
    case F_DAY: T.tm_mday = wrap(T.tm_mday + d, 1, days_in(T.tm_mon, T.tm_year + 1900)); break;
    case F_MONTH: T.tm_mon = wrap(T.tm_mon + d, 0, 11); break;
    default: T.tm_year = T.tm_year + d < 124 ? 124 : (T.tm_year + d > 199 ? 199 : T.tm_year + d); break;
    }
    const int last = days_in(T.tm_mon, T.tm_year + 1900);
    if (T.tm_mday > last) T.tm_mday = last;
    tm_show();
}

static void tm_button(lv_obj_t *p, const char *txt, int code, int x, int y, int w, int h)
{
    /* a short tap steps once, holding keeps stepping (a release after a hold is no extra step) */
    lv_obj_t *b = button(p, &font_s32, txt, x, y, w, h, NULL, NULL);
    lv_obj_add_event_cb(b, tm_step_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)code);
    lv_obj_add_event_cb(b, tm_step_cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)code);
}

static void tm_save_cb(lv_event_t *e)
{
    (void)e;
    T.tm_sec = 0;
    toast(rtc_set(&T) ? "Час збережено" : "Годинник на платі не відповідає: час іде лише до вимкнення");
    tm_load();
    live_s = UINT32_MAX;
}

static void time_create(lv_obj_t *p)
{
    tm_note = label_at(p, &font_r16, C_MUTED, 0, 0, "");
    for (int f = F_HOUR; f <= F_MIN; f++) {   /* hours : minutes, + above and − below */
        const int cx = MW / 2 + (f == F_HOUR ? -90 : 90);
        tm_button(p, "+", f * 2 + 1, cx - 50, 36, 100, 58);
        tm_val[f] = label_at(p, &font_s50, C_TEXT, cx - 70, 106, "");
        lv_obj_set_width(tm_val[f], 140);
        lv_obj_set_style_text_align(tm_val[f], LV_TEXT_ALIGN_CENTER, 0);
        tm_button(p, "−", f * 2, cx - 50, 182, 100, 58);
    }
    lv_obj_t *colon = label_at(p, &font_s50, C_TEXT, MW / 2 - 20, 101, ":");
    lv_obj_set_width(colon, 40);
    lv_obj_set_style_text_align(colon, LV_TEXT_ALIGN_CENTER, 0);

    static const char *const NAMES[3] = {"День", "Місяць", "Рік"};
    const int w = (MW - 2 * 12) / 3;
    for (int i = 0; i < 3; i++) {
        const int f = F_DAY + i;
        lv_obj_t *c = rbox(p, i * (w + 12), 262, w, 108, 18, C_DIAL);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        label_at(c, &font_r16, C_MUTED, 16, 10, NAMES[i]);
        tm_button(c, "−", f * 2, 12, 38, 56, 56);
        tm_val[f] = label_at(c, &font_r25, C_TEXT, 0, 52, "");
        lv_obj_set_width(tm_val[f], w);
        lv_obj_set_style_text_align(tm_val[f], LV_TEXT_ALIGN_CENTER, 0);
        tm_button(c, "+", f * 2 + 1, w - 12 - 56, 38, 56, 56);
    }
    button(p, &font_r22, "Зберегти", 0, 386, 200, 56, tm_save_cb, NULL);
}

/* ---------------- Екран: theme, brightness, PIN ---------------- */
static lv_obj_t *theme_note, *bright_slider, *bright_val;

static void screen_sync(void)
{
    char b[12];
    lv_label_set_text(theme_note, THEME_NAMES[S.theme]);
    lv_slider_set_value(bright_slider, S.brightness / 5, LV_ANIM_OFF);
    snprintf(b, sizeof b, "%d%%", S.brightness);
    lv_label_set_text(bright_val, b);
}

static void bright_cb(lv_event_t *e)
{
    S.brightness = lv_slider_get_value(lv_event_get_target_obj(e)) * 5;
    /* the backlight follows the finger; the veil covers the whole screen and redraws every pixel when it
     * changes, so that one only once the finger lifts */
    if (backlight_ok() || lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) ui_set_brightness(S.brightness);
    screen_sync();
}

static void theme_open_cb(lv_event_t *e)
{
    (void)e;
    state_save_settings();
    themes_open();
}

static void pin_change_cb(lv_event_t *e)
{
    (void)e;
    toast("Зміна PIN: введіть новий двічі (у демо не реалізовано)");
}

static void screen_create(lv_obj_t *p)
{
    lv_obj_t *c = card(p, 0, 100, "Тема приладів", "", &theme_note);
    button(c, &font_r20, "Змінити", MW - 20 - 150, 22, 150, 56, theme_open_cb, NULL);
    c = card(p, 112, 100, "Яскравість", backlight_ok() ? "підсвітка екрана" : "затемненням зображення", NULL);
    bright_slider = slider(c, 300, 44, MW - 300 - 20 - 90 - 10, 6, 20, bright_cb, NULL);
    lv_obj_add_event_cb(bright_slider, bright_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(bright_slider, bright_cb, LV_EVENT_PRESS_LOST, NULL);
    bright_val = label_r(c, &font_r25, C_TEXT, MW - 20 - 90, 35, 90);
    c = card(p, 224, 100, "PIN-код", "вхід у налаштування", NULL);
    button(c, &font_r20, "Змінити", MW - 20 - 150, 22, 150, 56, pin_change_cb, NULL);
}

/* ---------------- the frame: nav, header, panes ---------------- */
static void show_sec(set_sec_t s)
{
    cur = s;
    for (int i = 0; i < SEC_COUNT; i++) {
        const bool on = i == (int)s;
        lv_obj_set_style_bg_opa(nav_item[i], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(nav_item[i], lv_color_hex(on ? C_TEXT : C_MUTED), 0);
        ui_show(nav_bar[i], on);
        ui_show(pane[i], on);
    }
    lv_label_set_text(head, SEC_NAME[s]);
    if (s == SEC_TIME) tm_load();
    live_s = UINT32_MAX;
    settings_tick();
}

static void nav_cb(lv_event_t *e)
{
    show_sec((set_sec_t)(intptr_t)lv_event_get_user_data(e));
}

static void close_cb(lv_event_t *e)
{
    (void)e;
    state_save_settings();
    N.modal = MODAL_NONE;
    ui_apply_layers();
}

void settings_create(lv_obj_t *p)
{
    N.l_settings = ui_layer(p, true);
    lv_obj_t *L = N.l_settings;

    lv_obj_t *nav = rbox(L, 0, 0, NAV_W, 600, 0, C_DIAL);
    lv_obj_set_style_border_side(nav, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_border_width(nav, 1, 0);
    lv_obj_set_style_border_color(nav, lv_color_hex(C_LINE), 0);
    label_at(nav, &font_s28, C_TEXT, 30, 28, "Налаштування");
    for (int i = 0; i < SEC_COUNT; i++) {
        lv_obj_t *it = lv_button_create(nav);
        lv_obj_remove_style_all(it);
        lv_obj_set_pos(it, 15, 90 + 64 * i);
        lv_obj_set_size(it, NAV_W - 30, 60);
        lv_obj_set_style_radius(it, 15, 0);
        lv_obj_set_style_bg_color(it, lv_color_hex(C_TRACK), 0);
        lv_obj_add_event_cb(it, nav_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        nav_bar[i] = rbox(it, 0, 15, 5, 30, 3, C_RED);
        lv_obj_t *ic = label_at(it, &font_i24, C_MUTED, 18, 17, SEC_ICON[i]);
        lv_obj_remove_local_style_prop(ic, LV_STYLE_TEXT_COLOR, 0);   /* icon and name follow the item */
        lv_obj_t *nm = label_at(it, &font_r22, C_MUTED, 58, 16, SEC_NAME[i]);
        lv_obj_remove_local_style_prop(nm, LV_STYLE_TEXT_COLOR, 0);
        nav_item[i] = it;
    }
    nav_dot = rbox(nav_item[SEC_STATUS], NAV_W - 30 - 32, 24, 12, 12, LV_RADIUS_CIRCLE, C_AMBER);

    head = label_at(L, &font_s32, C_TEXT, MX, 32, "");
    button(L, &font_r22, "Закрити", 1024 - 30 - 150, 24, 150, 56, close_cb, NULL);

    for (int i = 0; i < SEC_COUNT; i++) {
        pane[i] = lv_obj_create(L);
        lv_obj_remove_style_all(pane[i]);
        lv_obj_set_pos(pane[i], MX, PANE_Y);
        lv_obj_set_size(pane[i], MW, 600 - PANE_Y);
        lv_obj_remove_flag(pane[i], LV_OBJ_FLAG_SCROLLABLE);
    }
    status_create(pane[SEC_STATUS]);
    speed_create(pane[SEC_SPEED]);
    calib_create(pane[SEC_CALIB]);
    time_create(pane[SEC_TIME]);
    screen_create(pane[SEC_SCREEN]);
}

void settings_open(set_sec_t sec)
{
    speed_sync();
    calib_sync();
    screen_sync();
    N.modal = MODAL_SETTINGS;
    show_sec(sec);
    ui_apply_layers();
}

/* the status follows the car once a second while the settings are open */
void settings_tick(void)
{
    if (N.modal != MODAL_SETTINGS) return;
    const uint32_t s = lv_tick_get() / 1000;
    if (s == live_s) return;
    live_s = s;
    ui_show(nav_dot, status_refresh());
}

/* ---------------- demo scene picker ---------------- */
static void scene_cb(lv_event_t *e)
{
    ui_scene((scene_t)(intptr_t)lv_event_get_user_data(e));
}

static modal_t demo_from = MODAL_NONE;

void demo_open(void)
{
    if (N.modal == MODAL_DEMO) return;
    if (N.modal == MODAL_SETTINGS) state_save_settings();
    demo_from = N.modal;
    N.modal = MODAL_DEMO;
    ui_apply_layers();
}

static void back_cb(lv_event_t *e)
{
    (void)e;
    if (demo_from == MODAL_SETTINGS) {
        settings_open(cur);
        return;
    }
    N.modal = demo_from == MODAL_PIN ? MODAL_PIN : MODAL_NONE;
    ui_apply_layers();
}

void demo_create(lv_obj_t *p)
{
    N.l_demo = ui_layer(p, true);
    lv_obj_t *L = N.l_demo;
    lv_obj_t *t = label(L, &font_s32, C_TEXT, "Демо-сцени");
    lv_obj_set_pos(t, 35, 30);
    lv_obj_t *back = ui_button(L, &font_r22, "Назад", back_cb, NULL);
    lv_obj_set_size(back, 150, 56);
    lv_obj_set_pos(back, 1024 - 35 - 150, 24);
    lv_obj_t *hint = label(L, &font_r16, C_MUTED, "Дані імітуються. На машині їх даватиме CAN-шина.");
    lv_obj_set_pos(hint, 35, 100);

    const int cols = 4, w = (1024 - 70 - 3 * 16) / 4, h = 68;
    for (int i = 0; i < SCENE_COUNT; i++) {
        lv_obj_t *b = ui_button(L, &font_r22, UI_SCENES[i], scene_cb, (void *)(intptr_t)i);
        lv_obj_set_size(b, w, h);
        lv_obj_set_pos(b, 35 + (i % cols) * (w + 16), 140 + (i / cols) * (h + 12));
    }
}

/* ---------------- theme picker (Settings -> Тема) ---------------- */
static lv_obj_t *th_card[THEME_COUNT];

static void themes_refresh(void)
{
    for (int t = 0; t < THEME_COUNT; t++) {
        lv_obj_set_style_border_color(th_card[t], lv_color_hex(S.theme == t ? C_RED : C_LINE), 0);
        lv_obj_set_style_border_width(th_card[t], S.theme == t ? 3 : 2, 0);
    }
}

static void theme_pick_cb(lv_event_t *e)
{
    ui_set_theme((int)(intptr_t)lv_event_get_user_data(e), true);
    themes_refresh();
}

static void themes_back_cb(lv_event_t *e)
{
    (void)e;
    settings_open(SEC_SCREEN);
}

void themes_create(lv_obj_t *p)
{
    static const char *const hint[THEME_COUNT] = {
        "Три циферблати, як у Porsche", "Великий персонаж і дорога", "Фото авто й велика швидкість"};
    N.l_themes = ui_layer(p, true);
    lv_obj_t *L = N.l_themes;
    lv_obj_t *t = label(L, &font_s32, C_TEXT, "Тема приладів");
    lv_obj_set_pos(t, 35, 30);
    lv_obj_t *back = ui_button(L, &font_r22, "Назад", themes_back_cb, NULL);
    lv_obj_set_size(back, 150, 56);
    lv_obj_set_pos(back, 1024 - 35 - 150, 24);
    lv_obj_t *sub = label(L, &font_r16, C_MUTED, "Вигляд головного екрана. Теми перемикає й свайп угору чи вниз на сторінці Їзда.");
    lv_obj_set_pos(sub, 35, 100);

    const int gap = 16, w = (1024 - 70 - 2 * gap) / 3, h = 170;   /* three columns, one row */
    for (int i = 0; i < THEME_COUNT; i++) {
        lv_obj_t *c = ui_button(L, &font_s28, THEME_NAMES[i], theme_pick_cb, (void *)(intptr_t)i);
        th_card[i] = c;
        lv_obj_set_size(c, w, h);
        lv_obj_set_pos(c, 35 + (i % 3) * (w + gap), 170 + (i / 3) * (h + gap));
        lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *name = lv_obj_get_child(c, 0);
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 6, 10);
        lv_obj_t *d = label(c, &font_r18, C_MUTED, hint[i]);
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
