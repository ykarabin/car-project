/* Радіо: the comfort module's FM radio. Now playing, previous / favourite / next, volume, and the
 * station list (All / Favourites / Scan). */
#include <stdio.h>
#include <string.h>

#include "comfort_master.h"
#include "esp_timer.h"
#include "ui_priv.h"

#define ROWS 5
#define BARS 5
#define VSEGS ((int)COMFORT_VOLUME_MAX)
#define VOL_PENDING_US 600000
#define I_PREV "\xEF\x81\x88"
#define I_NEXT "\xEF\x81\x91"
#define I_HEART "\xEF\x80\x84"
#define I_VOL "\xEF\x80\xA8"
#define I_MUTE "\xEF\x9A\xA9"
#define I_UP "\xEF\x81\xB7"
#define I_DOWN "\xEF\x81\xB8"

static comfort_view_t radio_view;
static uint32_t radio_change = UINT32_MAX;
static bool tab_fav;
static int page;
static int vol_pending = -1;
static int64_t vol_pending_until;

static lv_obj_t *nm;
static lv_obj_t *sub;
static lv_obj_t *freq;
static lv_obj_t *mhz;
static lv_obj_t *tag_st;
static lv_obj_t *tag_rds;
static lv_obj_t *bars[BARS];
static lv_obj_t *rt;
static lv_obj_t *b_prev;
static lv_obj_t *b_fav;
static lv_obj_t *b_next;
static lv_obj_t *b_mute;
static lv_obj_t *b_vm;
static lv_obj_t *b_vp;
static lv_obj_t *vseg[VSEGS];
static lv_obj_t *t_all;
static lv_obj_t *t_fav;
static lv_obj_t *t_scan;
static lv_obj_t *prog_fill;
static lv_obj_t *row[ROWS];
static lv_obj_t *row_nm[ROWS];
static lv_obj_t *row_sub[ROWS];
static lv_obj_t *row_fq[ROWS];
static lv_obj_t *row_heart[ROWS];
static lv_obj_t *empty;
static lv_obj_t *foot;
static lv_obj_t *pages;
static lv_obj_t *b_up;
static lv_obj_t *b_dn;
static uint16_t row_freq[ROWS];

static bool has_flag(uint8_t flags, uint8_t flag)
{
    return (flags & flag) != 0U;
}

/* 10 kHz units as MHz with a decimal comma: 10160 -> "101,6" */
static void fmt_freq(char *b, size_t n, uint16_t f)
{
    const unsigned int u = f;
    (void)snprintf(b, n, "%u,%u", u / 100U, (u / 10U) % 10U);
}

/* the RDS name without its padding, or the frequency when there is none */
static void station_name(char *b, size_t n, const char *ps, uint16_t f)
{
    size_t len = strlen(ps);
    while ((len > 0U) && (ps[len - 1U] == ' ')) {
        len--;
    }
    size_t start = 0U;
    while ((start < len) && (ps[start] == ' ')) {
        start++;
    }
    if (len > start) {
        const size_t shown = len - start;
        (void)snprintf(b, n, "%.*s", (int)shown, &ps[start]);
    } else {
        char fq[12];
        fmt_freq(fq, sizeof fq, f);
        (void)snprintf(b, n, "FM %s", fq);
    }
}

static int volume_shown(void)
{
    if ((vol_pending >= 0) && (esp_timer_get_time() < vol_pending_until)) {
        return vol_pending;
    }
    vol_pending = -1;
    return (int)radio_view.st.volume;
}

static void set_volume(int volume)
{
    int v = volume;
    if (v < 0) {
        v = 0;
    }
    if (v > VSEGS) {
        v = VSEGS;
    }
    vol_pending = v;
    vol_pending_until = esp_timer_get_time() + VOL_PENDING_US;
    comfort_master_cmd(COMFORT_CMD_VOLUME, (int16_t)v);
    radio_change = UINT32_MAX;
}

/* the stations of the open tab */
static int list_items(const comfort_station_t **out, int max)
{
    int n = 0;
    for (int i = 0; (i < radio_view.count) && (n < max); i++) {
        if (!tab_fav || has_flag(radio_view.list[i].flags, COMFORT_STATION_FAV)) {
            out[n] = &radio_view.list[i];
            n++;
        }
    }
    return n;
}

