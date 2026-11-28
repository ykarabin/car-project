#include <stdio.h>
#include <string.h>

#include "esp_timer.h"
#include "comfort_master.h"
#include "ui_priv.h"

#define ROWS 5
#define VSEGS COMFORT_VOLUME_MAX
#define I_PREV "\xEF\x81\x88"
#define I_NEXT "\xEF\x81\x91"
#define I_HEART "\xEF\x80\x84"
#define I_VOL "\xEF\x80\xA8"
#define I_MUTE "\xEF\x9A\xA9"
#define I_UP "\xEF\x81\xB7"
#define I_DOWN "\xEF\x81\xB8"

static comfort_view_t V;
static uint32_t v_change = UINT32_MAX;
static bool tab_fav;
static int page;
static int vol_pending = -1;
static int64_t vol_pending_until;

static lv_obj_t *nm, *sub, *freq, *mhz, *tag_st, *tag_rds, *bars[5], *rt;
static lv_obj_t *b_prev, *b_fav, *b_next, *b_mute, *b_vm, *b_vp, *vseg[VSEGS];
static lv_obj_t *t_all, *t_fav, *t_scan, *prog, *prog_fill;
static lv_obj_t *row[ROWS], *row_nm[ROWS], *row_sub[ROWS], *row_fq[ROWS], *row_heart[ROWS];
static lv_obj_t *empty, *foot, *pages, *b_up, *b_dn;
static uint16_t row_freq[ROWS];

static lv_obj_t *btn(lv_obj_t *p, int x, int y, int w, int h, const lv_font_t *f, const char *txt, lv_event_cb_t cb,
                     void *user)
{
    lv_obj_t *b = ui_button(p, f, txt, cb, user);
    lv_obj_set_pos(b, PX(x), PY(y));
    lv_obj_set_size(b, PS(w), PS(h));
    return b;
}

static void set_on(lv_obj_t *b, bool on)
{
    const lv_color_t c = lv_color_hex(on ? C_RED : C_DIAL);
    if (!lv_color_eq(lv_obj_get_style_bg_color(b, 0), c)) {
        lv_obj_set_style_bg_color(b, c, 0);
        lv_obj_set_style_border_color(b, lv_color_hex(on ? C_RED : C_LINE), 0);
    }
}

static void set_enabled(lv_obj_t *o, bool on)
{
    if (lv_obj_has_state(o, LV_STATE_DISABLED) == on) lv_obj_set_state(o, LV_STATE_DISABLED, !on);
}

static void show(lv_obj_t *o, bool on)
{
    if (on == lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) lv_obj_set_flag(o, LV_OBJ_FLAG_HIDDEN, !on);
}

static void fmt_freq(char *b, size_t n, uint16_t f) { snprintf(b, n, "%u,%u", f / 100, f / 10 % 10); }

static void station_name(char *b, size_t n, const char *ps, uint16_t f)
{
    int len = (int)strlen(ps);
    while (len > 0 && ps[len - 1] == ' ') len--;
    int start = 0;
    while (start < len && ps[start] == ' ') start++;
    if (len > start) snprintf(b, n, "%.*s", len - start, ps + start);
    else {
        char fq[12];
        fmt_freq(fq, sizeof fq, f);
        snprintf(b, n, "FM %s", fq);
    }
}

static int volume_shown(void)
{
    if (vol_pending >= 0 && esp_timer_get_time() < vol_pending_until) return vol_pending;
    vol_pending = -1;
    return V.st.volume;
}

static void set_volume(int v)
{
    if (v < 0) v = 0;
    if (v > (int)COMFORT_VOLUME_MAX) v = COMFORT_VOLUME_MAX;
    vol_pending = v;
    vol_pending_until = esp_timer_get_time() + 600000;
    comfort_master_cmd(COMFORT_CMD_VOLUME, (int16_t)v);
    v_change = UINT32_MAX;
}

static int list_items(const comfort_station_t **out, int max)
{
    int n = 0;
    for (int i = 0; i < V.count && n < max; i++)
        if (!tab_fav || (V.list[i].flags & COMFORT_STATION_FAV)) out[n++] = &V.list[i];
    return n;
}

static void step_cb(lv_event_t *e)
{
    const int dir = (int)(intptr_t)lv_event_get_user_data(e);
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_SHORT_CLICKED) comfort_master_cmd(COMFORT_CMD_STATION, (int16_t)dir);
    else if (code == LV_EVENT_LONG_PRESSED) comfort_master_cmd(COMFORT_CMD_SEEK, (int16_t)dir);
}

