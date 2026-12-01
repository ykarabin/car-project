#ifndef DISPLAY_UNIT_UI_PRIV_H
#define DISPLAY_UNIT_UI_PRIV_H
/* Internal helpers shared by the display unit screens.
 * All coordinates in the screen builders are the 800x480 design coordinates;
 * PX()/PY() map them onto the 1024x600 panel (x1.25, centred horizontally); integers only. */

#include "assets.h"
#include "fmt.h"
#include "lvgl.h"
#include "state.h"

#define PX(x) (12 + (((x) * 5) / 4))
#define PY(y) (((y) * 5) / 4)
#define PS(v) (((v) * 5) / 4)

/* palette (see design spec) */
#define C_BG 0x0a0a0cU /* #0b0c0e quantises green-ish in RGB565; this stays neutral */
#define C_DIAL 0x14161aU
#define C_TRACK 0x1f2228U
#define C_LINE 0x2a2d34U
#define C_LINE2 0x3a3d45U
#define C_TEXT 0xf2f2f2U
#define C_MUTED 0x8a8f98U
#define C_DIM 0x6b7079U
#define C_RED 0xe5322dU
#define C_GREEN 0x3fb950U
#define C_AMBER 0xd29922U
#define C_BLUE 0x58a6ffU
#define C_BEAM 0xfff3c4U
#define C_SILVER 0xc9ccd3U

typedef enum { ALIGN_L, ALIGN_C, ALIGN_R } halign_t;

void ui_origin(int32_t ox,
               int32_t oy); /* panel-pixel origin of the parent being filled (0,0 = screen) */
lv_obj_t *ui_layer(lv_obj_t *parent, bool opaque);
lv_obj_t *ui_box(lv_obj_t *parent, int x, int y, int w, int h, int radius, uint32_t color);
/* label anchored like an SVG <text>: x is the anchor, y the baseline (design coordinates) */
lv_obj_t *ui_text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, halign_t align, int x,
                  int y, const char *txt);
void ui_text_set(lv_obj_t *label, const char *txt); /* only redraws when the text changes */
void ui_text_move(lv_obj_t *label, halign_t align, int x, int y);
lv_obj_t *ui_arc(lv_obj_t *parent, int cx, int cy, int r, int width, uint32_t color, bool rounded);
void ui_arc_set_pct(lv_obj_t *arc, float pct);
lv_obj_t *ui_button(lv_obj_t *parent, const lv_font_t *font, const char *txt, lv_event_cb_t cb,
                    void *user);
lv_obj_t *ui_button_at(lv_obj_t *parent, int x, int y, int w, int h, const lv_font_t *font,
                       const char *txt, lv_event_cb_t cb, void *user);
void ui_button_on(lv_obj_t *b, bool on); /* red when on; only touches the style when it changes */
/* a small integer (an index, a step) as an event's user data, and back */
void *ui_tag(int v);
int ui_tag_of(lv_event_t *e);
void ui_enable(lv_obj_t *o, bool on);
void ui_show(lv_obj_t *o, bool on);
void ui_set_color_cache(lv_obj_t *obj, uint32_t color, lv_style_selector_t sel, bool text);
void ui_pulse(lv_obj_t *obj, bool on, lv_style_selector_t part);
void ui_set_bg(lv_obj_t *obj, uint32_t color); /* only touches the style when the colour changes */
/* 's' small with alpha (settings rows), 't' tiny top-bar sprite, 'c' level-card sprite and 'k' Kids
 * sprite (all opaque, on their background colour) */
const lv_image_dsc_t *ui_char_img(int level, char size);
const lv_image_dsc_t *
ui_char_flipped(int level, bool big); /* mirrored 't' ('k' when big) built in RAM on demand */
void ui_char_flip_release(bool big);  /* free it when reverse gear ends */

/* ---- gauge themes: the same data, three looks (see the design prototype) ---- */
enum { THEME_CLUSTER, THEME_KIDS, THEME_AUTO, THEME_COUNT };
extern const char *const THEME_NAMES[THEME_COUNT];

/* everything a theme needs for one frame, computed once in ui_theme.c */
typedef struct {
    bool lost;
    bool low;
    bool sleepy;
    float d_speed; /* values to show */
    float d_batt;
    float eff;          /* where the scale ends: the effective limit, at most the top speed, km/h */
    float speed;        /* real speed, km/h */
    float frac;         /* shown speed as a share of the scale, at most 1 */
    char range_txt[12]; /* "11,7" */
} drive_ctx_t;

void drive_ctx_build(drive_ctx_t *c);
void drive_update(void); /* build the context and redraw the active theme + chrome */
void chrome_create(
    lv_obj_t *parent);    /* clock-side status: lights lamp, link warning, parent banner */