/* a tap steps through the list, a hold seeks */
static void radio_step_cb(lv_event_t *e)
{
    const int dir = ui_tag_of(e);
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_SHORT_CLICKED) {
        comfort_master_cmd(COMFORT_CMD_STATION, (int16_t)dir);
    } else if (code == LV_EVENT_LONG_PRESSED) {
        comfort_master_cmd(COMFORT_CMD_SEEK, (int16_t)dir);
    } else {
        /* other touch events */
    }
}

static void fav_cb(lv_event_t *e)
{
    (void)e;
    comfort_master_cmd(COMFORT_CMD_FAV, (int16_t)radio_view.st.freq);
}

static void mute_cb(lv_event_t *e)
{
    (void)e;
    comfort_master_cmd(COMFORT_CMD_MUTE, 2);
}

static void vol_cb(lv_event_t *e)
{
    set_volume(volume_shown() + ui_tag_of(e));
}

static void vseg_cb(lv_event_t *e)
{
    set_volume(ui_tag_of(e));
}

static void tab_cb(lv_event_t *e)
{
    tab_fav = ui_tag_of(e) != 0;
    page = 0;
    radio_change = UINT32_MAX;
}

static void scan_cb(lv_event_t *e)
{
    (void)e;
    const bool scanning = has_flag(radio_view.st.flags, COMFORT_ST_SCANNING);
    comfort_master_cmd(COMFORT_CMD_SCAN, scanning ? 0 : 1);
    if (!scanning) {
        tab_fav = false;
        page = 0;
    }
}

static void row_cb(lv_event_t *e)
{
    const int j = ui_tag_of(e);
    if (row_freq[j] != 0U) {
        comfort_master_cmd(COMFORT_CMD_TUNE, (int16_t)row_freq[j]);
    }
}

static void row_fav_cb(lv_event_t *e)
{
    const int j = ui_tag_of(e);
    if (row_freq[j] != 0U) {
        comfort_master_cmd(COMFORT_CMD_FAV, (int16_t)row_freq[j]);
    }
}

static void page_cb(lv_event_t *e)
{
    page += ui_tag_of(e);
    radio_change = UINT32_MAX;
}

