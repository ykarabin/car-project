/* The character: a still sprite of the current level (turtle, hare, cheetah), mirrored in reverse,
 * with "z" beside the head on a very low battery. No animation at all: the pedal is a plain button,
 * so the car is almost always at its limit and any motion effect would just run forever. Two
 * flavours, both opaque RGB565 on the flat screen colour: the tiny sprite (65x55) that is the level
 * indicator in the top bar, and the big one (276x234) of the Kids theme. */
#include "ui_priv.h"

#define CHARS 2 /* the top bar's and the Kids theme's */

struct char_ctl {
    lv_obj_t *box;
    lv_obj_t *img;
    lv_obj_t *zz[2];
    bool big;
    int pad_x;
    int pad_y;
    int w;
    int h;
    float k; /* sprite width / 117, the size the z positions are written in */
    int key; /* level * 2 + mirrored: what the image currently shows */
};

char_ctl_t *char_create(lv_obj_t *p, int x, int y, bool big)
{
    static char_ctl_t pool[CHARS];
    static int used;
    if (used >= CHARS) {
        return NULL;
    }
    char_ctl_t *c = &pool[used];
    used++;
    c->big = big;
    c->w = big ? 276 : 65;
    c->h = big ? 234 : 55;
    c->k = (float)c->w / 117.0f;
    c->pad_x = big ? 95 : 30; /* room for the z's beside the head */
    c->pad_y = big ? 80 : 14;
    c->key = -1;

    c->box = lv_obj_create(p);
    lv_obj_remove_style_all(c->box);
    lv_obj_set_pos(c->box, PX(x) - c->pad_x, PY(y) - c->pad_y);
    lv_obj_set_size(c->box, c->w + (2 * c->pad_x), c->h + c->pad_y);
    lv_obj_remove_flag(c->box, LV_OBJ_FLAG_CLICKABLE);
    c->img = lv_image_create(c->box);
    lv_obj_set_pos(c->img, c->pad_x, c->pad_y);
    for (int i = 0; i < 2; i++) {
        c->zz[i] = lv_label_create(c->box);
        lv_label_set_text(c->zz[i], "z");
        lv_obj_set_style_text_color(c->zz[i], lv_color_hex(C_MUTED), 0U);
        lv_obj_add_flag(c->zz[i], LV_OBJ_FLAG_HIDDEN);
    }
    /* the tiny one has a single z */
    lv_obj_set_style_text_font(c->zz[0], big ? &font_s40 : &font_s28, 0U);
    lv_obj_set_style_text_font(c->zz[1], big ? &font_s50 : &font_s28, 0U);
    return c;
}

void char_set_pos(char_ctl_t *c, int x, int y)
{
    lv_obj_set_pos(c->box, PX(x) - c->pad_x, PY(y) - c->pad_y);
}

/* small-sprite coordinates scaled by k */
static int scaled(const char_ctl_t *c, int v)
{
    const float f = (float)v * c->k;
    return (int)f;
}

static void place_extras(char_ctl_t *c, bool flipped)
{
    /* the z's sit next to the head */
    static const int ZX[2] = {104, 118};
    static const int ZY[2] = {4, -16};
    const int zw = c->big ? scaled(c, 16) : 14;
    for (int i = 0; i < 2; i++) {
        const int zxp = c->big ? scaled(c, ZX[i]) : 64;
        const int zyp = c->big ? scaled(c, ZY[i]) : 0;
        const int x = flipped ? ((c->w - zxp) - zw) : zxp;
        lv_obj_set_pos(c->zz[i], c->pad_x + x, c->pad_y + zyp);
    }
}

void char_update(char_ctl_t *c, const drive_ctx_t *ctx)
{
    const bool flipped = S.gear == GEAR_R;
    const int key = (S.level * 2) + (flipped ? 1 : 0);
    if (key != c->key) {
        c->key = key;
        const lv_image_dsc_t *src =
            flipped ? ui_char_flipped(S.level, c->big) : ui_char_img(S.level, c->big ? 'k' : 't');
        lv_image_set_src(c->img, src);
        place_extras(c, flipped);
        if (!flipped) {
            ui_char_flip_release(c->big);
        }
    }
    for (int i = 0; i < 2; i++) {
        const bool show = ctx->sleepy && (c->big || (i == 0));
        if (show == lv_obj_has_flag(c->zz[i], LV_OBJ_FLAG_HIDDEN)) {
            lv_obj_set_flag(c->zz[i], LV_OBJ_FLAG_HIDDEN, !show);
        }
    }
}
