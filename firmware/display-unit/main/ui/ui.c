/* Display unit UI root: layers, navigation, gestures, frame loop and demo scenes. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#include "esp_timer.h"
#include "comfort_master.h"
#include "backlight.h"
#include "rtc.h"
#include "ui.h"
#include "ui_priv.h"

ui_nav_t N;

static lv_obj_t *clock_lbl, *hold_bar;
static lv_timer_t *hold_timer;
static int64_t last_us;
static int clock_min_shown = -2;   /* -1: the time is unknown */


void ui_apply_layers(void)
{
    const bool main = N.screen == SCR_MAIN;
    ui_show(N.l_splash, N.screen == SCR_SPLASH);
    ui_show(N.l_charge, main && S.charging);
    const bool on_drive = main && !S.charging && N.page == PAGE_DRIVE;
    for (int t = 0; t < THEME_COUNT; t++) ui_show(N.l_theme[t], on_drive && S.theme == t);
    const bool on_radio = main && !S.charging && N.page == PAGE_RADIO;
    const bool on_light = main && !S.charging && N.page == PAGE_LIGHT;
    ui_show(N.l_radio, on_radio);
    ui_show(N.l_light, on_light);
    ui_show(N.l_chrome, on_drive || on_radio || on_light);   /* the top bar stays on the radio and light pages */
    ui_show(N.l_pin, N.modal == MODAL_PIN);
    ui_show(N.l_settings, N.modal == MODAL_SETTINGS);
    ui_show(N.l_themes, N.modal == MODAL_THEMES);
    ui_show(N.l_demo, N.modal == MODAL_DEMO);
    ui_show(N.l_alert, main && N.alert != ALERT_NONE && N.modal == MODAL_NONE);
    if (!main || N.modal != MODAL_NONE || N.alert != ALERT_NONE) ui_show(N.l_level, false);

    ui_show(N.hold, main && N.modal == MODAL_NONE && N.alert == ALERT_NONE);
    ui_show(clock_lbl, main);
    /* the DEMO shortcut would cover the radio's mute and the light's power button */
    if (N.dev_btn) ui_show(N.dev_btn, N.modal != MODAL_DEMO && !((on_radio || on_light) && N.modal == MODAL_NONE));
}

void ui_go_main(void)
{
    N.screen = SCR_MAIN;
    ui_apply_layers();
}

void ui_restart_splash(void)
{
    N.screen = SCR_SPLASH;
    N.modal = MODAL_NONE;
    N.alert = ALERT_NONE;
    ui_apply_layers();
    splash_play();
}

void ui_raise(alert_t a)
{
    N.alert = a;
    if (a == ALERT_LOWBAT) {
        if (S.battery > 9) S.battery = 9;
    } else if (a == ALERT_OVERHEAT) {
        if (S.temp_r < 72) S.temp_r = 72;
        S.stop = true;
    } else if (a == ALERT_CAN) {
        S.can_lost = true;
    }
    alert_show(a);
    ui_apply_layers();
}

void ui_set_level(int level)
{
    S.level = level;
    if (N.screen == SCR_MAIN && N.modal == MODAL_NONE && N.alert == ALERT_NONE) level_show(level);
}

void ui_set_theme(int t, bool save)
{
    t = ((t % THEME_COUNT) + THEME_COUNT) % THEME_COUNT;
    if (t == S.theme) return;
    S.theme = t;
    /* fill the new theme while it is still hidden */
    if (N.screen == SCR_MAIN) drive_update();
    ui_apply_layers();
    if (save) state_save_settings();
    char b[48];
    snprintf(b, sizeof b, "Тема: %s", THEME_NAMES[t]);
    toast(b);
}

void ui_set_brightness(int pct)
{
    /* without the PWM wire the backlight is on/off only, so dimming is a black veil on the top layer */
    backlight_set(pct);
    const lv_opa_t opa = backlight_ok() ? 0 : (lv_opa_t)((100 - pct) * 255 / 100);
    lv_obj_set_style_bg_opa(N.dim, opa, 0);
    ui_show(N.dim, opa > 0);
}

