/*
 * fr0gOS 4.1 like & subscribe card, ten seconds after the pack's first arm. Friendly, not loud:
 * the frog pops up (a springy zoom with a little wobble) and winks, the words hop up into place one letter
 * after another, a heart pops in and gives a couple of heartbeats, the link rises in under them. On the way
 * out the letters float up and away like bubbles, the heart drifts up after them, the frog winks goodbye and
 * shrinks away. Text stays white over the video (coloured text fringes there); the colour is the frog and
 * the heart, which carry dark outlines of their own.
 * 4.2: "LIKE & SUB" plus the GitHub under the YouTube link. The frog and heart have hard-edged alpha and are
 * scaled without smoothing (the goggle's OSD blend turned soft edges into a dirty halo over the video), and
 * they come and go by scale only, never by fading.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

LV_FONT_DECLARE(fr0g_tbi_20); LV_FONT_DECLARE(fr0g_tbi_30);
LV_FONT_DECLARE(fr0g_tb_13); LV_FONT_DECLARE(fr0g_tb_20);
LV_IMG_DECLARE(fr0g_card_frog_idle_s); LV_IMG_DECLARE(fr0g_card_frog_wink_s);
LV_IMG_DECLARE(fr0g_card_frog_idle_l); LV_IMG_DECLARE(fr0g_card_frog_wink_l);
LV_IMG_DECLARE(fr0g_card_heart_s); LV_IMG_DECLARE(fr0g_card_heart_l);

static const char TITLE[] = "LIKE & SUB", URL[] = "youtube.com/@fr0gzerofpv", GIT[] = "github.com/fr0gzero";
#define T_OUT 6800   // the goodbye starts
#define T_END 8000

static float clampf(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
// damped spring from `from` to 0: a hop that overshoots a little and settles
static float spring(float t_ms, float from, float period, float decay) {
    if (t_ms <= 0)
        return from;
    return from * expf(-t_ms / decay) * cosf(6.2831853f * t_ms / period);
}
static lv_obj_t *letter(lv_obj_t *p, const lv_font_t *f, char c, int x, int y) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xF2F4F7), 0);
    const char s[2] = {c, 0};
    lv_label_set_text(l, s);
    lv_obj_set_pos(l, x, y);
    lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
    return l;
}

void subcard_make(subcard_t *c, lv_obj_t *p, uint8_t fhd, int x, int sh) {
    memset(c, 0, sizeof(*c));
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
    c->s = s;
    c->idle = fhd ? &fr0g_card_frog_idle_l : &fr0g_card_frog_idle_s;
    c->wink = fhd ? &fr0g_card_frog_wink_l : &fr0g_card_frog_wink_s;
    const lv_img_dsc_t *hrt = fhd ? &fr0g_card_heart_l : &fr0g_card_heart_s;
    const lv_font_t *ft = fhd ? &fr0g_tbi_30 : &fr0g_tbi_20, *fu = fhd ? &fr0g_tb_20 : &fr0g_tb_13;
    const int fw = c->idle->header.w, fh = c->idle->header.h;
    c->fx = x, c->fy = sh - S(54) - fh;
    c->frog = lv_img_create(p);
    lv_img_set_src(c->frog, c->idle);
    lv_obj_set_pos(c->frog, c->fx, c->fy);
    lv_img_set_pivot(c->frog, fw / 2, fh * 3 / 4);
    lv_img_set_antialias(c->frog, false);
    lv_obj_add_flag(c->frog, LV_OBJ_FLAG_HIDDEN);
    // words: three lines beside the frog
    const int tx = x + fw + S(10);
    const int tb = c->fy + S(19), ub = tb + S(17), gb = ub + S(15);
    c->ty = tb - (ft->line_height - ft->base_line), c->uy = ub - (fu->line_height - fu->base_line);
    c->gy = gb - (fu->line_height - fu->base_line);
    int xx = tx;
    for (int i = 0; i < 24 && i + 1 < (int)sizeof TITLE; i++) {
        c->tx[i] = (int16_t)xx;
        c->t[i] = letter(p, ft, TITLE[i], xx, c->ty);
        xx += lv_font_get_glyph_width(ft, (uint8_t)TITLE[i], (uint8_t)TITLE[i + 1]);
        c->nt++;
    }
    c->hx = xx + S(8), c->hy = tb - S(7) - hrt->header.h / 2;
    c->heart = lv_img_create(p);
    lv_img_set_src(c->heart, hrt);
    lv_obj_set_pos(c->heart, c->hx, c->hy);
    lv_img_set_pivot(c->heart, hrt->header.w / 2, hrt->header.h / 2);
    lv_img_set_antialias(c->heart, false);
    lv_obj_add_flag(c->heart, LV_OBJ_FLAG_HIDDEN);
    xx = tx + S(1);
    for (int i = 0; URL[i] && c->nu < 48; i++) {
        c->ux[c->nu] = (int16_t)xx, c->uyy[c->nu] = (int16_t)c->uy;
        c->u[c->nu++] = letter(p, fu, URL[i], xx, c->uy);
        xx += lv_font_get_glyph_width(fu, (uint8_t)URL[i], (uint8_t)URL[i + 1]);
    }
    xx = tx + S(1);
    for (int i = 0; GIT[i] && c->nu < 48; i++) {
        c->ux[c->nu] = (int16_t)xx, c->uyy[c->nu] = (int16_t)c->gy;
        c->u[c->nu++] = letter(p, fu, GIT[i], xx, c->gy);
        xx += lv_font_get_glyph_width(fu, (uint8_t)GIT[i], (uint8_t)GIT[i + 1]);
    }
#undef S
}

// position + opacity; text and image opacity (not whole-object opacity, which costs a render layer)
static void put(lv_obj_t *o, int x, int y, float a, bool img) {
    const lv_opa_t op = (lv_opa_t)(255 * clampf(a));
    if (op == 0) {
        if (!lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
        lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    if (lv_obj_get_x(o) != x || lv_obj_get_y(o) != y)
        lv_obj_set_pos(o, x, y);
    if (img) {
        if (lv_obj_get_style_img_opa(o, 0) != op)
            lv_obj_set_style_img_opa(o, op, 0);
    } else if (lv_obj_get_style_text_opa(o, 0) != op)
        lv_obj_set_style_text_opa(o, op, 0);
}
static void zoom(lv_obj_t *o, float z, float deg) {
    const uint16_t zz = (uint16_t)(z < 0.02f ? 5 : lrintf(256 * z));
    if (lv_img_get_zoom(o) != zz)
        lv_img_set_zoom(o, zz);
    const int16_t aa = (int16_t)lrintf(deg * 10);
    if (lv_img_get_angle(o) != aa)
        lv_img_set_angle(o, aa);
}

// t: ms since the card started (< 0 or past the end = hidden)
void subcard_tick(subcard_t *c, int64_t t64) {
    const bool on = t64 >= 0 && t64 < T_END;
    if (!on) {
        if (c->shown) {
            lv_obj_add_flag(c->frog, LV_OBJ_FLAG_HIDDEN), lv_obj_add_flag(c->heart, LV_OBJ_FLAG_HIDDEN);
            for (int i = 0; i < c->nt; i++)
                lv_obj_add_flag(c->t[i], LV_OBJ_FLAG_HIDDEN);
            for (int i = 0; i < c->nu; i++)
                lv_obj_add_flag(c->u[i], LV_OBJ_FLAG_HIDDEN);
            c->shown = false;
        }
        return;
    }
    c->shown = true;
    const float t = (float)t64, s = c->s;
    // ---- frog: springs up from small with a little wobble, bobs gently, winks, winks goodbye and shrinks away
    {
        float z;
        const float a = 1;
        if (t < 900)
            z = 1 - spring(t, 1, 520, 170);
        else if (t < T_OUT + 380)
            z = 1;
        else {
            const float p = clampf((t - T_OUT - 380) / 420), back = 1.7f;   // ease-in-back: a tiny lean in, then gone
            z = 1 - (p * p * ((back + 1) * p - back));
        }
        const float deg = 0;
        const float bob = t > 900 && t < T_OUT ? 1.4f * s * sinf(6.2831853f * (t - 900) / 2200) : 0;
        const bool wink = (t > 1500 && t < 1760) || (t > 4300 && t < 4560) || (t > T_OUT + 60 && t < T_OUT + 360);
        const lv_img_dsc_t *src = wink ? c->wink : c->idle;
        if (lv_img_get_src(c->frog) != src)
            lv_img_set_src(c->frog, src);
        zoom(c->frog, z < 0 ? 0 : z, deg);
        put(c->frog, c->fx, c->fy + (int)lrintf(bob), z <= 0.02f ? 0 : a, true);
    }
    // ---- title: letters hop up one after another (a soft spring), and float away like bubbles at the end
    for (int i = 0; i < c->nt; i++) {
        const float ti = t - (180 + i * 34);
        float dy = ti < 0 ? 0 : spring(ti, 16 * s, 300, 110), a = clampf(ti / 110);
        const float to = t - (T_OUT + i * 26);
        int dx = 0;
        if (to > 0) {   // a bubble: rises fast then slows, sways a little, fades late
            const float p = clampf(to / 700);
            dy = -30 * s * p * (2 - p);
            dx = (int)lrintf(3 * s * sinf(p * 7 + i * 1.3f) * p);
            a = 1 - p * p;
        }
        put(c->t[i], c->tx[i] + dx, c->ty + (int)lrintf(dy), ti < 0 ? 0 : a, false);
    }
    // ---- heart: pops in, beats twice (lub-dub), drifts up after the words
    {
        const float th = t - (180 + c->nt * 34 + 80);
        float z = 0, dy = 0, a = 1;
        if (th > 0) {
            z = 1 - spring(th, 1, 360, 140);
            for (int k = 0; k < 3; k++) {   // heartbeats
                const float tb = t - (1900 + k * 1700);
                if (tb > 0 && tb < 460)
                    z += 0.24f * expf(-tb / 60) * (tb < 200 ? sinf(3.14159f * tb / 200) : 0.6f * sinf(3.14159f * (tb - 200) / 200));
            }
        }
        const float to = t - (T_OUT + 200);
        if (to > 0) {   // floats up after the words and shrinks away (no fading: hard edges stay hard)
            const float p = clampf(to / 800);
            dy = -30 * s * p * (2 - p), z = 1 - p * p;
            a = z > 0.05f ? 1 : 0;
        }
        zoom(c->heart, z, 0);
        put(c->heart, c->hx, c->hy + (int)lrintf(dy), th <= 0 ? 0 : a, true);
    }
    // ---- link: rises in softly under the title, floats away just after it
    for (int i = 0; i < c->nu; i++) {
        const float ti = t - (700 + i * 18);
        float dy = ti < 0 ? 0 : 6 * s * (1 - clampf(ti / 260)) * (1 - clampf(ti / 260)), a = clampf(ti / 200);
        const float to = t - (T_OUT + 140 + i * 9);
        if (to > 0) {
            const float p = clampf(to / 620);
            dy = -20 * s * p * (2 - p), a = 1 - p * p;
        }
        put(c->u[i], c->ux[i], c->uyy[i] + (int)lrintf(dy), ti < 0 ? 0 : a, false);
    }
}