void chrome_update(void); /* tiny, so it also runs while the level card hides the gauges */
void gear_create(lv_obj_t *lbl[3], lv_obj_t *parent, int x0, int dx, int y);
void gear_set(lv_obj_t *lbl[3], int x0, int dx, int y, const lv_font_t *on, const lv_font_t *off);
/* the same, stacked vertically (Kids): letters at x, baselines y0 + dy * i */
void gear_create_v(lv_obj_t *lbl[3], lv_obj_t *parent, int x, int y0, int dy);
void gear_set_v(lv_obj_t *lbl[3], int x, int y0, int dy, const lv_font_t *on, const lv_font_t *off);

void cluster_create(lv_obj_t *parent);
void cluster_update(const drive_ctx_t *c);
void kids_create(lv_obj_t *parent);
void kids_update(const drive_ctx_t *c);
void auto_create(lv_obj_t *parent);
void auto_update(const drive_ctx_t *c);

/* the animated character shared by the themes (hop, shake and sweat, breathe, sleep, mirrored in
 * reverse) */
typedef struct char_ctl char_ctl_t;
char_ctl_t *char_create(lv_obj_t *parent, int x, int y,
                        bool big); /* x,y: design coordinates of the sprite's top-left */
void char_set_pos(char_ctl_t *c, int x, int y);
void char_update(char_ctl_t *c, const drive_ctx_t *ctx);

/* screens */
void radio_create(lv_obj_t *parent);
void radio_update(void);
void light_create(lv_obj_t *parent);
void light_update(void);
void charge_create(lv_obj_t *parent);
void charge_update(void);
void splash_create(lv_obj_t *parent);
void splash_play(void);
void splash_stop(void);
void overlays_create(lv_obj_t *parent);
void level_show(int level);
void alert_show(alert_t a);
void toast(const char *txt);
void pin_create(lv_obj_t *parent);
void pin_open(void);
void pin_change_open(void); /* from the settings: the new PIN twice */
void settings_create(lv_obj_t *parent);
typedef enum {
    SEC_STATUS,
    SEC_SPEED,
    SEC_CALIB,
    SEC_LIGHT,
    SEC_TIME,
    SEC_SCREEN,
    SEC_COUNT
} set_sec_t;
void settings_open(set_sec_t sec);
void settings_tick(void); /* refreshes the status once a second */
void themes_create(lv_obj_t *parent);
void themes_open(void);
void demo_create(lv_obj_t *parent);
void demo_open(void); /* remembers where it was opened from */

/* navigation (ui.c) */
typedef enum { SCR_SPLASH, SCR_MAIN } scr_t;
typedef enum { PAGE_DRIVE, PAGE_RADIO, PAGE_LIGHT } page_t; /* swipe order */
typedef enum { MODAL_NONE, MODAL_PIN, MODAL_SETTINGS, MODAL_THEMES, MODAL_DEMO } modal_t;

typedef struct {
    scr_t screen;
    page_t page;
    modal_t modal;
    alert_t alert;
    lv_obj_t *l_splash;
    lv_obj_t *l_theme[THEME_COUNT];
    lv_obj_t *l_chrome;
    lv_obj_t *l_radio;
    lv_obj_t *l_light;
    lv_obj_t *l_charge;
    lv_obj_t *l_level;
    lv_obj_t *l_alert;
    lv_obj_t *l_pin;
    lv_obj_t *l_settings;
    lv_obj_t *l_themes;
    lv_obj_t *l_demo;
    lv_obj_t *hold;
    lv_obj_t *dim;
    lv_obj_t *dev_btn;
} ui_nav_t;

extern ui_nav_t N;

void ui_apply_layers(void);
void ui_go_main(void);
void ui_restart_splash(void);
void ui_raise(alert_t a);
void ui_set_level(int level);
void ui_set_theme(int theme, bool save); /* wraps around; save = remember the choice */
void ui_save_settings(void);             /* to NVS; a toast if that fails */
void ui_set_brightness(int pct);         /* applies it now: the backlight, or the veil */
void ui_apply_brightness(void); /* the light sensor's when "Авто" is on and it answers, else S */
int ui_brightness_shown(void);
bool ui_brightness_auto(void);
typedef enum {
    SCENE_SPLASH,
    SCENE_DRIVE,
    SCENE_LIMIT,
    SCENE_REVERSE,
    SCENE_LEVEL,
    SCENE_LOWBAT,
    SCENE_OVERHEAT,
    SCENE_NO_CAN,
    SCENE_LIGHT,
    SCENE_CHARGING,
    SCENE_TURN_LEFT,
    SCENE_TURN_RIGHT,
    SCENE_HAZARD,
    SCENE_FAULT,
    SCENE_ALL_ICONS,
    SCENE_COUNT
} scene_t;
void ui_scene(scene_t scene);
extern const char *const UI_SCENES[SCENE_COUNT];

#endif