/* ---------------- scenes ---------------- */
const char *const UI_SCENES[SCENE_COUNT] = {
    [SCENE_SPLASH] = "Заставка",        [SCENE_DRIVE] = "Їзда",
    [SCENE_LIMIT] = "На ліміті",        [SCENE_REVERSE] = "Задній хід",
    [SCENE_LEVEL] = "Зміна рівня",      [SCENE_LOWBAT] = "Мало заряду",
    [SCENE_OVERHEAT] = "Перегрів",      [SCENE_NO_CAN] = "Немає CAN",
    [SCENE_LIGHT] = "Світло",           [SCENE_CHARGING] = "Зарядка",
    [SCENE_TURN_LEFT] = "Поворот ліворуч", [SCENE_TURN_RIGHT] = "Поворот праворуч",
    [SCENE_HAZARD] = "Аварійка",        [SCENE_FAULT] = "Помилка (check)",
    [SCENE_ALL_ICONS] = "Усі значки",
};

static void base(void)
{
    N.modal = MODAL_NONE;
    N.alert = ALERT_NONE;
    N.page = PAGE_DRIVE;
    S.can_lost = S.charging = S.remote = S.demo = S.stop = S.fault = false;
    S.turn = TURN_OFF;
    S.gear = GEAR_D;
    S.temp_l = 38;
    S.temp_r = 41;
    alert_show(ALERT_NONE);
    if (N.screen != SCR_MAIN) ui_go_main();
}

void ui_scene(scene_t scene)
{
    switch (scene) {
    case SCENE_SPLASH: ui_restart_splash(); return;
    case SCENE_DRIVE: base(); S.pedal = 4; S.level = 2; S.battery = 78; break;
    case SCENE_LIMIT: base(); S.pedal = 9; S.level = 1; S.battery = 64; break;
    case SCENE_REVERSE: base(); S.gear = GEAR_R; S.pedal = 3; break;
    case SCENE_LEVEL: base(); S.pedal = 5; ui_apply_layers(); ui_set_level(S.level % 3 + 1); break;
    case SCENE_LOWBAT: base(); S.pedal = 2; ui_raise(ALERT_LOWBAT); break;
    case SCENE_OVERHEAT: base(); S.pedal = 0; ui_raise(ALERT_OVERHEAT); break;
    case SCENE_NO_CAN: base(); ui_raise(ALERT_CAN); break;
    case SCENE_LIGHT: base(); N.page = PAGE_LIGHT; S.pedal = 4; break;
    case SCENE_CHARGING: base(); S.charging = true; S.gear = GEAR_N; S.battery = 62; break;
    case SCENE_TURN_LEFT: base(); S.turn = TURN_LEFT; S.pedal = 3; break;
    case SCENE_TURN_RIGHT: base(); S.turn = TURN_RIGHT; S.pedal = 3; break;
    case SCENE_HAZARD: base(); S.turn = TURN_HAZARD; S.pedal = 0; S.gear = GEAR_N; break;
    case SCENE_FAULT: base(); S.fault = true; S.pedal = 3; break;
    case SCENE_ALL_ICONS:   /* every telltale, both arrows and the sleepy z at once: to judge placement and spacing */
        base(); S.fault = S.remote = S.lights = true; S.temp_l = S.temp_r = 60; S.turn = TURN_HAZARD;
        S.battery = 8; S.pedal = 3; break;
    default: break;
    }
    ui_apply_layers();
}

