/*
 * fr0gOS 3.0 "Pinball" theme (Mark 4-2, HDZero).
 * A pinball dot-matrix display down each side: orange dots on a dim dot field, battery in white until the colour
 * ramp takes over. Calm while you cruise; tricks, combos and records pop in the left bar like a DMD jackpot.
 * Right bar: time, throttle, motors, a 5 s stick trace and the attitude line, which wakes up in fast rotation.
 * Sticks at the bottom of each bar with a fading trail. Recap card on disarm.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

LV_FONT_DECLARE(fr0g_dmd_2); LV_FONT_DECLARE(fr0g_dmd_3);
LV_FONT_DECLARE(fr0g_dmd_45); LV_FONT_DECLARE(fr0g_dmd_5); LV_FONT_DECLARE(fr0g_dmd_75);

#define PB_ON lv_color_hex(0xFF6A1A)
#define PB_HOT lv_color_hex(0xFFD6B0)
#define PB_DIM lv_color_hex(0x7A3410)
#define PB_OFF lv_color_hex(0x2A1206)
#define PB_BG lv_color_hex(0x000000)
#define PB_WHITE lv_color_hex(0xFFF4EA)
#define PB_RED lv_color_hex(0xFF2A2A)
#define PB_YEL lv_color_hex(0xFFD21F)
#define NMD 17   // dots in a meter row

typedef struct {
    float s;
    int SW, SH, BAR, IW;
    const lv_font_t *fs, *fm, *fb;
    float ps, pm, pb;   // dot pitch of each font
    lv_obj_t *root;
    lv_obj_t *name, *volt, *vdot[NMD], *pace, *amp, *mah, *lqd[5], *lq, *score, *pop[3], *log[4], *logv[4];
    lv_obj_t *gch, *gbar[5], *grec, *gbat, *gclk, *leg[2];
    lv_obj_t *tim, *thr, *tdot[NMD], *mdot[4][NMD], *mode, *air, *tricks, *vlqd[8], *antd[4][5];
    lv_obj_t *trace, *att, *stk[2];
    f3cv_t ctr, catt, cstk[2];
    lv_obj_t *wrn, *wrn_t, *wrn_h, *card, *boot, *b_t, *b_c, *b_l[4], *b_v[4], *b_m;
    lv_obj_t *rc, *rc_t, *rc_l[8], *rc_v[8], *rc_c;
} pb_t;
static pb_t P[2];
static bool p_made[2];
static lv_color_t b_tr[2][204 * 96], b_att[2][204 * 150], b_stk[2][2][174 * 174], dot_tile[2][9 * 9];
static lv_img_dsc_t tile_dsc[2];

static float clampf(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static lv_obj_t *box(lv_obj_t *p) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}
static lv_obj_t *fill(lv_obj_t *p, int x, int y, int w, int h, lv_color_t c) {
    lv_obj_t *o = box(p);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}
// text placed by the top of its capitals (DMD glyphs sit 3 dots below the line top)
static lv_obj_t *txt(lv_obj_t *p, const lv_font_t *f, float pitch, lv_color_t c, int x, int cap_y, const char *s) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, s ? s : "");
    lv_obj_set_pos(l, x, cap_y - (int)lrintf(3 * pitch));
    return l;
}
static lv_obj_t *rtxt(lv_obj_t *p, const lv_font_t *f, float pitch, lv_color_t c, int pw, int cap_y) {
    lv_obj_t *l = txt(p, f, pitch, c, 0, cap_y, "");
    lv_obj_align(l, LV_ALIGN_TOP_RIGHT, 0, cap_y - (int)lrintf(3 * pitch));
    (void)pw;
    return l;
}
static void set_txt(lv_obj_t *l, const char *s) {
    if (l && strcmp(lv_label_get_text(l), s) != 0)
        lv_label_set_text(l, s);
}
static void set_tc(lv_obj_t *o, lv_color_t c) {
    if (o && lv_obj_get_style_text_color(o, 0).full != c.full)
        lv_obj_set_style_text_color(o, c, 0);
}
static void set_bg(lv_obj_t *o, lv_color_t c) {
    if (o && lv_obj_get_style_bg_color(o, 0).full != c.full)
        lv_obj_set_style_bg_color(o, c, 0);
}
static void set_opa(lv_obj_t *o, lv_opa_t a) {
    if (o && lv_obj_get_style_text_opa(o, 0) != a)
        lv_obj_set_style_text_opa(o, a, 0);
}
static void set_hidden(lv_obj_t *o, bool h) {
    if (o && lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        if (h)
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}
static void up(char *s) {
    for (; *s; s++)
        if (*s >= 'a' && *s <= 'z')
            *s -= 32;
}
// a row of square "dots"
static void dots(lv_obj_t *p, int x, int y, int n, int sz, int gap, lv_obj_t **out) {
    for (int i = 0; i < n; i++)
        out[i] = fill(p, x + i * (sz + gap), y, sz, sz, PB_OFF);
}
static void meter(lv_obj_t **d, int n, float f, lv_color_t on) {
    const int lit = (int)lrintf(n * clampf(f));
    for (int i = 0; i < n; i++)
        set_bg(d[i], i < lit ? on : PB_OFF);
}
// dim dot field behind everything, tiled from one small image
static lv_obj_t *dotfield(pb_t *u, lv_obj_t *p, int w, int h, uint8_t fhd) {
    const int t = fhd ? 6 : 4;
    for (int i = 0; i < t * t; i++)
        dot_tile[fhd][i] = PB_BG;
    dot_tile[fhd][(t / 2) * t + t / 2] = lv_color_hex(0x140802);
    if (fhd)
        dot_tile[fhd][(t / 2) * t + t / 2 - 1] = lv_color_hex(0x140802);
    tile_dsc[fhd].header.always_zero = 0;
    tile_dsc[fhd].header.w = t;
    tile_dsc[fhd].header.h = t;
    tile_dsc[fhd].header.cf = LV_IMG_CF_TRUE_COLOR;
    tile_dsc[fhd].data_size = t * t * sizeof(lv_color_t);
    tile_dsc[fhd].data = (const uint8_t *)dot_tile[fhd];
    lv_obj_t *im = lv_img_create(p);
    lv_img_set_src(im, &tile_dsc[fhd]);
    lv_obj_set_size(im, w, h);   // larger than the source: LVGL tiles it
    lv_obj_set_pos(im, 0, 0);
    (void)u;
    return im;
}
static lv_obj_t *canvas(lv_obj_t *p, f3cv_t *c, lv_color_t *buf, int x, int y, int w, int h) {
    c->b = buf, c->w = w, c->h = h;
    lv_obj_t *cv = lv_canvas_create(p);
    lv_canvas_set_buffer(cv, buf, w, h, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(cv, x, y);
    f3_clear(c, PB_BG);
    return cv;
}

void fr0g_pinball_create(uint8_t fhd, lv_obj_t *parent) {
    pb_t *u = &P[fhd];
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
    u->s = s;
    u->SW = fhd ? 1920 : 1280, u->SH = fhd ? 1080 : 720, u->BAR = S(160);
    u->fs = fhd ? &fr0g_dmd_3 : &fr0g_dmd_2, u->ps = fhd ? 3 : 2;
    u->fm = fhd ? &fr0g_dmd_45 : &fr0g_dmd_3, u->pm = fhd ? 4.5f : 3;
    u->fb = fhd ? &fr0g_dmd_75 : &fr0g_dmd_5, u->pb = fhd ? 7.5f : 5;
    const lv_font_t *fs = u->fs, *fm = u->fm, *fb = u->fb;
    const float ps = u->ps, pm = u->pm, pbp = u->pb;
    const int x0 = S(10), iw = u->BAR - S(14) - x0, xR = u->SW - u->BAR;
    u->IW = iw;
    u->root = box(parent);
    lv_obj_set_size(u->root, u->SW, u->SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, u->BAR, u->SH, PB_BG), *Rb = fill(R, xR, 0, u->BAR, u->SH, PB_BG);
    dotfield(u, L, u->BAR - S(8), u->SH, fhd);
    dotfield(u, Rb, u->BAR - S(8), u->SH, fhd);   // keep the last 8 px clear (burn-in orbit)
    lv_obj_t *Lc = box(L), *Rc = box(Rb);
    lv_obj_set_pos(Lc, x0, 0), lv_obj_set_size(Lc, iw, u->SH);
    lv_obj_set_pos(Rc, x0, 0), lv_obj_set_size(Rc, iw, u->SH);
    const int dsz = S(6), dg = (iw - NMD * dsz) / (NMD - 1);

    // ---- left: name, battery, pace, amps, mAh, link, score, pop, log, goggle, stick
    u->name = txt(Lc, fm, pm, PB_ON, 0, S(10), "");
    lv_label_set_text(rtxt(Lc, fs, ps, PB_DIM, iw, S(14)), "FR0G");
    u->volt = txt(Lc, fb, pbp, PB_WHITE, 0, S(42), "");
    txt(Lc, fs, ps, PB_DIM, 0, S(86), "V/CELL");
    dots(Lc, 0, S(106), NMD, dsz, dg, u->vdot);
    u->pace = txt(Lc, fs, ps, PB_ON, 0, S(122), "");
    // label left, value right, one row each
    txt(Lc, fs, ps, PB_DIM, 0, S(148), "AMP");
    u->amp = rtxt(Lc, fm, pm, PB_ON, iw, S(144));
    txt(Lc, fs, ps, PB_DIM, 0, S(176), "MAH");
    u->mah = rtxt(Lc, fm, pm, PB_ON, iw, S(172));
    txt(Lc, fs, ps, PB_DIM, 0, S(204), "LINK");
    for (int i = 0; i < 5; i++)
        u->lqd[i] = NULL;
    u->lq = rtxt(Lc, fm, pm, PB_ON, iw, S(200));
    txt(Lc, fs, ps, PB_DIM, 0, S(232), "PEAK G");
    u->score = rtxt(Lc, fm, pm, PB_ON, iw, S(228));
    fill(Lc, 0, S(258), iw, S(2), PB_OFF);
    u->pop[0] = txt(Lc, fm, pm, PB_ON, 0, S(270), "");
    u->pop[1] = txt(Lc, fm, pm, PB_ON, 0, S(298), "");
    u->pop[2] = txt(Lc, fs, ps, PB_ON, 0, S(326), "");
    fill(Lc, 0, S(348), iw, S(2), PB_OFF);
    txt(Lc, fs, ps, PB_DIM, 0, S(358), "LOG");
    for (int i = 0; i < 3; i++) {   // event, then its value right-aligned underneath
        u->log[i] = txt(Lc, fs, ps, PB_ON, 0, S(378 + i * 36), "");
        u->logv[i] = rtxt(Lc, fs, ps, PB_DIM, iw, S(395 + i * 36));
    }
    u->log[3] = u->logv[3] = NULL;
    u->gch = txt(Lc, fs, ps, PB_DIM, 0, S(522), "");
    for (int i = 0; i < 5; i++) {
        const int h = S(3 + i * 3);
        u->gbar[i] = fill(Lc, S(30 + i * 7), S(536) - h, S(5), h, PB_OFF);
    }
    u->grec = rtxt(Lc, fs, ps, PB_RED, iw, S(522));
    u->gbat = txt(Lc, fs, ps, PB_DIM, 0, S(542), "");
    u->gclk = rtxt(Lc, fs, ps, PB_DIM, iw, S(542));
    const int sk = S(116), sx = (iw - sk) / 2, sy = S(562);
    u->stk[0] = canvas(Lc, &u->cstk[0], b_stk[fhd][0], sx, sy, sk, sk);
    u->leg[0] = txt(Lc, fs, ps, PB_WHITE, 0, S(686), "");

    // ---- right: time, throttle, motors, trace, attitude, mode, tricks, video link, stick
    txt(Rc, fs, ps, PB_DIM, 0, S(10), "TIME");
    u->tim = txt(Rc, fb, pbp, PB_ON, 0, S(26), "");
    txt(Rc, fs, ps, PB_DIM, 0, S(72), "THR");
    u->thr = rtxt(Rc, fm, pm, PB_ON, iw, S(70));
    dots(Rc, 0, S(96), NMD, dsz, dg, u->tdot);
    txt(Rc, fs, ps, PB_DIM, 0, S(112), "MOTORS");
    for (int k = 0; k < 4; k++)
        dots(Rc, 0, S(130 + k * 9), NMD, dsz, dg, u->mdot[k]);
    txt(Rc, fs, ps, PB_DIM, 0, S(174), "TRACE");
    u->trace = canvas(Rc, &u->ctr, b_tr[fhd], 0, S(190), iw, S(64));
    u->att = canvas(Rc, &u->catt, b_att[fhd], 0, S(264), iw, S(100));
    u->mode = txt(Rc, fm, pm, PB_ON, 0, S(378), "");
    u->air = txt(Rc, fs, ps, PB_WHITE, 0, S(406), "");
    u->tricks = txt(Rc, fs, ps, PB_DIM, 0, S(428), "");
    txt(Rc, fs, ps, PB_DIM, 0, S(456), "VIDEO");
    dots(Rc, 0, S(474), 8, S(6), S(4), u->vlqd);
    for (int a = 0; a < 4; a++)
        for (int b = 0; b < 5; b++) {
            const int h = S(3 + b * 3);
            u->antd[a][b] = fill(Rc, a * (iw / 4) + b * S(6), S(506) - h, S(4), h, PB_OFF);
        }
    u->stk[1] = canvas(Rc, &u->cstk[1], b_stk[fhd][1], sx, sy, sk, sk);
    u->leg[1] = txt(Rc, fs, ps, PB_WHITE, 0, S(686), "");

    // ---- over the picture: warning, recap, card, boot (opaque)
    const int ww = S(440);
    u->wrn = fill(R, (u->SW - ww) / 2, S(16), ww, S(64), PB_BG);
    lv_obj_set_style_border_color(u->wrn, PB_ON, 0);
    lv_obj_set_style_border_width(u->wrn, S(2), 0);
    u->wrn_t = txt(u->wrn, fm, pm, PB_WHITE, S(14), S(12), "");
    u->wrn_h = txt(u->wrn, fs, ps, PB_ON, S(14), S(42), "");
    lv_obj_add_flag(u->wrn, LV_OBJ_FLAG_HIDDEN);

    const int rw = S(400), rh = S(330);
    u->rc = fill(R, (u->SW - rw) / 2, (u->SH - rh) / 2, rw, rh, PB_BG);
    dotfield(u, u->rc, rw, rh, fhd);
    lv_obj_set_style_border_color(u->rc, PB_ON, 0);
    lv_obj_set_style_border_width(u->rc, S(2), 0);
    u->rc_t = txt(u->rc, fm, pm, PB_WHITE, S(20), S(20), "FLIGHT RECAP");
    for (int i = 0; i < 7; i++) {
        u->rc_l[i] = txt(u->rc, fs, ps, PB_DIM, S(20), S(66 + i * 28), "");
        u->rc_v[i] = txt(u->rc, fm, pm, PB_ON, S(214), S(62 + i * 28), "");
    }
    u->rc_c = txt(u->rc, fs, ps, PB_WHITE, S(20), S(262), "");
    lv_obj_set_width(u->rc_c, rw - S(40));
    lv_label_set_long_mode(u->rc_c, LV_LABEL_LONG_WRAP);
    lv_obj_add_flag(u->rc, LV_OBJ_FLAG_HIDDEN);

    const int cw = S(460);
    u->card = fill(R, (u->SW - cw) / 2, u->SH - S(100), cw, S(78), PB_BG);
    lv_obj_set_style_border_color(u->card, PB_ON, 0);
    lv_obj_set_style_border_width(u->card, S(2), 0);
    txt(u->card, fm, pm, PB_WHITE, S(14), S(12), "LIKE + SUBSCRIBE");
    txt(u->card, fs, ps, PB_ON, S(14), S(42), "YOUTUBE.COM/@FR0GZEROFPV");
    txt(u->card, fs, ps, PB_DIM, S(14), S(60), "GITHUB.COM/FR0GZERO");
    lv_obj_add_flag(u->card, LV_OBJ_FLAG_HIDDEN);

    const int bw = S(420), bh = S(240);
    u->boot = fill(R, (u->SW - bw) / 2, (u->SH - bh) / 2, bw, bh, PB_BG);
    lv_obj_set_style_border_color(u->boot, PB_ON, 0);
    lv_obj_set_style_border_width(u->boot, S(2), 0);
    u->b_t = txt(u->boot, fm, pm, PB_WHITE, S(20), S(20), "");
    u->b_c = txt(u->boot, fs, ps, PB_ON, S(20), S(54), "");
    for (int i = 0; i < 4; i++) {
        u->b_l[i] = txt(u->boot, fs, ps, PB_DIM, S(20), S(86 + i * 26), "");
        u->b_v[i] = txt(u->boot, fs, ps, PB_ON, S(250), S(86 + i * 26), "");
    }
    u->b_m = txt(u->boot, fs, ps, PB_DIM, S(20), S(206), "FLY IT. BREAK IT. FIX IT. SEND IT AGAIN.");
    lv_obj_add_flag(u->boot, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    p_made[fhd] = true;
#undef S
}

// attitude line in dots; brighter, thicker and ghosting while rotating fast
static void draw_att(pb_t *u, float roll, float pitch, float wake, const float *gr, const float *gp, int gn) {
    f3cv_t *c = &u->catt;
    f3_clear(c, PB_BG);
    const float s = u->s, cx = c->w / 2.0f, cy = c->h / 2.0f, R = c->w * 0.46f;
    for (float x = 4 * s; x < c->w; x += 8 * s)   // dim dot field + centre mark
        for (float y = 4 * s; y < c->h; y += 8 * s)
            f3_dot(c, x, y, 0.9f * s, lv_color_hex(0x180A03));
    for (int i = 0; i < gn; i++) {   // ghosts
        float r = gr[i], p = gp[i];
        float pp = fmodf(p + 540.0f, 360.0f) - 180.0f;
        if (pp > 90) pp = 180 - pp, r += 180;
        else if (pp < -90) pp = -180 - pp, r += 180;
        const float a = -r * 0.0174533f, off = pp / 90.0f * c->h * 0.45f;
        const float x0 = cx - cosf(a) * R + sinf(a) * off, y0 = cy - sinf(a) * R + cosf(a) * off;
        const float x1 = cx + cosf(a) * R + sinf(a) * off, y1 = cy + sinf(a) * R + cosf(a) * off;
        for (float t = 0; t <= 1; t += 0.06f)
            f3_dot(c, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 1.2f * s, lv_color_mix(PB_DIM, PB_BG, (uint8_t)(120 * wake * (i + 1) / gn)));
    }
    float r = roll, pp = fmodf(pitch + 540.0f, 360.0f) - 180.0f;
    if (pp > 90) pp = 180 - pp, r += 180;
    else if (pp < -90) pp = -180 - pp, r += 180;
    const float a = -r * 0.0174533f, off = pp / 90.0f * c->h * 0.45f;
    const float x0 = cx - cosf(a) * R + sinf(a) * off, y0 = cy - sinf(a) * R + cosf(a) * off;
    const float x1 = cx + cosf(a) * R + sinf(a) * off, y1 = cy + sinf(a) * R + cosf(a) * off;
    const lv_color_t col = lv_color_mix(PB_HOT, PB_ON, (uint8_t)(255 * wake));
    const float rad = (2.0f + 1.4f * wake) * s;
    for (float t = 0; t <= 1.0001f; t += 0.055f)
        f3_dot(c, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, rad, col);
    f3_dot(c, cx, cy, 2.2f * s, PB_WHITE);   // the quad
    f3_line(c, cx - 10 * s, cy, cx - 4 * s, cy, 0.8f * s, PB_WHITE);
    f3_line(c, cx + 4 * s, cy, cx + 10 * s, cy, 0.8f * s, PB_WHITE);
    lv_obj_invalidate(u->att);
}
static void draw_trace(pb_t *u) {
    f3cv_t *c = &u->ctr;
    f3_clear(c, PB_BG);
    const float s = u->s;
    for (float x = 3 * s; x < c->w; x += 8 * s)
        for (float y = 3 * s; y < c->h; y += 8 * s)
            f3_dot(c, x, y, 0.8f * s, lv_color_hex(0x180A03));
    f3_trace(c, 2, 0, 2, c->w, c->h - 4, PB_DIM, 1.0f * s);    // roll
    f3_trace(c, 1, 0, 2, c->w, c->h - 4, PB_ON, 1.3f * s);     // throttle
    lv_obj_invalidate(u->trace);
}
static void draw_stk(pb_t *u, int k) {
    f3cv_t *c = &u->cstk[k];
    f3_clear(c, PB_BG);
    const float s = u->s;
    for (float x = 4 * s; x < c->w; x += 8 * s)
        for (float y = 4 * s; y < c->h; y += 8 * s)
            f3_dot(c, x, y, 0.8f * s, lv_color_hex(0x180A03));
    for (int i = 0; i < c->w; i++)   // frame
        c->b[i] = PB_DIM, c->b[(c->h - 1) * c->w + i] = PB_DIM, c->b[i * c->w] = PB_DIM, c->b[i * c->w + c->w - 1] = PB_DIM;
    if (F3.sticks)
        f3_xy(c, k, PB_ON, PB_BG, 4.5f * s, 45);
    lv_obj_invalidate(u->stk[k]);
}

void fr0g_pinball_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (p_made[f])
            set_hidden(P[f].root, !show);
    if (!show)
        return;
    const bool armed = D.flags & 1, air = D.flags & 32, flash = (ms / 250) % 2;
    static float thr_s = 0, roll_s = 0, pitch_s = 0, mfull = 30000;
    thr_s += (D.thr - thr_s) * 0.3f;
    roll_s += (D.roll / 10.0f - roll_s) * 0.6f;
    pitch_s += (D.pitch / 10.0f - pitch_s) * 0.6f;
    for (int i = 0; i < 4; i++)
        if (D.mot[i] > mfull)
            mfull = D.mot[i];
    const float wake = clampf((F3.rot - 120) / 400);
    // attitude ghosts: last 6 drawn positions while rotating
    static float gr[6], gp[6];
    static int gn = 0;
    static uint32_t draw_ms = 0;
    const bool redraw = ms - draw_ms >= 33;
    if (redraw) {
        draw_ms = ms;
        if (wake > 0.05f) {
            memmove(gr, gr + 1, sizeof(float) * 5), memmove(gp, gp + 1, sizeof(float) * 5);
            gr[5] = roll_s, gp[5] = pitch_s;
            if (gn < 6)
                gn++;
        } else
            gn = 0;
    }
    // pop animation: white flash, orange, fade out after 2.5 s
    static int seen_seq = -1;
    const uint32_t pa = ms - F3.pop_ms;
    const bool pop_new = F3.pop_seq != seen_seq;
    seen_seq = F3.pop_seq;
    lv_color_t pcol = (F3.pop_kind == F3_POP_PB ? (flash ? PB_WHITE : PB_ON) : (pa < 180 ? PB_WHITE : PB_ON));
    const lv_opa_t popa = F3.pop_seq == 0 ? 0 : pa < 2500 ? 255 : pa < 3000 ? (lv_opa_t)(255 * (3000 - pa) / 500) : 0;

    char nm[12], volt[12], amp[12], mah[12], lq[8], tim[12], thr[8], pace[20], score[16], tricks[20], mode[12];
    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;
    snprintf(nm, sizeof(nm), "%s", cn), up(nm);
    snprintf(volt, sizeof(volt), "%d.%02d", D.cv / 100, D.cv % 100);
    snprintf(amp, sizeof(amp), "%d.%d", D.da / 10, D.da % 10);
    snprintf(mah, sizeof(mah), "%d", D.mah);
    snprintf(lq, sizeof(lq), "%d", D.lq);
    snprintf(tim, sizeof(tim), "%d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
    snprintf(thr, sizeof(thr), "%d%%", (int)lrintf(thr_s));
    if (F3.pace_s >= 0)
        snprintf(pace, sizeof(pace), "%d:%02d LEFT", F3.pace_s / 60, F3.pace_s % 60);
    else
        pace[0] = '\0';
    snprintf(score, sizeof(score), "%d.%d", F3.peak_g10 / 10, F3.peak_g10 % 10);
    snprintf(tricks, sizeof(tricks), "TRICKS %d", F3.tricks);
    snprintf(mode, sizeof(mode), "%s", (D.flags & 8) ? "ANGLE" : (D.flags & 16) ? "HORIZ" : "ACRO");
    const lv_color_t vcol = fr0g_batt_col(PB_WHITE, ms);
    int mavg = 0;
    for (int k = 0; k < 4; k++)
        mavg += D.mot[k] / 4;
    static const int MORD[4] = {3, 1, 2, 0};

    // warnings (from the HDZero OSD stream)
    static char shown[16] = "";
    static uint32_t gone = 0;
    const int ct = core_temp(D.wtxt);
    const bool has = D.wtxt[0] != '\0' && (ct < 0 || ct >= CPU_HOT_C) && !wrn_ignored(D.wtxt);
    if (has)
        strcpy(shown, D.wtxt), gone = 0;
    else if (!gone)
        gone = ms;
    const bool wshow = shown[0] && (has || ms - gone < 250);
    const bool wcrit = D.wsev >= 3 || core_temp(shown) >= 0;
    char wt[24], wh[40];
    wrn_map(shown, wt, sizeof(wt), wh, sizeof(wh));
    up(wt), up(wh);
    const bool cshow = card_t >= 0 && card_t < 8000 && !F3.recap;
    const int sig = FG.vlq;

    for (int f = 0; f < 2; f++) {
        if (!p_made[f])
            continue;
        pb_t *u = &P[f];
        set_txt(u->name, nm);
        set_txt(u->volt, volt);
        set_tc(u->volt, vcol);
        meter(u->vdot, NMD, (D.cv - 320) / 100.0f, vcol);
        set_txt(u->pace, pace);
        set_tc(u->pace, F3.pace_s >= 0 && F3.pace_s < 60 ? (flash ? PB_WHITE : PB_ON) : PB_ON);
        set_txt(u->amp, amp);
        set_txt(u->mah, mah);
        set_txt(u->lq, lq);
        set_tc(u->lq, D.lq < 70 ? PB_YEL : PB_ON);
        set_txt(u->score, score);
        if (pop_new) {
            set_txt(u->pop[0], F3.pop1);
            set_txt(u->pop[1], F3.pop2);
            char p3[24];
            snprintf(p3, sizeof(p3), "%s", F3.pop3);
            char *d = strstr(p3, " DEG/S");   // DMD column is narrow: "1120/S"
            if (d)
                strcpy(d, "/S");
            set_txt(u->pop[2], p3);
        }
        for (int i = 0; i < 3; i++) {
            set_tc(u->pop[i], i == 2 ? PB_WHITE : pcol);
            set_opa(u->pop[i], popa);
        }
        for (int i = 0; i < 3; i++) {
            const bool on = i < n_ev && ms - EV[i].born < 30000;
            char e[20], v[16];
            snprintf(e, sizeof(e), "%s", on ? EV[i].e : ""), up(e);
            snprintf(v, sizeof(v), "%s", on ? EV[i].v : ""), up(v);
            set_txt(u->log[i], e);
            set_txt(u->logv[i], v);
            set_tc(u->log[i], i == 0 ? PB_ON : PB_DIM);
        }
        set_txt(u->gch, FG.ch);
        for (int i = 0; i < 5; i++) {
            int a = 0;
            for (int k = 0; k < 4; k++)
                a = FG.ant[k] > a ? FG.ant[k] : a;
            set_bg(u->gbar[i], i < a ? (a <= 1 ? PB_RED : PB_ON) : PB_OFF);
        }
        set_txt(u->grec, FG.nosd ? "NO SD" : FG.rec ? (flash ? "REC" : "") : "");
        set_tc(u->grec, FG.nosd ? PB_YEL : PB_RED);
        set_txt(u->gbat, FG.gbat);
        set_tc(u->gbat, FG.gbat_low && flash ? PB_RED : PB_DIM);
        set_txt(u->gclk, FG.clock);
        set_txt(u->leg[0], F3.legend ? "YAW + THROTTLE" : "");
        set_txt(u->leg[1], F3.legend ? "ROLL + PITCH" : "");
        set_tc(u->leg[0], flash ? PB_WHITE : PB_ON), set_tc(u->leg[1], flash ? PB_WHITE : PB_ON);

        lv_obj_set_style_text_font(u->tim, strlen(tim) > 4 ? u->fm : u->fb, 0);
        set_txt(u->tim, tim);
        set_txt(u->thr, thr);
        meter(u->tdot, NMD, thr_s / 100.0f, thr_s > 85 ? PB_WHITE : PB_ON);
        for (int k = 0; k < 4; k++) {
            const int r = D.mot[MORD[k]];
            const bool lag = armed && mavg > 3000 && r < mavg * 85 / 100;
            meter(u->mdot[k], NMD, r / mfull, lag ? PB_RED : PB_DIM);
        }
        set_txt(u->mode, mode);
        set_txt(u->air, air ? "AIR" : "");
        set_txt(u->tricks, tricks);
        for (int i = 0; i < 8; i++)
            set_bg(u->vlqd[i], sig < 0 ? PB_OFF : i < sig ? (sig <= 3 ? PB_YEL : PB_ON) : PB_OFF);
        for (int a = 0; a < 4; a++)
            for (int b = 0; b < 5; b++)
                set_bg(u->antd[a][b], b < FG.ant[a] ? (FG.ant[a] <= 1 ? PB_RED : PB_DIM) : PB_OFF);
        if (redraw) {
            draw_trace(u);
            draw_att(u, roll_s, pitch_s, wake, gr, gp, gn);
            draw_stk(u, 0), draw_stk(u, 1);
        }
        // overlays
        set_hidden(u->wrn, !wshow);
        if (wshow) {
            set_txt(u->wrn_t, wt), set_txt(u->wrn_h, wh);
            set_bg(u->wrn, wcrit && flash ? PB_RED : PB_BG);
            set_tc(u->wrn_h, wcrit && flash ? PB_WHITE : PB_ON);
        }
        set_hidden(u->rc, !F3.recap);
        if (F3.recap) {
            for (int i = 0; i < 7; i++) {
                set_txt(u->rc_l[i], i < F3.rc_n ? F3.rc_l[i] : "");
                set_txt(u->rc_v[i], i < F3.rc_n ? F3.rc_v[i] : "");
                set_tc(u->rc_v[i], i < F3.rc_n && strstr(F3.rc_v[i], "PB") ? (flash ? PB_WHITE : PB_ON) : PB_ON);
            }
            set_txt(u->rc_c, F3.rc_combo);
        }
        set_hidden(u->card, !cshow);
        set_hidden(u->boot, !BOOT.show);
        if (BOOT.show) {
            char t[40];
            snprintf(t, sizeof(t), "%s", BOOT.title), up(t);
            set_txt(u->b_t, t);
            snprintf(t, sizeof(t), "%s", BOOT.visible >= 0 ? BOOT.craft : ""), up(t);
            set_txt(u->b_c, t);
            for (int i = 0; i < 4; i++) {
                const bool on = i < BOOT.n && BOOT.visible > i;
                snprintf(t, sizeof(t), "%s", on ? BOOT.line[i] : ""), up(t);
                set_txt(u->b_l[i], t);
                snprintf(t, sizeof(t), "%s", on ? BOOT.val[i] : ""), up(t);
                set_txt(u->b_v[i], t);
                set_tc(u->b_v[i], BOOT.ok[i] ? PB_ON : PB_YEL);
            }
            set_hidden(u->b_m, BOOT.visible <= BOOT.n);
        }
    }
}