static void now_playing_create(lv_obj_t *p)
{
    static const char *const TAGS[2] = {"STEREO", "RDS"};
    (void)ui_box(p, 24, 80, 352, 232, 16, C_DIAL);
    nm = ui_text(p, &font_s32, C_TEXT, ALIGN_L, 44, 122, "");
    lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(nm, PS(312));
    sub = ui_text(p, &font_r18, C_MUTED, ALIGN_L, 44, 148, "");
    freq = ui_text(p, &font_s70, C_TEXT, ALIGN_L, 44, 216, "");
    mhz = ui_text(p, &font_r20, C_MUTED, ALIGN_L, 214, 216, "МГц");

    lv_obj_t **tag[2] = {&tag_st, &tag_rds};
    for (int i = 0; i < 2; i++) {
        lv_obj_t *t = ui_box(p, 44 + (82 * i), 228, (i != 0) ? 46 : 74, 22, 11, C_DIAL);
        lv_obj_set_style_border_width(t, 1, 0U);
        lv_obj_set_style_border_color(t, lv_color_hex(C_LINE2), 0U);
        lv_obj_t *l = lv_label_create(t);
        lv_obj_set_style_text_font(l, &font_r16, 0U);
        lv_obj_set_style_text_color(l, lv_color_hex(C_DIM), 0U);
        lv_label_set_text(l, TAGS[i]);
        lv_obj_center(l);
        *tag[i] = t;
    }
    for (int i = 0; i < BARS; i++) {
        const int h = 6 + ((i * 7) / 2);
        bars[i] = ui_box(p, 300 + (9 * i), 250 - h, 6, h, 2, C_LINE);
    }
    (void)ui_box(p, 44, 262, 312, 1, 0, C_LINE);
    rt = ui_text(p, &font_r18, C_MUTED, ALIGN_L, 44, 292, "");
    lv_label_set_long_mode(rt, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(rt, PS(312));
}

static void controls_create(lv_obj_t *p)
{
    b_prev = ui_button_at(p, 24, 324, 128, 72, &font_i40, I_PREV, NULL, NULL);
    b_fav = ui_button_at(p, 160, 324, 80, 72, &font_i40, I_HEART, fav_cb, NULL);
    b_next = ui_button_at(p, 248, 324, 128, 72, &font_i40, I_NEXT, NULL, NULL);
    (void)lv_obj_add_event_cb(b_prev, radio_step_cb, LV_EVENT_ALL, ui_tag(-1));
    (void)lv_obj_add_event_cb(b_next, radio_step_cb, LV_EVENT_ALL, ui_tag(1));

    b_mute = ui_button_at(p, 24, 416, 52, 52, &font_i24, I_VOL, mute_cb, NULL);
    b_vm = ui_button_at(p, 84, 416, 52, 52, &font_s32, "−", vol_cb, ui_tag(-1));
    b_vp = ui_button_at(p, 324, 416, 52, 52, &font_s32, "+", vol_cb, ui_tag(1));
    for (int i = 0; i < VSEGS; i++) {
        const int h = 14 + ((i * 38) / VSEGS);
        vseg[i] = ui_box(p, 146 + ((i * 117) / 10), 468 - h, 8, h, 3, C_TRACK);
        lv_obj_add_flag(vseg[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(vseg[i], PS(4));
        (void)lv_obj_add_event_cb(vseg[i], vseg_cb, LV_EVENT_CLICKED, ui_tag(i + 1));
    }
}

static void row_create(lv_obj_t *p, int j)
{
    const int y0 = 138 + (j * 56);
    lv_obj_t *r = ui_box(p, 392, y0, 384, 52, 12, C_DIAL);
    lv_obj_set_style_border_width(r, 2, 0U);
    lv_obj_set_style_border_color(r, lv_color_hex(C_DIAL), 0U);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    (void)lv_obj_add_event_cb(r, row_cb, LV_EVENT_CLICKED, ui_tag(j));
    row[j] = r;
    ui_origin(PX(392) + 2, PY(y0) + 2);
    row_nm[j] = ui_text(r, &font_r22, C_TEXT, ALIGN_L, 408, y0 + 24, "");
    lv_label_set_long_mode(row_nm[j], LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(row_nm[j], PS(200));
    row_sub[j] = ui_text(r, &font_r16, C_MUTED, ALIGN_L, 408, y0 + 44, "");
    row_fq[j] = ui_text(r, &font_r22, C_TEXT, ALIGN_R, 718, y0 + 34, "");
    lv_obj_t *h = ui_button(r, &font_i24, I_HEART, row_fav_cb, ui_tag(j));
    lv_obj_set_pos(h, (PX(724) - PX(392)) - 2, 0);
    lv_obj_set_size(h, PS(52) - 2, PS(52) - 4);
    lv_obj_set_style_bg_opa(h, LV_OPA_TRANSP, 0U);
    lv_obj_set_style_border_width(h, 0, 0U);
    row_heart[j] = h;
    ui_origin(0, 0);
}

void radio_create(lv_obj_t *p)
{
    now_playing_create(p);
    controls_create(p);
    t_all = ui_button_at(p, 392, 80, 88, 44, &font_r20, "Усі", tab_cb, ui_tag(0));
    t_fav = ui_button_at(p, 488, 80, 136, 44, &font_r20, "Улюблені", tab_cb, ui_tag(1));
    t_scan = ui_button_at(p, 640, 80, 136, 44, &font_r20, "Скан", scan_cb, NULL);
    (void)ui_box(p, 392, 128, 384, 4, 2, C_TRACK);
    prog_fill = ui_box(p, 392, 128, 0, 4, 2, C_RED);
    for (int j = 0; j < ROWS; j++) {
        row_create(p, j);
    }
    empty = ui_text(p, &font_r18, C_MUTED, ALIGN_C, 584, 240, "");
    lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0U);

    foot = ui_text(p, &font_r16, C_MUTED, ALIGN_L, 392, 454, "");
    pages = ui_text(p, &font_r18, C_TEXT, ALIGN_R, 604, 455, "");
    b_up = ui_button_at(p, 616, 426, 72, 44, &font_i24, I_UP, page_cb, ui_tag(-1));
    b_dn = ui_button_at(p, 704, 426, 72, 44, &font_i24, I_DOWN, page_cb, ui_tag(1));
}

static void tag_set(lv_obj_t *t, bool on)
{
    ui_set_color_cache(t, on ? C_MUTED : C_LINE, 0U, false);
    ui_set_color_cache(lv_obj_get_child(t, 0), on ? C_TEXT : C_DIM, 0U, true);
}

static int signal_level(const comfort_state_t *st, bool ok)
{
    static const uint8_t STEPS[BARS] = {15U, 22U, 30U, 40U, 50U}; /* dBuV for each bar */
    int level = 0;
    if (ok) {
        for (int i = 0; i < BARS; i++) {
            if (st->rssi >= STEPS[i]) {
                level = i + 1;
            }
        }
    }
    return level;
}

static void render_now_playing(const comfort_state_t *st, bool ok, bool scan)
{
    const bool seek = ok && has_flag(st->flags, COMFORT_ST_SEEKING);
    char b[96];
    if (!radio_view.online) {
        ui_text_set(nm, "Радіо недоступне");
        ui_text_set(sub, "немає зв'язку з модулем");
    } else if (!has_flag(st->flags, COMFORT_ST_READY)) {
        ui_text_set(nm, "Радіо недоступне");
        ui_text_set(sub, "тюнер не відповідає");
    } else if (scan) {
        ui_text_set(nm, "Пошук станцій");
        (void)snprintf(b, sizeof b, "знайдено %u", (unsigned int)st->list_count);
        ui_text_set(sub, b);
    } else {
        char n[24];
        station_name(n, sizeof n, seek ? "" : st->ps, st->freq);
        ui_text_set(nm, seek ? "Пошук..." : n);
        (void)snprintf(b, sizeof b, "сигнал %u дБ", (unsigned int)st->rssi);
        ui_text_set(sub, b);
    }
    ui_show(mhz, ok);
    if (ok) {
        fmt_freq(b, sizeof b, st->freq);
        ui_text_set(freq, b);
        lv_point_t sz;
        lv_text_get_size(&sz, b, &font_s70, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        const int32_t x = PX(44) + sz.x + PS(10);
        if (lv_obj_get_x(mhz) != x) {
            lv_obj_set_x(mhz, x);
        }
    } else {
        ui_text_set(freq, "—");
    }
    tag_set(tag_st, ok && !scan && has_flag(st->flags, COMFORT_ST_STEREO));
    tag_set(tag_rds, ok && !scan && has_flag(st->flags, COMFORT_ST_RDS));
    const int level = signal_level(st, ok);
    for (int i = 0; i < BARS; i++) {
        ui_set_bg(bars[i], (i < level) ? C_TEXT : C_LINE);
    }
    const char *radiotext = "";
    if (scan) {
        radiotext = "звук вимкнено на час пошуку";
    } else if (ok) {
        radiotext = st->rt;
    } else {
        /* nothing to show */
    }
    ui_text_set(rt, radiotext);
}

static void render_controls(const comfort_state_t *st, bool ok, bool scan)
{
    ui_enable(b_prev, ok && !scan);
    ui_enable(b_next, ok && !scan);
    ui_enable(b_fav, ok && !scan);
    ui_set_color_cache(lv_obj_get_child(b_fav, 0),
                       has_flag(st->flags, COMFORT_ST_FAV) ? C_RED : C_DIM, 0U, true);
    const bool mute = has_flag(st->flags, COMFORT_ST_MUTE);
    ui_button_on(b_mute, ok && mute);
    ui_text_set(lv_obj_get_child(b_mute, 0), mute ? I_MUTE : I_VOL);
    ui_enable(b_mute, ok);
    ui_enable(b_vm, ok);
    ui_enable(b_vp, ok);
    const int vol = volume_shown();
    for (int i = 0; i < VSEGS; i++) {
        uint32_t c = C_TRACK;
        if (ok && (i < vol)) {
            c = mute ? C_DIM : C_TEXT;
        }
        ui_set_bg(vseg[i], c);
    }

    ui_button_on(t_all, !tab_fav);
    ui_button_on(t_fav, tab_fav);
    ui_button_on(t_scan, scan);
    ui_text_set(lv_obj_get_child(t_scan, 0), scan ? "Стоп" : "Скан");
    ui_enable(t_scan, ok);
    ui_enable(t_fav, !scan);
    int32_t pw = 0;
    if (scan) {
        /* the scan runs over 87,5..108 MHz */
        pw = (PS(384) * ((int32_t)st->freq - 8750)) / (10800 - 8750);
    }
    if (lv_obj_get_width(prog_fill) != pw) {
        lv_obj_set_width(prog_fill, pw);
    }
    ui_show(prog_fill, pw > 0);
}

static void render_row(int j, const comfort_station_t *x, const comfort_state_t *st, bool live)
{
    char b[24];
    station_name(b, sizeof b, x->ps, x->freq);
    ui_text_set(row_nm[j], b);
    (void)snprintf(b, sizeof b, "сигнал %u дБ", (unsigned int)x->rssi);
    ui_text_set(row_sub[j], b);
    fmt_freq(b, sizeof b, x->freq);
    ui_text_set(row_fq[j], b);
    ui_set_color_cache(lv_obj_get_child(row_heart[j], 0),
                       has_flag(x->flags, COMFORT_STATION_FAV) ? C_RED : C_DIM, 0U, true);
    ui_set_color_cache(row[j], (live && (x->freq == st->freq)) ? C_RED : C_DIAL, 0U, false);
    ui_enable(row[j], live);
    ui_enable(row_heart[j], live);
}

static void render_list(const comfort_state_t *st, bool ok, bool scan)
{
    const comfort_station_t *items[COMFORT_LIST_MAX] = {NULL};
    const int total = list_items(items, COMFORT_LIST_MAX);
    const int npages = (total > 0) ? (((total + ROWS) - 1) / ROWS) : 1;
    if (scan) {
        page = npages - 1;
    }
    if (page >= npages) {
        page = npages - 1;
    }
    if (page < 0) {
        page = 0;
    }
    for (int j = 0; j < ROWS; j++) {
        const int k = (page * ROWS) + j;
        const bool has = k < total;
        ui_show(row[j], has);
        row_freq[j] = 0U;
        if (has) {
            row_freq[j] = items[k]->freq;
            render_row(j, items[k], st, ok && !scan);
        }
    }
    ui_show(empty, total == 0);
    if (total == 0) {
        const char *t = "Станцій ще нема.\nНатисніть \"Скан\".";
        if (scan) {
            t = "Шукаю станції...";
        } else if (tab_fav) {
            t = "Улюблених ще нема.\nТоркніться серця біля станції.";
        } else {
            /* the empty list */
        }
        ui_text_set(empty, t);
    }
    int favs = 0;
    for (int i = 0; i < radio_view.count; i++) {
        if (has_flag(radio_view.list[i].flags, COMFORT_STATION_FAV)) {
            favs++;
        }
    }
    char b[64];
    const unsigned int count = ok ? (unsigned int)st->list_count : 0U;
    (void)snprintf(b, sizeof b, "станцій %u, улюблених %d", count, favs);
    ui_text_set(foot, b);
    (void)snprintf(b, sizeof b, "%d / %d", page + 1, npages);
    ui_text_set(pages, b);
    ui_enable(b_up, (npages > 1) && !scan && (page > 0));
    ui_enable(b_dn, (npages > 1) && !scan && (page < (npages - 1)));
}

static void radio_render(void)
{
    const comfort_state_t *st = &radio_view.st;
    const bool ok = radio_view.online && has_flag(st->flags, COMFORT_ST_READY);
    const bool scan = ok && has_flag(st->flags, COMFORT_ST_SCANNING);
    render_now_playing(st, ok, scan);
    render_controls(st, ok, scan);
    render_list(st, ok, scan);
}

void radio_update(void)
{
    if ((vol_pending >= 0) && (esp_timer_get_time() >= vol_pending_until)) {
        radio_change = UINT32_MAX;
    }
    const uint32_t c = comfort_master_change();
    if (c == radio_change) {
        return;
    }
    radio_change = c;
    comfort_master_get(&radio_view);
    radio_render();
}