static void fav_cb(lv_event_t *e) { (void)e; comfort_master_cmd(COMFORT_CMD_FAV, (int16_t)V.st.freq); }
static void mute_cb(lv_event_t *e) { (void)e; comfort_master_cmd(COMFORT_CMD_MUTE, 2); }
static void vol_cb(lv_event_t *e) { set_volume(volume_shown() + (int)(intptr_t)lv_event_get_user_data(e)); }
static void vseg_cb(lv_event_t *e) { set_volume((int)(intptr_t)lv_event_get_user_data(e)); }

static void tab_cb(lv_event_t *e)
{
    tab_fav = (int)(intptr_t)lv_event_get_user_data(e);
    page = 0;
    v_change = UINT32_MAX;
}

static void scan_cb(lv_event_t *e)
{
    (void)e;
    const bool scanning = V.st.flags & COMFORT_ST_SCANNING;
    comfort_master_cmd(COMFORT_CMD_SCAN, scanning ? 0 : 1);
    if (!scanning) {
        tab_fav = false;
        page = 0;
    }
}

static void row_cb(lv_event_t *e)
{
    const int j = (int)(intptr_t)lv_event_get_user_data(e);
    if (row_freq[j]) comfort_master_cmd(COMFORT_CMD_TUNE, (int16_t)row_freq[j]);
}

static void row_fav_cb(lv_event_t *e)
{
    const int j = (int)(intptr_t)lv_event_get_user_data(e);
    if (row_freq[j]) comfort_master_cmd(COMFORT_CMD_FAV, (int16_t)row_freq[j]);
}

static void page_cb(lv_event_t *e)
{
    page += (int)(intptr_t)lv_event_get_user_data(e);
    v_change = UINT32_MAX;
}

