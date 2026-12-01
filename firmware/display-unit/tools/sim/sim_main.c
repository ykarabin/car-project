/* Host screenshot simulator: runs the firmware UI code against LVGL on the Mac,
 * renders into a 1024x600 RGB565 buffer and writes PPM screenshots of each scene.
 * Time and touch are simulated, so the run is deterministic. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "ui.h"
#include "ui_priv.h"

#define W 1024
#define H 600

int64_t sim_us;
extern bool sim_rtc_known;
extern bool sim_sensors_ok;
static uint16_t fb[W * H];
static int tx, ty;
static bool tdown;
static const char *outdir = ".";

static uint32_t tick_cb(void) { return (uint32_t)(sim_us / 1000); }

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    const int32_t w = lv_area_get_width(a);
    for (int32_t y = a->y1; y <= a->y2; y++)
        memcpy(&fb[y * W + a->x1], px + (y - a->y1) * w * 2, w * 2);
    lv_display_flush_ready(d);
}

static void read_cb(lv_indev_t *i, lv_indev_data_t *data)
{
    (void)i;
    data->point.x = tx;
    data->point.y = ty;
    data->state = tdown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void run_ms(int ms)
{
    for (int t = 0; t < ms; t += 5) {
        sim_us += 5000;
        lv_timer_handler();
    }
}

static void snap(const char *name)
{
    lv_refr_now(NULL);
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", outdir, name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        const uint16_t c = fb[i];
        const uint8_t rgb[3] = {(uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("snap %s\n", name);
}

static void tap(int x, int y)
{
    tx = x; ty = y; tdown = true;
    run_ms(80);
    tdown = false;
    run_ms(150);
}

static void drag(int x0, int y0, int x1, int y1, int ms)
{
    tx = x0; ty = y0; tdown = true;
    run_ms(30);
    for (int t = 0; t <= ms; t += 10) {
        tx = x0 + (x1 - x0) * t / ms;
        ty = y0 + (y1 - y0) * t / ms;
        run_ms(10);
    }
    tdown = false;
    run_ms(150);
}

static void key(char k)
{
    static const char K[] = "123456789\0000<";
    const int x0 = 1024 - 50 - (3 * 135 + 2 * 15), y0 = (600 - (4 * 110 + 3 * 15)) / 2;
    for (int i = 0; i < 12; i++)
        if (K[i] == k) tap(x0 + (i % 3) * 150 + 67, y0 + (i / 3) * 125 + 55);
}

int main(int argc, char **argv)
{
    if (argc > 1) outdir = argv[1];
    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *d = lv_display_create(W, H);
    static uint8_t buf[W * H * 2] __attribute__((aligned(64)));
    lv_display_set_buffers(d, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush_cb);
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, read_cb);

    ui_init(d);
    run_ms(350); snap("00_crest_fading_in"); run_ms(430); snap("00b_pre_sweep"); run_ms(470); snap("01_splash_crest"); run_ms(250); snap("01b_splash_sweep_late");
    run_ms(300);
    run_ms(500);  snap("02b_splash_car_emerging");
    run_ms(400);  snap("02c_splash_car_almost");
    run_ms(770);  snap("03_splash_end");
    run_ms(2500); snap("04_drive_demo");

    ui_scene(SCENE_LIMIT);  run_ms(2500); snap("05_at_limit");
    ui_scene(SCENE_REVERSE);  run_ms(2500); snap("06_reverse");
    S.level = 3; run_ms(400); snap("06b_reverse_level3_cheetah");
    S.level = 2; S.gear = GEAR_D; run_ms(400); snap("06c_forward_again");
    ui_scene(SCENE_DRIVE); S.remote = true; S.pedal_kmh = 3; run_ms(1500); snap("07_remote");
    ui_scene(SCENE_LEVEL);  run_ms(450);  snap("08_level_change");
    run_ms(900);  snap("08b_level_card_settled");
    run_ms(1700); snap("08c_level_card_closed");
    ui_scene(SCENE_LOWBAT);  run_ms(400);  snap("09_low_battery");
    ui_scene(SCENE_OVERHEAT);  run_ms(400);  snap("10_overheat");
    ui_scene(SCENE_NO_CAN);  run_ms(400);  snap("11_no_can");
    tap(512, 438 + 32);         snap("11b_no_can_dismissed");
    ui_scene(SCENE_CHARGING); run_ms(800);  snap("13_charging");

    ui_scene(SCENE_DRIVE);  run_ms(1500);
    drag(850, 300, 250, 320, 200); run_ms(300); snap("14_swipe_to_radio");
    drag(250, 300, 850, 320, 200); run_ms(300);

    tx = 80; ty = 50; tdown = true; run_ms(800); snap("15_hold_progress");
    run_ms(900); tdown = false; run_ms(200); snap("16_pin");
    key('1'); key('1'); key('1'); key('1'); run_ms(100); snap("17_pin_wrong");
    run_ms(600);
    key('1'); key('2'); key('3'); key('4'); run_ms(300); snap("18_settings");
    /* the sections on the left */
    tap(140, 120 + 64 * 1); run_ms(300); snap("18a_speed");
    tap(140, 120 + 64 * 2); run_ms(300); snap("18b_calib");
    tap(140, 120 + 64 * 3); run_ms(300); snap("18b2_light");
    tap(1024 - 30 - 684 + 684 - 190 + 50, 100 + 50); run_ms(300); snap("18b3_light_off");
    tap(1024 - 30 - 684 + 684 - 190 + 50, 100 + 50); run_ms(300);
    tap(140, 120 + 64 * 4); run_ms(300); snap("18c_time");
    tap(140, 120 + 64 * 5); run_ms(300); snap("18d_screen");
    /* PIN change: the new PIN twice, a mismatch first */
    tap(899, 374); run_ms(300); snap("18g_pin_new");
    key('5'); key('6'); key('7'); key('8'); run_ms(100); snap("18h_pin_confirm");
    key('5'); key('6'); key('7'); key('9'); run_ms(100); snap("18i_pin_mismatch");
    run_ms(600);
    key('5'); key('6'); key('7'); key('8'); key('5'); key('6'); key('7'); key('8'); run_ms(300);
    snap("18j_pin_changed");
    tap(899, 374); run_ms(300); /* and back to 1234 for the rest */
    key('1'); key('2'); key('3'); key('4'); key('1'); key('2'); key('3'); key('4'); run_ms(300);
    tap(1024 - 30 - 684 + 240 + 50, 100 + 112 + 50); run_ms(1200); snap("18d2_screen_auto");
    tap(1024 - 30 - 684 + 240 + 50, 100 + 112 + 50); run_ms(300);
    tx = 874; ty = 262; tdown = true; run_ms(30);
    for (int x = 874; x >= 740; x -= 10) { tx = x; run_ms(10); }
    snap("18e_bright_dragging");   /* only the number follows the finger */
    tdown = false; run_ms(150); snap("18f_bright_released");
    tx = 740; ty = 262; tdown = true; run_ms(30);
    for (int x = 740; x <= 900; x += 10) { tx = x; run_ms(10); }
    tdown = false; run_ms(150);
    tap(140, 120); run_ms(300);
    tap(58, 566); run_ms(300); snap("19_demo_scenes");
    tap(35 + 60, 140 + 42 + 100); run_ms(2500); snap("20_scene_from_panel");

    /* always-visible DEMO button: from the drive page and in the middle of the splash */
    tap(58, 566); run_ms(300); snap("21_dev_button_panel");
    tap(1024 - 35 - 75, 52); run_ms(300); snap("22_dev_panel_back");
    ui_scene(SCENE_SPLASH); run_ms(1000);
    tap(58, 566); run_ms(300); snap("23_dev_button_during_splash");

    /* ---- gauge themes: normal, at limit, reverse, low battery */
    static const char *tn[] = {"cluster", "kids", "auto"};
    for (int t = 0; t < THEME_COUNT; t++) {
        char n[64];
        ui_set_theme(t, false);
        ui_scene(SCENE_DRIVE); S.battery = 78; run_ms(2300);
        snprintf(n, sizeof n, "40_%s_drive", tn[t]); snap(n);
        ui_scene(SCENE_LIMIT); run_ms(2800);
        snprintf(n, sizeof n, "41_%s_limit", tn[t]); snap(n);
        ui_scene(SCENE_REVERSE); run_ms(2500);
        snprintf(n, sizeof n, "42_%s_reverse", tn[t]); snap(n);
        ui_scene(SCENE_DRIVE); S.battery = 8; run_ms(1500);
        snprintf(n, sizeof n, "43_%s_low", tn[t]); snap(n);
        /* every telltale lit and the hazards on, captured while the arrows are in their "on" half */
        ui_scene(SCENE_DRIVE); S.battery = 78; S.turn = TURN_HAZARD; S.fault = true; S.remote = true; S.temp_r = 60;
        run_ms(600);
        while ((lv_tick_get() / 350) % 2 != 0) run_ms(30);
        run_ms(40);
        snprintf(n, sizeof n, "44_%s_chrome", tn[t]); snap(n);
        S.turn = TURN_OFF; S.fault = false; S.remote = false; S.temp_r = 41;
    }
    /* a 12 km/h limit: two-digit speeds in every theme */
    S.limits[2] = 12;
    for (int t = 0; t < THEME_COUNT; t++) {
        char n[64];
        ui_set_theme(t, false);
        ui_scene(SCENE_DRIVE); S.level = 3; S.pedal_kmh = 12; S.battery = 78; run_ms(3500);
        snprintf(n, sizeof n, "60_%s_12kmh", tn[t]); snap(n);
    }
    S.limits[2] = 8; S.level = 2;
    /* theme picker and a swipe through the themes */
    ui_set_theme(THEME_CLUSTER, false);
    ui_scene(SCENE_DRIVE); run_ms(1500);
    drag(500, 450, 500, 150, 200); run_ms(900); snap("50_swipe_up_kids");
    drag(500, 450, 500, 150, 200); run_ms(900); snap("51_swipe_up_auto");
    drag(500, 150, 500, 450, 200); run_ms(900); snap("52_swipe_down_kids");
    ui_scene(SCENE_DRIVE);
    ui_set_theme(THEME_CLUSTER, false);
    N.modal = MODAL_NONE;
    tx = 80; ty = 50; tdown = true; run_ms(1700); tdown = false; run_ms(300);
    key('1'); key('2'); key('3'); key('4'); run_ms(300);
    tap(1024 - 35 - 150 - 2 * (14 + 130) + 65, 52); run_ms(400); snap("53_theme_picker");
    tap(35 + 2 * (226 + 16) + 100, 300); run_ms(400); snap("54_theme_picker_kids_selected");
    ui_set_theme(THEME_CLUSTER, false);

    /* radio page: swipe left from the drive page */
    N.modal = MODAL_NONE;
    ui_scene(SCENE_DRIVE); run_ms(1500);
    drag(850, 300, 250, 320, 200); run_ms(400); snap("70_radio");
    tap(PX(392) + 300, PY(138 + 56 * 3) + 30); run_ms(300); snap("71_radio_tuned_row4");
    tap(PX(488) + 80, PY(80) + 25); run_ms(300); snap("72_radio_favourites");
    tap(PX(640) + 80, PY(80) + 25); run_ms(300); snap("73_radio_scanning");
    tap(PX(640) + 80, PY(80) + 25); run_ms(300);
    tap(PX(24) + 30, PY(416) + 30); run_ms(300); snap("74_radio_muted");
    drag(850, 300, 250, 320, 200); run_ms(400); snap("75_radio_to_light");
    tap(PX(392) + 100, PY(136 + 84) + 40); run_ms(300); snap("76_light_wave");
    tap(PX(392) + 300, PY(136) + 40); run_ms(300); snap("77_light_rainbow");
    tap(PX(392) + 100, PY(136) + 40); run_ms(300);
    tap(PX(392 + 332 / 5 * 1) + 30, PY(312) + 30); run_ms(300); snap("78_light_red");
    tap(PX(592) + 90, PY(80) + 25); run_ms(300); snap("79_light_feet");
    tap(PX(392) + 200, PY(136) + 40); run_ms(300);
    tap(PX(392) + 90, PY(80) + 25); tap(PX(392) + 300, PY(136) + 40); tap(PX(592) + 90, PY(80) + 25); run_ms(300);
    tap(PX(392 + 332 / 5 * 4) + 30, PY(236 + 64) + 30); run_ms(300); snap("80_light_feet_own");
    /* power and brightness act on the open tab's zone */
    const int pow_x = PX(24) + 26, dim_x = PX(84) + 26, ctl_y = PY(408) + 26;
    tap(pow_x, ctl_y); run_ms(300); snap("80a_light_feet_off");
    tap(PX(392) + 90, PY(80) + 25); tap(pow_x, ctl_y); run_ms(300); snap("80b_light_cabin_off_feet_off");
    tap(PX(592) + 90, PY(80) + 25); tap(pow_x, ctl_y); tap(dim_x, ctl_y); tap(dim_x, ctl_y); tap(dim_x, ctl_y); run_ms(300);
    snap("80c_light_feet_only_dimmer");
    tap(PX(392) + 90, PY(80) + 25); tap(pow_x, ctl_y); run_ms(300); snap("81_light_cabin_bright_feet_dim");
    tap(pow_x, ctl_y); run_ms(300); snap("82_light_cabin_off");
    drag(850, 300, 250, 320, 200); run_ms(400); snap("83_light_is_last");

    /* the board lost power without an RTC battery: no time until a parent sets it */
    drag(250, 300, 850, 320, 200); drag(250, 300, 850, 320, 200); run_ms(300);
    sim_rtc_known = false; run_ms(100); snap("90_clock_unknown");
    settings_open(SEC_STATUS); run_ms(1200); snap("91_status_clock_unknown");
    sim_sensors_ok = false; run_ms(2200); snap("91a_status_no_sensors"); sim_sensors_ok = true; run_ms(1200);
    tap(140, 120 + 64 * 4); run_ms(300); snap("91b_time_unknown");
    tap(562, 165); tap(742, 311); tap(490, 428); run_ms(100); snap("92_time_edited");
    tap(410, 514); run_ms(300); snap("93_time_saved");
    N.modal = MODAL_NONE; ui_apply_layers(); run_ms(300); snap("94_clock_set");
    return 0;
}