/* ---------------- input ---------------- */
static void gesture_cb(lv_event_t *e)
{
    (void)e;
    if (N.screen != SCR_MAIN || S.charging || N.modal != MODAL_NONE || N.alert != ALERT_NONE) return;
    const lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_active());
    if (d == LV_DIR_LEFT && N.page < PAGE_LIGHT) N.page++;          /* Їзда -> Радіо -> Світло */
    else if (d == LV_DIR_RIGHT && N.page > PAGE_DRIVE) N.page--;
    else if ((d == LV_DIR_TOP || d == LV_DIR_BOTTOM) && N.page == PAGE_DRIVE) {
        ui_set_theme(S.theme + (d == LV_DIR_TOP ? 1 : -1), true);   /* swipe up = next theme, down = previous */
        return;
    } else return;
    ui_apply_layers();
}

static void bar_w_cb(void *o, int32_t v) { lv_obj_set_width(o, v); }

static void hold_fire(lv_timer_t *t)
{
    (void)t;
    hold_timer = NULL;
    lv_anim_delete(hold_bar, NULL);
    lv_obj_set_width(hold_bar, 0);
    /* parent mode parks the car: settings only change with the car stopped in N */
    S.demo = false;
    S.pedal = 0;
    S.gear = GEAR_N;
    pin_open();
}

static void hold_cb(lv_event_t *e)
{
    const lv_event_code_t c = lv_event_get_code(e);
    if (c == LV_EVENT_PRESSED) {
        if (hold_timer) lv_timer_delete(hold_timer);
        hold_timer = lv_timer_create(hold_fire, 1500, NULL);
        lv_timer_set_repeat_count(hold_timer, 1);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, hold_bar);
        lv_anim_set_exec_cb(&a, bar_w_cb);
        lv_anim_set_values(&a, 0, PS(70));
        lv_anim_set_duration(&a, 1500);
        lv_anim_start(&a);
    } else if (c == LV_EVENT_RELEASED || c == LV_EVENT_PRESS_LOST) {
        if (hold_timer) {
            lv_timer_delete(hold_timer);
            hold_timer = NULL;
        }
        lv_anim_delete(hold_bar, NULL);
        lv_obj_set_width(hold_bar, 0);
    }
}

static void dev_btn_cb(lv_event_t *e)
{
    (void)e;
    if (N.screen != SCR_MAIN) {   /* tapped during the splash: skip it */
        splash_stop();
        ui_go_main();
    }
    demo_open();
}

/* ---------------- frame loop ---------------- */
static void frame_cb(lv_timer_t *t)
{
    (void)t;
    const int64_t now = esp_timer_get_time();
    const float dt = fminf(0.1f, (now - last_us) / 1e6f);
    last_us = now;
    const bool main = N.screen == SCR_MAIN;

    state_tick(dt, main);

    /* while the level card is up the page under it is not updated: gauge changes are invisible there,
     * and the dirty areas would still be walked and drawn up to the card */
    const bool card = !lv_obj_has_flag(N.l_level, LV_OBJ_FLAG_HIDDEN);
#if CONFIG_DASH_DEMO_THEME_CYCLE
    if (S.demo && main && N.modal == MODAL_NONE && N.alert == ALERT_NONE) ui_set_theme((int)(S.demo_t / 10) % THEME_COUNT, false);   /* profiling aid: a new theme every 10 s */
#endif
    if (main) {
        if (S.charging) charge_update();
        else if (N.page == PAGE_DRIVE) {
            if (!card) drive_update();
            else chrome_update();
        } else if (N.page == PAGE_RADIO) {
            radio_update();
            chrome_update();
        } else {
            light_update();
            chrome_update();
        }
    }
    /* the comfort module ducks the radio and calms the light during alerts, and switches the light off while charging */
    const float limit = state_scale_end();
    const float share = limit > 0.0f ? fminf(1.0f, S.speed / limit) : 0.0f;
    comfort_master_set_car((uint8_t)((N.alert != ALERT_NONE ? COMFORT_CAR_ALERT : 0) | (S.gear == GEAR_R ? COMFORT_CAR_REVERSE : 0) |
                                     (S.lights ? COMFORT_CAR_LIGHTS : 0) | (S.charging ? COMFORT_CAR_CHARGING : 0)),
                           (uint8_t)lroundf(share * 255.0f));
    if (main && lv_obj_has_flag(N.l_charge, LV_OBJ_FLAG_HIDDEN) == S.charging) ui_apply_layers();

    struct tm tm;
    const int mins = rtc_now(&tm) ? tm.tm_hour * 60 + tm.tm_min : -1;
    if (mins != clock_min_shown) {
        clock_min_shown = mins;
        char b[12];
        if (mins < 0) snprintf(b, sizeof b, "--:--");
        else snprintf(b, sizeof b, "%02d:%02d", mins / 60, mins % 60);
        lv_label_set_text(clock_lbl, b);
    }
    settings_tick();
}