void radio_create(lv_obj_t *p)
{
    ui_box(p, 24, 80, 352, 232, 16, C_DIAL);
    nm = ui_text(p, &font_s32, C_TEXT, ALIGN_L, 44, 122, "");
    lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(nm, PS(312));
    sub = ui_text(p, &font_r18, C_MUTED, ALIGN_L, 44, 148, "");
    freq = ui_text(p, &font_s70, C_TEXT, ALIGN_L, 44, 216, "");
    mhz = ui_text(p, &font_r20, C_MUTED, ALIGN_L, 214, 216, "МГц");

    static const char *const tags[2] = {"STEREO", "RDS"};
    lv_obj_t **tag[2] = {&tag_st, &tag_rds};
    for (int i = 0; i < 2; i++) {
        lv_obj_t *t = ui_box(p, 44 + 82 * i, 228, i ? 46 : 74, 22, 11, C_DIAL);
        lv_obj_set_style_border_width(t, 1, 0);
        lv_obj_set_style_border_color(t, lv_color_hex(C_LINE2), 0);
        lv_obj_t *l = lv_label_create(t);
        lv_obj_set_style_text_font(l, &font_r16, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(C_DIM), 0);
        lv_label_set_text(l, tags[i]);
        lv_obj_center(l);
        *tag[i] = t;
    }
    for (int i = 0; i < 5; i++) {
        const int h = 6 + i * 7 / 2;
        bars[i] = ui_box(p, 300 + 9 * i, 250 - h, 6, h, 2, C_LINE);
    }
    ui_box(p, 44, 262, 312, 1, 0, C_LINE);
    rt = ui_text(p, &font_r18, C_MUTED, ALIGN_L, 44, 292, "");
    lv_label_set_long_mode(rt, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(rt, PS(312));

    b_prev = btn(p, 24, 324, 128, 72, &font_i40, I_PREV, NULL, NULL);
    b_fav = btn(p, 160, 324, 80, 72, &font_i40, I_HEART, fav_cb, NULL);
    b_next = btn(p, 248, 324, 128, 72, &font_i40, I_NEXT, NULL, NULL);
    lv_obj_add_event_cb(b_prev, step_cb, LV_EVENT_ALL, (void *)(intptr_t)-1);
    lv_obj_add_event_cb(b_next, step_cb, LV_EVENT_ALL, (void *)(intptr_t)1);

    b_mute = btn(p, 24, 416, 52, 52, &font_i24, I_VOL, mute_cb, NULL);
    b_vm = btn(p, 84, 416, 52, 52, &font_s32, "−", vol_cb, (void *)(intptr_t)-1);
    b_vp = btn(p, 324, 416, 52, 52, &font_s32, "+", vol_cb, (void *)(intptr_t)1);
    for (int i = 0; i < VSEGS; i++) {
        const int h = 14 + i * 38 / VSEGS;
        vseg[i] = ui_box(p, 146 + i * 117 / 10, 468 - h, 8, h, 3, C_TRACK);
        lv_obj_add_flag(vseg[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(vseg[i], PS(4));
        lv_obj_add_event_cb(vseg[i], vseg_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(i + 1));
    }

    t_all = btn(p, 392, 80, 88, 44, &font_r20, "Усі", tab_cb, (void *)(intptr_t)0);
    t_fav = btn(p, 488, 80, 136, 44, &font_r20, "Улюблені", tab_cb, (void *)(intptr_t)1);
    t_scan = btn(p, 640, 80, 136, 44, &font_r20, "Скан", scan_cb, NULL);
    prog = ui_box(p, 392, 128, 384, 4, 2, C_TRACK);
    prog_fill = ui_box(p, 392, 128, 0, 4, 2, C_RED);

    for (int j = 0; j < ROWS; j++) {
        const int y0 = 138 + j * 56;
        lv_obj_t *r = ui_box(p, 392, y0, 384, 52, 12, C_DIAL);
        lv_obj_set_style_border_width(r, 2, 0);
        lv_obj_set_style_border_color(r, lv_color_hex(C_DIAL), 0);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, row_cb, LV_EVENT_CLICKED, (void *)(intptr_t)j);
        row[j] = r;
        ui_origin(PX(392) + 2, PY(y0) + 2);
        row_nm[j] = ui_text(r, &font_r22, C_TEXT, ALIGN_L, 408, y0 + 24, "");
        lv_label_set_long_mode(row_nm[j], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(row_nm[j], PS(200));
        row_sub[j] = ui_text(r, &font_r16, C_MUTED, ALIGN_L, 408, y0 + 44, "");
        row_fq[j] = ui_text(r, &font_r22, C_TEXT, ALIGN_R, 718, y0 + 34, "");
        lv_obj_t *h = ui_button(r, &font_i24, I_HEART, row_fav_cb, (void *)(intptr_t)j);
        lv_obj_set_pos(h, PX(724) - PX(392) - 2, 0);
        lv_obj_set_size(h, PS(52) - 2, PS(52) - 4);
        lv_obj_set_style_bg_opa(h, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(h, 0, 0);
        row_heart[j] = h;
        ui_origin(0, 0);
    }
    empty = ui_text(p, &font_r18, C_MUTED, ALIGN_C, 584, 240, "");
    lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);

    foot = ui_text(p, &font_r16, C_MUTED, ALIGN_L, 392, 454, "");
    pages = ui_text(p, &font_r18, C_TEXT, ALIGN_R, 604, 455, "");
    b_up = btn(p, 616, 426, 72, 44, &font_i24, I_UP, page_cb, (void *)(intptr_t)-1);
    b_dn = btn(p, 704, 426, 72, 44, &font_i24, I_DOWN, page_cb, (void *)(intptr_t)1);
}

static void tag_set(lv_obj_t *t, bool on)
{
    ui_set_color_cache(t, on ? C_MUTED : C_LINE, 0, false);
    ui_set_color_cache(lv_obj_get_child(t, 0), on ? C_TEXT : C_DIM, 0, true);
}

static void render(void)
{
    const comfort_state_t *st = &V.st;
    const bool ok = V.online && (st->flags & COMFORT_ST_READY);
    const bool scan = ok && (st->flags & COMFORT_ST_SCANNING);
    const bool seek = ok && (st->flags & COMFORT_ST_SEEKING);
    char b[96], n[24];

    if (!V.online) {
        ui_text_set(nm, "Радіо недоступне");
        ui_text_set(sub, "немає зв'язку з модулем");
    } else if (!(st->flags & COMFORT_ST_READY)) {
        ui_text_set(nm, "Радіо недоступне");
        ui_text_set(sub, "тюнер не відповідає");
    } else if (scan) {
        ui_text_set(nm, "Пошук станцій");
        snprintf(b, sizeof b, "знайдено %u", st->list_count);
        ui_text_set(sub, b);
    } else {
        station_name(n, sizeof n, seek ? "" : st->ps, st->freq);
        ui_text_set(nm, seek ? "Пошук..." : n);
        snprintf(b, sizeof b, "сигнал %u дБ", st->rssi);
        ui_text_set(sub, b);
    }
    if (ok) fmt_freq(b, sizeof b, st->freq);
    ui_text_set(freq, ok ? b : "—");
    show(mhz, ok);
    if (ok) {
        lv_point_t sz;
        lv_text_get_size(&sz, b, &font_s70, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        const int32_t x = PX(44) + sz.x + PS(10);
        if (lv_obj_get_x(mhz) != x) lv_obj_set_x(mhz, x);
    }
    tag_set(tag_st, ok && !scan && (st->flags & COMFORT_ST_STEREO));
    tag_set(tag_rds, ok && !scan && (st->flags & COMFORT_ST_RDS));
    const int level = !ok ? 0 : st->rssi >= 50 ? 5 : st->rssi >= 40 ? 4 : st->rssi >= 30 ? 3 : st->rssi >= 22 ? 2 : st->rssi >= 15 ? 1 : 0;
    for (int i = 0; i < 5; i++) ui_set_bg(bars[i], i < level ? C_TEXT : C_LINE);
    ui_text_set(rt, scan ? "звук вимкнено на час пошуку" : (ok && st->rt[0]) ? st->rt : "");

    set_enabled(b_prev, ok && !scan);
    set_enabled(b_next, ok && !scan);
    set_enabled(b_fav, ok && !scan);
    ui_set_color_cache(lv_obj_get_child(b_fav, 0), (st->flags & COMFORT_ST_FAV) ? C_RED : C_DIM, 0, true);
    const bool mute = st->flags & COMFORT_ST_MUTE;
    set_on(b_mute, ok && mute);
    ui_text_set(lv_obj_get_child(b_mute, 0), mute ? I_MUTE : I_VOL);
    set_enabled(b_mute, ok);
    set_enabled(b_vm, ok);
    set_enabled(b_vp, ok);
    const int vol = volume_shown();
    for (int i = 0; i < VSEGS; i++) ui_set_bg(vseg[i], ok && i < vol ? (mute ? C_DIM : C_TEXT) : C_TRACK);

    set_on(t_all, !tab_fav);
    set_on(t_fav, tab_fav);
    set_on(t_scan, scan);
    ui_text_set(lv_obj_get_child(t_scan, 0), scan ? "Стоп" : "Скан");
    set_enabled(t_scan, ok);
    set_enabled(t_fav, !scan);
    const int32_t pw = scan ? PS(384) * (st->freq - 8750) / (10800 - 8750) : 0;
    if (lv_obj_get_width(prog_fill) != pw) lv_obj_set_width(prog_fill, pw);
    show(prog_fill, pw > 0);

    const comfort_station_t *items[COMFORT_LIST_MAX];
    const int total = list_items(items, COMFORT_LIST_MAX);
    const int npages = total ? (total + ROWS - 1) / ROWS : 1;
    if (scan) page = npages - 1;
    if (page >= npages) page = npages - 1;
    if (page < 0) page = 0;
    for (int j = 0; j < ROWS; j++) {
        const int k = page * ROWS + j;
        const bool has = k < total;
        show(row[j], has);
        row_freq[j] = has ? items[k]->freq : 0;
        if (!has) continue;
        const comfort_station_t *x = items[k];
        station_name(n, sizeof n, x->ps, x->freq);
        ui_text_set(row_nm[j], n);
        snprintf(b, sizeof b, "сигнал %u дБ", x->rssi);
        ui_text_set(row_sub[j], b);
        fmt_freq(b, sizeof b, x->freq);
        ui_text_set(row_fq[j], b);
        ui_set_color_cache(lv_obj_get_child(row_heart[j], 0), (x->flags & COMFORT_STATION_FAV) ? C_RED : C_DIM, 0, true);
        ui_set_color_cache(row[j], (ok && !scan && x->freq == st->freq) ? C_RED : C_DIAL, 0, false);
        set_enabled(row[j], ok && !scan);
        set_enabled(row_heart[j], ok && !scan);
    }
    show(empty, total == 0);
    if (total == 0)
        ui_text_set(empty, scan ? "Шукаю станції..." : tab_fav ? "Улюблених ще нема.\nТоркніться серця біля станції."
                                                            : "Станцій ще нема.\nНатисніть \"Скан\".");
    int favs = 0;
    for (int i = 0; i < V.count; i++) favs += (V.list[i].flags & COMFORT_STATION_FAV) != 0;
    snprintf(b, sizeof b, "станцій %u, улюблених %d", ok ? st->list_count : 0, favs);
    ui_text_set(foot, b);
    snprintf(b, sizeof b, "%d / %d", page + 1, npages);
    ui_text_set(pages, b);
    set_enabled(b_up, npages > 1 && !scan && page > 0);
    set_enabled(b_dn, npages > 1 && !scan && page < npages - 1);
}

void radio_update(void)
{
    if (vol_pending >= 0 && esp_timer_get_time() >= vol_pending_until) v_change = UINT32_MAX;
    const uint32_t c = comfort_master_change();
    if (c == v_change) return;
    v_change = c;
    comfort_master_get(&V);
    render();
}