void ui_init(lv_display_t *disp)
{
    (void)disp;
    state_init();
    memset(&N, 0, sizeof N);

    lv_obj_t *scr = lv_screen_active();
    lv_obj_remove_style_all(scr);
    lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(scr, gesture_cb, LV_EVENT_GESTURE, NULL);

    /* z-order: pages, then status chrome, then overlays/modals */
    N.l_splash = ui_layer(scr, false);
    splash_create(N.l_splash);
    for (int t = 0; t < THEME_COUNT; t++) N.l_theme[t] = ui_layer(scr, false);
    cluster_create(N.l_theme[THEME_CLUSTER]);
    kids_create(N.l_theme[THEME_KIDS]);
    auto_create(N.l_theme[THEME_AUTO]);
    N.l_radio = ui_layer(scr, false);
    radio_create(N.l_radio);
    N.l_light = ui_layer(scr, false);
    light_create(N.l_light);
    N.l_chrome = ui_layer(scr, false);
    lv_obj_remove_flag(N.l_chrome, LV_OBJ_FLAG_CLICKABLE);   /* the top bar must not swallow taps meant for the page */
    chrome_create(N.l_chrome);
    N.l_charge = ui_layer(scr, false);
    charge_create(N.l_charge);

    clock_lbl = ui_text(scr, &font_s40, C_TEXT, ALIGN_L, 24, 46, "00:00");

    N.hold = lv_obj_create(scr);
    lv_obj_remove_style_all(N.hold);
    lv_obj_set_size(N.hold, PS(150), PS(72));
    lv_obj_add_flag(N.hold, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(N.hold, hold_cb, LV_EVENT_ALL, NULL);
    hold_bar = ui_box(N.hold, 24, 72 - 17, 0, 3, 2, C_RED);
    lv_obj_set_width(hold_bar, 0);

    overlays_create(scr);
    pin_create(scr);
    settings_create(scr);
    themes_create(scr);
    demo_create(scr);

    N.dim = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(N.dim);
    lv_obj_set_size(N.dim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(N.dim, lv_color_black(), 0);
    lv_obj_remove_flag(N.dim, LV_OBJ_FLAG_CLICKABLE);
    ui_set_brightness(S.brightness);

#if CONFIG_DASH_DEV_DEMO_BUTTON
    /* development shortcut: scene picker without the PIN, above everything (even the dimmer) */
    N.dev_btn = ui_button(lv_layer_top(), &font_r16, "ДЕМО", dev_btn_cb, NULL);
    lv_obj_set_size(N.dev_btn, 92, 44);
    lv_obj_set_pos(N.dev_btn, 12, 600 - 12 - 44);
    lv_obj_set_style_bg_opa(N.dev_btn, LV_OPA_80, 0);
    lv_obj_set_style_border_color(N.dev_btn, lv_color_hex(C_LINE2), 0);
    lv_obj_set_style_text_color(N.dev_btn, lv_color_hex(C_MUTED), 0);
    lv_obj_set_ext_click_area(N.dev_btn, 8);
#endif

    last_us = esp_timer_get_time();
    lv_timer_create(frame_cb, 33, NULL);
    ui_restart_splash();
}
