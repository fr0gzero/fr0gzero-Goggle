/*
 * fr0gOS 3.2 "Apex" theme (Mark 5-1, HDZero). F1 timing-screen look: carbon black bars, black italic numerals,
 * timing colours (purple = best ever, green = good, yellow = caution, red = stop).
 * Left = power: big curved segmented throttle arc with the RPM arc inside it, four segmented motor bars,
 * G-force and throttle/RPM history. Right = systems: flight time, cell voltage, current draw, HD link and RC link
 * histories, temperatures, best-this-pack, the log and the parts list. Everything over the video is plain
 * outlined text.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

LV_FONT_DECLARE(fr0g_tbi_16); LV_FONT_DECLARE(fr0g_tbi_20); LV_FONT_DECLARE(fr0g_tbi_24);
LV_FONT_DECLARE(fr0g_tbi_26); LV_FONT_DECLARE(fr0g_tbi_30); LV_FONT_DECLARE(fr0g_tbi_34);
LV_FONT_DECLARE(fr0g_tbi_39); LV_FONT_DECLARE(fr0g_tbi_46); LV_FONT_DECLARE(fr0g_tbi_51);
LV_FONT_DECLARE(fr0g_tbi_69);
LV_FONT_DECLARE(fr0g_tbl_10); LV_FONT_DECLARE(fr0g_tbl_15);
LV_FONT_DECLARE(fr0g_tb_11); LV_FONT_DECLARE(fr0g_tb_12); LV_FONT_DECLARE(fr0g_tb_13);
LV_FONT_DECLARE(fr0g_tb_16); LV_FONT_DECLARE(fr0g_tb_18); LV_FONT_DECLARE(fr0g_tb_20);

#define AX_BG lv_color_hex(0x0C0D10)
#define AX_TRK lv_color_hex(0x1A1D23)
#define AX_LINE lv_color_hex(0x23262D)
#define AX_INK lv_color_hex(0xF2F4F7)
#define AX_DIM lv_color_hex(0x7C8391)
#define AX_RED lv_color_hex(0xFF2A3A)
#define AX_GRN lv_color_hex(0x2FE28A)
#define AX_YEL lv_color_hex(0xFFD23F)
#define AX_PUR lv_color_hex(0xB05CFF)
#define AX_CYA lv_color_hex(0x35C6FF)

// gauge canvas: covers both arcs; bar coords x 28..140, y 60..440 (720p units)
#define GX 40
#define GY 56
#define GW 96
#define GH 252
#define HN 48   // history samples

typedef struct {
    float s;
    int SW, SH, BAR, IW;
    lv_obj_t *root, *name, *model, *thr, *thr_p, *rpm, *rpm_k, *mseg[4][14], *motv[4], *gval, *gpk;
    lv_obj_t *gch, *grec, *gbat, *gclk;
    lv_obj_t *tim, *tim_t, *chip[2], *chip_t[2], *cell, *low, *draw, *mah, *hdv, *rcv, *vtx, *core;
    lv_obj_t *best_v[4], *logt[4], *loge[4], *spec_l[4], *spec_v[4], *edge;
    lv_obj_t *cg, *chg, *ctr, *ccell, *cdraw, *chd, *crc;
    f3cv_t g, hg, tr, hcell, hdraw, hhd, hrc;
    alert_t al;
    gimbal_t gm[2], gs[2];
    lv_obj_t *gv[2], *slotL[2], *slotR[2], *hdl, *ctr2;   // slot[0] HDZero, slot[1] analog
    f3cv_t tr2;
    bool rc_was;
    float last_thr, last_g, last_gp;
    lv_obj_t *rc_bar;
    uint8_t pop_seen;
    otxt_t pop, pop_s, card[2], warn, rc_h, rc_t, rc_l[6], rc_v[6], rc_c, b_t, b_c, b_l[4], b_v[4], b_m;
    lv_obj_t *pop_bar;
    // crash mode (turtle): hazard bands top and bottom of both bars, amber inner edges; recovery splash
    lv_obj_t *hz[4], *cedge[2], *rec_bar;
    f3cv_t hzc[4];
    otxt_t rec, rec_s;
} ax_t;
static ax_t A[2];
static bool a_made[2];
static lv_color_t b_g[2][168 * 570];
static uint8_t g_map[2][168 * 570][3];   // kind (0 none, 1 throttle, 2 rpm, |0x80 = segment gap), coverage, position 0..255
static lv_color_t b_gm[2][2][204 * 204], b_gm_bg[2][2][204 * 204], b_gs[2][2][96 * 96], b_gs_bg[2][2][96 * 96], b_tr2[2][204 * 204];
static lv_color_t b_hz[2][4][240 * 12];
static lv_color_t b_hg[2][204 * 96], b_tr[2][204 * 60], b_cell[2][204 * 54], b_draw[2][204 * 54], b_hd[2][204 * 45], b_rc[2][204 * 45];

// histories
static float h_g[HN], h_thr[HN], h_rpm[HN], h_lq[HN];   // 8 Hz
static float h_cell[HN];                                 // 2 Hz
static float h_da[24];                                   // 2 Hz
static int h_hd[26];                                     // 2 Hz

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
static lv_obj_t *txt(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y, const char *s) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, s ? s : "");
    lv_obj_set_pos(l, x, y);
    return l;
}
static lv_obj_t *rtxt(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int y) {
    lv_obj_t *l = txt(p, f, c, 0, 0, "");
    lv_obj_align(l, LV_ALIGN_TOP_RIGHT, 0, y);
    return l;
}
static bool set_txt(lv_obj_t *l, const char *s) {
    if (l && strcmp(lv_label_get_text(l), s) != 0) {
        lv_label_set_text(l, s);
        return true;
    }
    return false;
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
static lv_obj_t *canvas(lv_obj_t *p, f3cv_t *c, lv_color_t *buf, int x, int y, int w, int h) {
    c->b = buf, c->w = w, c->h = h;
    lv_obj_t *cv = lv_canvas_create(p);
    lv_canvas_set_buffer(cv, buf, w, h, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(cv, x, y);
    f3_clear(c, AX_BG);
    return cv;
}
// red "flash": a slanted bar made of 1-px rows
static void flashbar(lv_obj_t *p, int x, int y, int w, int h, lv_color_t c) {
    for (int i = 0; i < h; i++)
        fill(p, x + (h - 1 - i) / 2, y + i, w, 1, c);
}

// precompute which gauge pixels belong to which arc, how much (4x4 supersampled) and how far along
static void gauge_map(int fi, float s) {
    const int w = (int)lrintf(GW * s), h = (int)lrintf(GH * s);
    const float CX = -100, CY = 182;
    static const float RR[2] = {220, 192}, HW[2] = {9, 4.5f};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int cov[2] = {0, 0};
            float tsum[2] = {0, 0};
            int gap = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) {
                    const float X = GX + (x + (sx + 0.5f) / 4) / s, Y = GY + (y + (sy + 0.5f) / 4) / s;
                    const float r = hypotf(X - CX, Y - CY), a = atan2f(Y - CY, X - CX);
                    for (int k = 0; k < 2; k++) {
                        if (fabsf(r - RR[k]) > HW[k])
                            continue;
                        const float am = asinf(118.0f / RR[k]), t = (am - a) / (2 * am);
                        if (t < 0 || t > 1)
                            continue;
                        cov[k]++;
                        tsum[k] += t;
                        if (fmodf(t * (k == 0 ? 26.0f : 22.0f), 1.0f) > 0.75f)
                            gap++;
                    }
                }
            uint8_t *m = g_map[fi][y * w + x];
            const int k = cov[0] >= cov[1] ? 0 : 1;
            if (!cov[k]) {
                m[0] = 0;
                continue;
            }
            m[0] = (uint8_t)(k + 1) | (gap * 2 > cov[k] ? 0x80 : 0);
            m[1] = (uint8_t)(cov[k] * 255 / 16);
            m[2] = (uint8_t)lrintf(255 * tsum[k] / cov[k]);
        }
}
static lv_color_t thr_col(float t) {
    return t < 0.6f ? lv_color_mix(AX_YEL, AX_GRN, (uint8_t)(255 * t / 0.6f)) : lv_color_mix(AX_RED, AX_YEL, (uint8_t)(255 * (t - 0.6f) / 0.4f));
}
static lv_color_t g_col(float t) {   // G arc: violet, hotter toward red at the top
    return t < 0.6f ? lv_color_mix(AX_PUR, lv_color_hex(0x6A5CFF), (uint8_t)(255 * t / 0.6f)) : lv_color_mix(AX_RED, AX_PUR, (uint8_t)(255 * (t - 0.6f) / 0.4f));
}
static void draw_gauge(ax_t *u, int fi, float thr, float gv, float gpk) {
    f3cv_t *c = &u->g;
    for (int i = 0; i < c->w * c->h; i++) {
        const uint8_t *m = g_map[fi][i];
        if (!m[0]) {
            c->b[i] = AX_BG;
            continue;
        }
        const int k = m[0] & 3;
        const float t = m[2] / 255.0f;
        lv_color_t col;
        if (k == 1)
            col = (m[0] & 0x80) ? AX_BG : (thr > 0.005f && t <= thr) ? thr_col(t) : AX_TRK;
        else
            col = (m[0] & 0x80) ? AX_BG : (gv > 0.005f && t <= gv) ? g_col(t) : (gpk > 0.01f && fabsf(t - gpk) < 0.03f) ? AX_INK : AX_TRK;
        c->b[i] = lv_color_mix(col, AX_BG, m[1]);
    }
    lv_obj_invalidate(u->cg);
}
// history line (and optional fill) from a ring of n samples, newest last
static void hist_line(f3cv_t *c, const float *v, int n, float lo, float hi, lv_color_t col, bool area, float s) {
    float px = 0, py = 0;
    for (int i = 0; i < n; i++) {
        const float x = (float)i * (c->w - 1) / (n - 1), y = (c->h - 2) - clampf((v[i] - lo) / (hi - lo)) * (c->h - 3) + 1;
        if (area)
            for (int yy = (int)y; yy < c->h; yy++)
                for (int xx = (int)x; xx < (int)(x + (float)(c->w) / (n - 1)) + 1 && xx < c->w; xx++)
                    c->b[yy * c->w + xx] = lv_color_mix(col, AX_BG, 46);
        if (i)
            f3_line(c, px, py, x, y, 0.8f * s, col);
        px = x, py = y;
    }
}
static void dashed(f3cv_t *c, int y, lv_color_t col) {
    if (y < 0 || y >= c->h)
        return;
    for (int x = 0; x < c->w; x += 5)
        for (int k = 0; k < 2 && x + k < c->w; k++)
            c->b[y * c->w + x + k] = col;
}
static void hist_bars(f3cv_t *c, const float *v, int n, float hi, const float *lim, const lv_color_t *cols, float s) {
    f3_clear(c, AX_BG);
    const float bw = (float)c->w / n;
    for (int i = 0; i < n; i++) {
        const int hh = (int)lrintf(clampf(v[i] / hi) * c->h);
        const lv_color_t col = v[i] > lim[1] ? cols[2] : v[i] > lim[0] ? cols[1] : cols[0];
        const int x0 = (int)(i * bw), x1 = (int)(i * bw + bw * 0.74f);
        for (int y = c->h - hh; y < c->h; y++)
            for (int x = x0; x <= x1 && x < c->w; x++)
                c->b[y * c->w + x] = col;
    }
    (void)s;
}

void fr0g_apex_create(uint8_t fhd, lv_obj_t *parent) {
    ax_t *u = &A[fhd];
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
#define F(a, b) (fhd ? &b : &a)
    u->s = s;
    u->SW = fhd ? 1920 : 1280, u->SH = fhd ? 1080 : 720, u->BAR = S(160);
    const lv_font_t *lb = F(fr0g_tbl_10, fr0g_tbl_15), *t11 = F(fr0g_tb_11, fr0g_tb_16), *t12 = F(fr0g_tb_12, fr0g_tb_18),
                    *t13 = F(fr0g_tb_13, fr0g_tb_20), *i16 = F(fr0g_tbi_16, fr0g_tbi_24), *i20 = F(fr0g_tbi_20, fr0g_tbi_30),
                    *i26 = F(fr0g_tbi_26, fr0g_tbi_39), *i34 = F(fr0g_tbi_34, fr0g_tbi_51), *i46 = F(fr0g_tbi_46, fr0g_tbi_69);
    const int x0 = S(12), iw = u->BAR - 2 * x0, xR = u->SW - u->BAR;
    u->IW = iw;
    u->root = box(parent);
    lv_obj_set_size(u->root, u->SW, u->SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, u->BAR, u->SH, AX_BG), *Rb = fill(R, xR, 0, u->BAR, u->SH, AX_BG);
    fill(R, u->BAR - 1, 0, 1, u->SH, AX_LINE), fill(R, xR, 0, 1, u->SH, AX_LINE);
    gauge_map(fhd, s);   // the gauge sits under the left bar's text
    u->cg = canvas(L, &u->g, b_g[fhd], S(GX), S(GY), S(GW), S(GH));
    lv_obj_t *Lc = box(L), *Rc = box(Rb);
    lv_obj_set_pos(Lc, x0, 0), lv_obj_set_size(Lc, iw, u->SH);
    lv_obj_set_pos(Rc, x0, 0), lv_obj_set_size(Rc, iw, u->SH);

    // ---- left: power
    u->name = txt(Lc, i34, AX_INK, 0, S(4), "");
    flashbar(Lc, S(64), S(22), S(22), S(6), AX_RED);
    u->model = txt(Lc, lb, AX_DIM, 0, S(46), "");
    fill(L, S(133), S(64), S(17), 1, AX_DIM), fill(L, S(133), S(300), S(17), 1, AX_DIM);
    txt(Lc, lb, AX_DIM, 0, S(98), "THR");
    u->thr = txt(Lc, i34, AX_INK, 0, S(108), "");
    u->thr_p = txt(Lc, i16, AX_INK, 0, S(124), "%");
    txt(Lc, lb, AX_PUR, 0, S(166), "G-FORCE");
    u->rpm = txt(Lc, i26, AX_INK, 0, S(176), "");
    u->rpm_k = txt(Lc, i16, AX_INK, 0, S(184), "G");
    // big left gimbal
    const gimbal_style_t GS = {AX_BG, lv_color_hex(0x14161B), AX_LINE, AX_DIM, AX_INK, AX_RED, AX_RED, AX_CYA, false};
    for (int k = 0; k < 2; k++) {
        u->slotL[k] = box(Lc), u->slotR[k] = box(Rc);
        lv_obj_set_size(u->slotL[k], iw, S(172)), lv_obj_set_pos(u->slotL[k], 0, S(316));
        lv_obj_set_size(u->slotR[k], iw, S(172)), lv_obj_set_pos(u->slotR[k], 0, S(334));
    }
    // HDZero: one big stick per side
    txt(u->slotL[0], lb, AX_DIM, 0, 0, "STICK  THR / YAW");
    gimbal_make(&u->gm[0], u->slotL[0], b_gm[fhd][0], b_gm_bg[fhd][0], 0, S(16), iw, 0, &GS, s);
    u->gv[0] = txt(u->slotL[0], t11, AX_INK, 0, S(16) + iw + S(2), "");
    // analog: both sticks small in one column, the 4-channel stick trace in the other
    txt(u->slotL[1], lb, AX_DIM, 0, 0, "STICKS");
    {
        const int sk = S(64);
        gimbal_make(&u->gs[0], u->slotL[1], b_gs[fhd][0], b_gs_bg[fhd][0], 0, S(16), sk, 0, &GS, s);
        gimbal_make(&u->gs[1], u->slotL[1], b_gs[fhd][1], b_gs_bg[fhd][1], iw - sk, S(16), sk, 1, &GS, s);
        txt(u->slotL[1], lb, AX_DIM, 0, S(16) + sk + S(3), "THR/YAW");
        lv_obj_t *r = txt(u->slotL[1], lb, AX_DIM, 0, 0, "ROLL/PIT");
        lv_obj_align(r, LV_ALIGN_TOP_RIGHT, 0, S(16) + sk + S(3));
    }
    txt(Lc, lb, AX_DIM, 0, S(490), "MOTORS  k rpm");
    for (int k = 0; k < 4; k++) {
        for (int j = 0; j < 14; j++)
            u->mseg[k][j] = fill(Lc, S(k * 35), S(506 + 52 - j * 4), S(28), S(3), AX_LINE);
        u->motv[k] = txt(Lc, t11, AX_INK, S(k * 35 + 1), S(562), "");
    }
    txt(Lc, lb, AX_DIM, 0, S(588), "G TRACE");
    u->gval = rtxt(Lc, i16, AX_INK, S(582));
    u->gpk = txt(Lc, lb, AX_PUR, S(60), S(588), "");
    u->chg = canvas(Lc, &u->hg, b_hg[fhd], 0, S(606), iw, S(62));
    u->ctr = NULL;
    u->gch = txt(Lc, t11, AX_DIM, 0, S(678), "");
    u->grec = rtxt(Lc, t11, AX_RED, S(678));
    u->gbat = txt(Lc, t11, AX_DIM, 0, S(694), "");
    u->gclk = rtxt(Lc, t11, AX_DIM, S(694));

    // ---- right: systems
    txt(Rc, lb, AX_DIM, 0, S(10), "FLIGHT");
    u->tim = txt(Rc, i34, AX_INK, 0, S(18), "");
    u->tim_t = txt(Rc, i20, AX_DIM, 0, S(30), "");
    for (int i = 0; i < 2; i++) {
        u->chip[i] = fill(Rc, i ? S(58) : 0, S(64), i ? S(40) : S(52), S(16), AX_INK);
        u->chip_t[i] = txt(u->chip[i], t11, AX_BG, 0, 0, "");
    }
    txt(Rc, lb, AX_DIM, 0, S(98), "CELL");
    u->cell = rtxt(Rc, i26, AX_INK, S(88));
    u->low = txt(Rc, lb, AX_RED, S(34), S(98), "");
    u->ccell = canvas(Rc, &u->hcell, b_cell[fhd], 0, S(118), iw, S(28));
    txt(Rc, lb, AX_DIM, 0, S(158), "DRAW");
    u->draw = txt(Rc, i20, AX_INK, S(40), S(150), "");
    u->mah = rtxt(Rc, t11, AX_DIM, S(156));
    u->cdraw = canvas(Rc, &u->hdraw, b_draw[fhd], 0, S(176), iw, S(28));
    u->hdl = txt(Rc, lb, AX_DIM, 0, S(216), "HD LINK");
    u->hdv = rtxt(Rc, i16, AX_GRN, S(210));
    u->chd = canvas(Rc, &u->hhd, b_hd[fhd], 0, S(232), iw, S(22));
    txt(Rc, lb, AX_DIM, 0, S(264), "RC LINK");
    u->rcv = rtxt(Rc, t12, AX_INK, S(260));
    u->crc = canvas(Rc, &u->hrc, b_rc[fhd], 0, S(280), iw, S(20));
    u->vtx = txt(Rc, t12, AX_INK, 0, S(308), "");
    u->core = rtxt(Rc, t12, AX_INK, S(308));
    for (int i = 0; i < 4; i++)
        u->best_v[i] = NULL;
    // big right gimbal
    txt(u->slotR[0], lb, AX_DIM, 0, 0, "STICK  ROLL / PITCH");
    gimbal_make(&u->gm[1], u->slotR[0], b_gm[fhd][1], b_gm_bg[fhd][1], 0, S(16), iw, 1, &GS, s);
    u->gv[1] = txt(u->slotR[0], t11, AX_INK, 0, S(16) + iw + S(2), "");
    txt(u->slotR[1], lb, AX_DIM, 0, 0, "STICK TRACE  5 S");
    u->ctr2 = canvas(u->slotR[1], &u->tr2, b_tr2[fhd], 0, S(16), iw, iw);
    {
        static const char *CL[4] = {"THR", "ROLL", "PITCH", "YAW"};
        const lv_color_t CC[4] = {AX_INK, AX_CYA, AX_PUR, AX_GRN};
        for (int k = 0; k < 4; k++)
            txt(u->slotR[1], lb, CC[k], S(2), S(16) + k * iw / 4 + S(1), CL[k]);
    }
    txt(Rc, lb, AX_DIM, 0, S(512), "LOG");
    for (int i = 0; i < 4; i++) {
        u->logt[i] = txt(Rc, t12, AX_DIM, 0, S(528 + i * 19), "");
        u->loge[i] = txt(Rc, t12, AX_INK, S(32), S(528 + i * 19), "");
    }
    for (int i = 0; i < 4; i++) {
        u->spec_l[i] = txt(Rc, t11, AX_DIM, 0, S(646 + i * 16), "");
        u->spec_v[i] = rtxt(Rc, t11, AX_INK, S(646 + i * 16));
    }
    u->edge = fill(R, xR, 0, S(3), u->SH, AX_RED);
    for (int i = 0; i < 4; i++) {   // 0/1 left top/bottom, 2/3 right top/bottom
        u->hz[i] = canvas(R, &u->hzc[i], b_hz[fhd][i], i < 2 ? 0 : xR, (i & 1) ? u->SH - S(8) : 0, u->BAR, S(8));
        lv_obj_add_flag(u->hz[i], LV_OBJ_FLAG_HIDDEN);
    }
    u->cedge[0] = fill(R, u->BAR - S(3), 0, S(3), u->SH, AX_YEL);
    u->cedge[1] = fill(R, xR, 0, S(3), u->SH, AX_YEL);
    lv_obj_add_flag(u->cedge[0], LV_OBJ_FLAG_HIDDEN), lv_obj_add_flag(u->cedge[1], LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(u->edge, LV_OBJ_FLAG_HIDDEN);

    // ---- over the picture, text only
    const int vx = u->BAR + S(36);
    ot_make(&u->pop, R, i46, AX_INK, vx, S(26), S(2));
    {   // recovery splash: white text, green stripe, at the pop's spot
        const int vx2 = u->BAR + S(36);
        u->rec_bar = box(R);
        flashbar(u->rec_bar, 0, 0, S(28), S(5), AX_GRN);
        lv_obj_set_size(u->rec_bar, S(36), S(6));
        lv_obj_set_pos(u->rec_bar, vx2, S(26) + lv_font_get_line_height(i34) + S(10));
        lv_obj_add_flag(u->rec_bar, LV_OBJ_FLAG_HIDDEN);
        ot_make(&u->rec, R, i34, AX_INK, vx2, S(26), 0);
        ot_make(&u->rec_s, R, t13, AX_INK, vx2 + S(40), S(26) + lv_font_get_line_height(i34) + S(5), 0);
        ot_mode(&u->rec, OT_DECODE, AX_GRN), ot_mode(&u->rec_s, OT_TYPE, AX_GRN);
        ot_set(&u->rec, "RECOVERED"), ot_set(&u->rec_s, "BACK IN THE AIR");
        ot_hide(&u->rec, true), ot_hide(&u->rec_s, true);
    }
    u->pop_bar = box(R);
    flashbar(u->pop_bar, 0, 0, S(28), S(5), AX_RED);
    lv_obj_set_size(u->pop_bar, S(36), S(6));
    lv_obj_set_pos(u->pop_bar, vx, S(26) + lv_font_get_line_height(i46) + S(10));
    ot_make(&u->pop_s, R, i20, AX_INK, vx + S(40), S(26) + lv_font_get_line_height(i46) + S(2), S(1));
    ot_make(&u->card[0], R, i20, AX_INK, vx, u->SH - S(84), S(2));
    ot_make(&u->card[1], R, t13, AX_INK, vx, u->SH - S(58), S(1));
    ot_set(&u->card[0], "LIKE & SUBSCRIBE"), ot_set(&u->card[1], "youtube.com/@fr0gzerofpv");
    ot_make(&u->warn, R, i20, AX_YEL, vx, u->SH - S(130), S(2));
    alert_make(&u->al, R, i34, t13, vx, u->SH, s);
    const int rx = u->BAR + S(40);
    u->rc_bar = box(R);
    flashbar(u->rc_bar, 0, 0, S(22), S(6), AX_RED);
    lv_obj_set_size(u->rc_bar, S(30), S(6));
    lv_obj_set_pos(u->rc_bar, rx, S(104));
    lv_obj_add_flag(u->rc_bar, LV_OBJ_FLAG_HIDDEN);
    ot_make(&u->rc_h, R, i20, AX_INK, rx + S(36), S(92), S(1));
    ot_set(&u->rc_h, "SESSION REPORT");
    ot_make(&u->rc_t, R, F(fr0g_tbi_69, fr0g_tbi_69), AX_INK, rx, S(116), S(2));
    for (int i = 0; i < 6; i++) {
        const int cx = rx + (i % 3) * S(280), cy = S(220) + (i / 3) * S(86);
        ot_make(&u->rc_l[i], R, t13, AX_INK, cx, cy, S(1));
        ot_make(&u->rc_v[i], R, F(fr0g_tbi_39, fr0g_tbi_51), AX_INK, cx, cy + S(16), S(2));
    }
    ot_make(&u->rc_c, R, i20, AX_INK, rx, S(410), S(1));
    ot_make(&u->b_t, R, i34, AX_INK, rx, S(150), S(2));
    ot_make(&u->b_c, R, i20, AX_INK, rx, S(200), S(1));
    for (int i = 0; i < 4; i++) {
        ot_make(&u->b_l[i], R, i20, AX_INK, rx, S(246 + i * 32), S(1));
        ot_make(&u->b_v[i], R, i20, AX_INK, rx + S(260), S(246 + i * 32), S(1));
    }
    ot_make(&u->b_m, R, t13, AX_INK, rx, S(390), S(1));
    ot_set(&u->b_m, "Fly it. Break it. Fix it. Send it again.");
    ot_mode(&u->pop, OT_DECODE, AX_RED), ot_mode(&u->pop_s, OT_DECODE, AX_CYA);
    ot_mode(&u->card[0], OT_TYPE, AX_RED), ot_mode(&u->card[1], OT_TYPE, AX_YEL);
    ot_mode(&u->al.big, OT_DECODE, AX_YEL), ot_mode(&u->al.sub, OT_TYPE, AX_RED);
    ot_mode(&u->rc_h, OT_TYPE, AX_INK), ot_mode(&u->rc_t, OT_DECODE, AX_RED), ot_mode(&u->rc_c, OT_TYPE, AX_RED);
    for (int i = 0; i < 6; i++)
        ot_mode(&u->rc_l[i], OT_TYPE, AX_RED), ot_mode(&u->rc_v[i], OT_DECODE, AX_CYA);
    ot_mode(&u->b_t, OT_DECODE, AX_RED), ot_mode(&u->b_c, OT_TYPE, AX_CYA), ot_mode(&u->b_m, OT_TYPE, AX_RED);
    for (int i = 0; i < 4; i++)
        ot_mode(&u->b_l[i], OT_TYPE, AX_CYA), ot_mode(&u->b_v[i], OT_DECODE, AX_GRN);
    otxt_t *hide[] = {&u->card[0], &u->card[1], &u->warn, &u->rc_h, &u->rc_t, &u->rc_c, &u->pop, &u->pop_s};
    for (size_t i = 0; i < sizeof(hide) / sizeof(hide[0]); i++)
        ot_hide(hide[i], true);
    for (int i = 0; i < 6; i++)
        ot_hide(&u->rc_l[i], true), ot_hide(&u->rc_v[i], true);
    lv_obj_add_flag(u->pop_bar, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    a_made[fhd] = true;
#undef S
#undef F
}

static void push(float *v, int n, float x) {
    memmove(v, v + 1, sizeof(float) * (n - 1));
    v[n - 1] = x;
}

void fr0g_apex_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (a_made[f])
            set_hidden(A[f].root, !show);
    if (!show)
        return;
    const bool armed = D.flags & 1, air = D.flags & 32, flash = (ms / 250) % 2;
    static float thr_s = 0, rpm_s = 0, rfull = 45000, g_s = 1;
    thr_s += (D.thr - thr_s) * 0.35f;
    int mavg = 0;
    for (int k = 0; k < 4; k++)
        mavg += D.mot[k] / 4;
    rpm_s += (mavg - rpm_s) * 0.35f;
    g_s += (D.g10 / 10.0f - g_s) * 0.35f;
    if (mavg > rfull)
        rfull = mavg;

    // best this pack (resets when mAh goes back down: new pack)
    static int best_rpm = 0, best_da = 0, last_mah = 0, core_c = -1;
    if (D.mah + 20 < last_mah)
        best_rpm = best_da = 0;
    last_mah = D.mah;
    if (armed && mavg > best_rpm)
        best_rpm = mavg;
    if (armed && D.da > best_da)
        best_da = D.da;
    const int ct = core_temp(D.wtxt);
    if (ct >= 0)
        core_c = ct;

    // histories
    static uint32_t h8 = 0, h2 = 0;
    if (ms - h8 >= 125) {
        h8 = ms;
        push(h_g, HN, D.g10 / 10.0f), push(h_thr, HN, D.thr), push(h_rpm, HN, mavg), push(h_lq, HN, D.lq);
    }
    if (ms - h2 >= 500) {
        h2 = ms;
        push(h_cell, HN, D.cv / 100.0f);
        push(h_da, 24, D.da / 10.0f);
        memmove(h_hd, h_hd + 1, sizeof(int) * 25);
        h_hd[25] = FG.vlq;
    }
    static bool hist_init = false;
    if (!hist_init && D.cv > 0) {
        for (int i = 0; i < HN; i++)
            h_cell[i] = D.cv / 100.0f, h_lq[i] = D.lq;
        for (int i = 0; i < 26; i++)
            h_hd[i] = FG.vlq;
        hist_init = true;
    }
    static uint32_t draw_ms = 0;
    const bool redraw = ms - draw_ms >= 40;
    static uint32_t hist_ms = 0;
    const bool hist_due = redraw && ms - hist_ms >= 120;   // histories move slowly: redraw them at 8 Hz
    if (hist_due)
        hist_ms = ms;
    if (redraw)
        draw_ms = ms;

    // crash mode (Betaflight turtle) and the recovery: flipped over in crash mode, upright again, crash mode off,
    // then throttle up while armed = back in the air
    const bool crash = D.flags & 64;
    static int rst = 0;
    static uint32_t rst_ms = 0, rec_ms = 0;
    const bool inv = D.roll > 1100 || D.roll < -1100;
    if (rst == 0 && crash && inv)
        rst = 1, rst_ms = ms;
    else if (rst == 1 && !inv)
        rst = 2, rst_ms = ms;
    else if (rst == 2 && !crash && armed && D.thr > 25)
        rst = 0, rec_ms = ms;
    if (rst && ms - rst_ms > 60000)
        rst = 0;
    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;
    char nm[12], thr[8], rpm[12], mv[4][8], gv[12], gpk[16], tim[12], timt[6], cell[12], draw[12], mah[16], hdv[8], rcv[24], vtx[16], core[16];
    char best[4][16], gch[16];
    snprintf(nm, sizeof(nm), "%s", cn[0] ? cn : "?");
    snprintf(thr, sizeof(thr), "%d", (int)lrintf(thr_s));
    snprintf(rpm, sizeof(rpm), "%d.%d", (int)(g_s * 10 + 0.5f) / 10, (int)(g_s * 10 + 0.5f) % 10);
    static const int MORD[4] = {3, 1, 2, 0};
    for (int k = 0; k < 4; k++) {
        const int r = D.mot[MORD[k]];
        snprintf(mv[k], 8, "%d.%d", r / 1000, (r % 1000) / 100);
    }
    snprintf(gv, sizeof(gv), "%d.%d", D.g10 / 10, D.g10 % 10);
    snprintf(gpk, sizeof(gpk), "PK %d.%d", F3.peak_g10 / 10, F3.peak_g10 % 10);
    snprintf(tim, sizeof(tim), "%d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
    snprintf(timt, sizeof(timt), ".%d", D.tenths % 10);
    snprintf(cell, sizeof(cell), "%d.%02dV", D.cv / 100, D.cv % 100);
    snprintf(draw, sizeof(draw), "%d.%dA", D.da / 10, D.da % 10);
    snprintf(mah, sizeof(mah), "%dmAh", D.mah);
    const bool an = D.analog;
    if (an)
        snprintf(hdv, sizeof(hdv), "%s", FG.ch);
    else if (FG.vlq >= 0)
        snprintf(hdv, sizeof(hdv), "%d/8", FG.vlq);
    else
        snprintf(hdv, sizeof(hdv), "--");
    if (D.rssi_dbm)
        snprintf(rcv, sizeof(rcv), "%d LQ  %ddBm", D.lq, D.rssi_dbm);
    else
        snprintf(rcv, sizeof(rcv), "%d LQ", D.lq);
    if (an)
        snprintf(vtx, sizeof(vtx), "VTX ANALOG");
    else if (FG.vtx_temp > 0)
        snprintf(vtx, sizeof(vtx), "VTX %d/8", FG.vtx_temp);
    else
        snprintf(vtx, sizeof(vtx), "VTX --");
    if (D.temp_c > 0)
        core_c = D.temp_c;
    if (core_c >= 0)
        snprintf(core, sizeof(core), "FC %dC", core_c);
    else
        snprintf(core, sizeof(core), "FC --C");
    snprintf(best[0], 16, "%d.%d", F3.peak_g10 / 10, F3.peak_g10 % 10);
    snprintf(best[1], 16, "%d.%dk", best_rpm / 1000, (best_rpm % 1000) / 100);
    if (F3.spin > 0)
        snprintf(best[2], 16, "%d/S", F3.spin);
    else
        snprintf(best[2], 16, "--");
    snprintf(best[3], 16, "%d.%dA", best_da / 10, best_da % 10);
    snprintf(gch, sizeof(gch), "%s %s", FG.ch, an ? "ANALOG" : "HDZ");
    const int lbat = fr0g_low_batt();
    const bool blink = fr0g_low_blink(ms);
    const lv_color_t ccol = lbat ? AX_RED : fr0g_batt_col(AX_INK, ms);
    const lv_opa_t eopa = (lv_opa_t)(lbat == 2 ? (blink ? 255 : 60) : 60 + 195 * (0.5f + 0.5f * sinf(ms * 0.0126f)));
    const char *sl[8], *sv[8];
    const int sn = fr0g_specs(cn, sl, sv, 4);

    const uint32_t pa = ms - F3.pop_ms;
    const lv_opa_t popa = F3.pop_seq == 0 ? 0 : pa < 2500 ? 255 : pa < 3000 ? (lv_opa_t)(255 * (3000 - pa) / 500) : 0;
    char pop[40];
    snprintf(pop, sizeof(pop), "%s%s%s", F3.pop1, F3.pop2[0] ? " " : "", F3.pop2);
    const bool cshow = card_t >= 0 && card_t < 8000 && !F3.recap;
    const bool rc = F3.recap, bt = BOOT.show && !rc;
    char rct[32];
    snprintf(rct, sizeof(rct), "%s", F3.rc_n > 0 ? F3.rc_v[0] : "--");
    char *sp = strstr(rct, " PB");
    if (sp)
        *sp = '\0';

    for (int f = 0; f < 2; f++) {
        if (!a_made[f])
            continue;
        ax_t *u = &A[f];
        if (lv_obj_has_flag(lv_obj_get_parent(u->root), LV_OBJ_FLAG_HIDDEN) && a_made[!f])
            continue;   // only the resolution on screen does the work (halves the drawing)
        const float s = u->s;
        set_txt(u->name, nm);
        set_txt(u->model, fr0g_model(cn, an));
        set_hidden(u->slotL[0], an), set_hidden(u->slotR[0], an);
        set_hidden(u->slotL[1], !an), set_hidden(u->slotR[1], !an);
        set_hidden(u->chd, an);
        set_txt(u->hdl, an ? "VIDEO  ANALOG" : "HD LINK");
        if (set_txt(u->thr, thr)) {
            lv_obj_update_layout(u->thr);
            lv_obj_set_x(u->thr_p, lv_obj_get_width(u->thr) + (int)(2 * s));
        }
        if (set_txt(u->rpm, rpm)) {
            lv_obj_update_layout(u->rpm);
            lv_obj_set_x(u->rpm_k, lv_obj_get_width(u->rpm) + (int)(2 * s));
        }
        for (int k = 0; k < 4; k++) {
            const int r = D.mot[MORD[k]];
            const int on = (int)lrintf(14 * clampf(r / rfull));
            const bool lag = armed && mavg > 3000 && r < mavg * 85 / 100;
            for (int j = 0; j < 14; j++)
                set_bg(u->mseg[k][j], j < on ? (j < 8 ? AX_GRN : j < 11 ? AX_YEL : AX_RED) : AX_LINE);
            set_txt(u->motv[k], mv[k]);
            set_tc(u->motv[k], lag ? AX_YEL : AX_INK);
        }
        set_txt(u->gval, gv);
        set_txt(u->gpk, F3.peak_g10 > 10 ? gpk : "");
        set_txt(u->gch, gch);
        set_txt(u->grec, FG.nosd ? "NO SD" : FG.rec ? "REC" : "");
        set_tc(u->grec, FG.nosd ? AX_YEL : AX_RED);
        set_txt(u->gbat, FG.gbat);
        set_tc(u->gbat, FG.gbat_low && flash ? AX_RED : AX_DIM);
        set_txt(u->gclk, FG.clock);

        if (set_txt(u->tim, tim)) {
            lv_obj_update_layout(u->tim);
            lv_obj_set_x(u->tim_t, lv_obj_get_width(u->tim) + (int)(1 * s));
        }
        set_txt(u->tim_t, timt);
        const char *mode = (D.flags & 8) ? "ANGLE" : (D.flags & 16) ? "HORZ" : "ACRO";
        set_txt(u->chip_t[0], crash ? "CRASH" : armed ? mode : "SAFE");
        lv_obj_center(u->chip_t[0]);
        set_bg(u->chip[0], crash ? AX_YEL : armed ? AX_INK : AX_RED);
        // crash mode: hazard bands crawl, inner edges glow amber
        for (int i = 0; i < 4; i++) {
            set_hidden(u->hz[i], !crash);
            if (crash && redraw) {
                f3cv_t *c = &u->hzc[i];
                const int ph = (int)(ms / 40) % (int)(16 * s), w = (int)(8 * s);
                for (int y = 0; y < c->h; y++)
                    for (int x = 0; x < c->w; x++)
                        c->b[y * c->w + x] = (((x + y + ph) / w) & 1) ? AX_YEL : AX_BG;
                lv_obj_invalidate(u->hz[i]);
            }
        }
        for (int i = 0; i < 2; i++) {
            set_hidden(u->cedge[i], !crash);
            if (crash)
                lv_obj_set_style_bg_opa(u->cedge[i], (lv_opa_t)(90 + 165 * (0.5f + 0.5f * sinf(ms * 0.006f))), 0);
        }
        set_txt(u->chip_t[1], "AIR");
        lv_obj_center(u->chip_t[1]);
        set_bg(u->chip[1], air ? AX_GRN : AX_LINE);
        set_tc(u->chip_t[1], air ? AX_BG : AX_DIM);
        set_txt(u->cell, cell);
        set_tc(u->cell, ccol);
        set_opa(u->cell, 255);
        set_txt(u->low, "");
        set_hidden(u->edge, !lbat);
        if (lbat)
            lv_obj_set_style_bg_opa(u->edge, eopa, 0);
        set_txt(u->draw, draw);
        set_txt(u->mah, mah);
        set_txt(u->hdv, hdv);
        set_tc(u->hdv, an ? AX_INK : FG.vlq >= 7 ? AX_GRN : FG.vlq >= 5 ? AX_YEL : AX_RED);
        set_txt(u->rcv, rcv);
        set_tc(u->rcv, D.lq < 70 ? AX_YEL : AX_INK);
        set_txt(u->vtx, vtx);
        set_tc(u->vtx, FG.vtx_temp >= 7 ? AX_RED : FG.vtx_temp >= 5 ? AX_YEL : AX_INK);
        set_txt(u->core, core);
        set_tc(u->core, core_c > 80 ? AX_RED : AX_INK);
        const lv_color_t BC[4] = {AX_PUR, AX_GRN, AX_INK, AX_YEL};
        for (int i = 0; i < 4; i++) {
            set_txt(u->best_v[i], best[i]);
            set_tc(u->best_v[i], BC[i]);
        }
        for (int i = 0; i < 4; i++) {
            const bool on = i < n_ev && ms - EV[i].born < 60000;
            char t[12];
            snprintf(t, sizeof(t), "%d:%02d", EV[i].tenths / 600, (EV[i].tenths / 10) % 60);
            set_txt(u->logt[i], on ? t : "");
            set_txt(u->loge[i], on ? EV[i].e : "");
            set_tc(u->loge[i], i == 0 ? AX_INK : AX_DIM);
        }
        for (int i = 0; i < 4; i++) {
            set_txt(u->spec_l[i], i < sn ? sl[i] : "");
            set_txt(u->spec_v[i], i < sn ? sv[i] : "");
        }
        if (an) {
            gimbal_draw(&u->gs[0]), gimbal_draw(&u->gs[1]);
        } else
            gimbal_draw(&u->gm[0]), gimbal_draw(&u->gm[1]);
        if (an && redraw) {
            f3cv_t *c = &u->tr2;
            f3_clear(c, AX_BG);
            const int lane = c->h / 4, ch[4] = {1, 2, 3, 0};
            const lv_color_t CC[4] = {AX_INK, AX_CYA, AX_PUR, AX_GRN};
            for (int k = 0; k < 4; k++) {
                dashed(c, k * lane + lane / 2, AX_LINE);
                if (F3.sticks)
                    f3_trace(c, ch[k], 0, k * lane + (int)(4 * s), c->w, lane - (int)(8 * s), CC[k], 0.9f * s);
            }
            lv_obj_invalidate(u->ctr2);
        }
        {
            char t[32];
            snprintf(t, sizeof(t), "THR %3d   YAW %+4d", (int)lrintf((fr0g_gimbal_y(0) + 1) * 50), (int)lrintf(fr0g_gimbal_x(0) * 100));
            set_txt(u->gv[0], t);
            snprintf(t, sizeof(t), "ROL %+4d   PIT %+4d", (int)lrintf(fr0g_gimbal_x(1) * 100), (int)lrintf(fr0g_gimbal_y(1) * 100));
            set_txt(u->gv[1], t);
        }
        {
            const float gt = clampf(thr_s / 100.0f), gg = clampf(g_s / 5.0f), gp = clampf(F3.peak_g10 / 50.0f);
            if (fabsf(gt - u->last_thr) > 0.004f || fabsf(gg - u->last_g) > 0.004f || fabsf(gp - u->last_gp) > 0.004f) {
                u->last_thr = gt, u->last_g = gg, u->last_gp = gp;
                draw_gauge(u, f, gt, gg, gp);
            }
        }
        if (redraw && hist_due) {
            f3_clear(&u->hg, AX_BG);
            dashed(&u->hg, (int)(u->hg.h - 1 - (u->hg.h - 3) * 1.0f / 4), AX_LINE);
            hist_line(&u->hg, h_g, HN, 0, 4, AX_PUR, true, s);
            lv_obj_invalidate(u->chg);
            f3_clear(&u->hcell, AX_BG);
            dashed(&u->hcell, (int)((u->hcell.h - 2) - (3.50f - 3.4f) / 0.85f * (u->hcell.h - 3) + 1), AX_YEL);
            hist_line(&u->hcell, h_cell, HN, 3.4f, 4.25f, lbat ? AX_RED : AX_GRN, true, s);
            lv_obj_invalidate(u->ccell);
            static const float dl[2] = {15.0f, 20.0f};
            const lv_color_t dc[3] = {AX_CYA, AX_YEL, AX_RED};
            float dmax = 25;
            for (int i = 0; i < 24; i++)
                if (h_da[i] > dmax)
                    dmax = h_da[i];
            hist_bars(&u->hdraw, h_da, 24, dmax, dl, dc, s);
            lv_obj_invalidate(u->cdraw);
            float hd[26];
            for (int i = 0; i < 26; i++)
                hd[i] = h_hd[i] < 0 ? 0 : h_hd[i];
            static const float hl[2] = {4.5f, 6.5f};
            const lv_color_t hc[3] = {AX_RED, AX_YEL, AX_GRN};
            hist_bars(&u->hhd, hd, 26, 8, hl, hc, s);
            lv_obj_invalidate(u->chd);
            f3_clear(&u->hrc, AX_BG);
            hist_line(&u->hrc, h_lq, HN, 50, 100, AX_CYA, false, s);
            lv_obj_invalidate(u->crc);
        }

        ot_set(&u->pop, pop);
        ot_set(&u->pop_s, F3.pop3);
        if (u->pop_seen != (uint8_t)F3.pop_seq) {   // same trick twice still arrives again
            u->pop_seen = (uint8_t)F3.pop_seq;
            ot_replay(&u->pop), ot_delay(&u->pop_s, 160);
        }
        ot_col(&u->pop, AX_INK);
        ot_col(&u->pop_s, AX_INK);
        {   // the colour is in the stripe: purple for a personal best
            const lv_color_t pc = F3.pop_kind == F3_POP_PB ? AX_PUR : AX_RED;
            for (uint32_t i = 0; i < lv_obj_get_child_cnt(u->pop_bar); i++)
                set_bg(lv_obj_get_child(u->pop_bar, (int32_t)i), pc);
        }
        ot_opa(&u->pop, popa), ot_opa(&u->pop_s, popa);
        const bool ph = rc || bt || popa == 0;
        const bool rs_on = rec_ms && ms - rec_ms < 3200 && !rc && !bt;
        ot_hide(&u->pop, ph || rs_on), ot_hide(&u->pop_s, ph || rs_on);
        ot_hide(&u->rec, !rs_on), ot_hide(&u->rec_s, !rs_on);
        set_hidden(u->rec_bar, !rs_on);
        if (rs_on) {   // subtle: arrives, holds, fades
            const uint32_t a = ms - rec_ms;
            const lv_opa_t o = a < 2600 ? 255 : (lv_opa_t)(255 * (3200 - a) / 600);
            ot_opa(&u->rec, o), ot_opa(&u->rec_s, o);
        }
        set_hidden(u->pop_bar, ph);
        ot_hide(&u->card[0], !cshow || bt), ot_hide(&u->card[1], !cshow || bt);
        ot_hide(&u->warn, true);
        alert_tick(&u->al, ms, rc || bt, AX_RED, AX_YEL, AX_INK);
        ot_hide(&u->rc_h, !rc), ot_hide(&u->rc_t, !rc), ot_hide(&u->rc_c, !rc);
        set_hidden(u->rc_bar, !rc);
        if (rc) {
            ot_set(&u->rc_t, rct);
            ot_set(&u->rc_c, F3.rc_combo);
        }
        const bool rc_start = rc && !u->rc_was;
        u->rc_was = rc;
        for (int i = 0; i < 6; i++) {
            const int j = i + 1;
            const bool on = rc && j < F3.rc_n;
            ot_hide(&u->rc_l[i], !on), ot_hide(&u->rc_v[i], !on);
            if (on) {
                ot_set(&u->rc_l[i], F3.rc_l[j]);
                ot_set(&u->rc_v[i], F3.rc_v[j]);
                ot_col(&u->rc_v[i], AX_INK);
            }
        }
        if (rc_start) {   // the report builds up line by line
            ot_delay(&u->rc_h, 0), ot_delay(&u->rc_t, 250);
            for (int i = 0; i < 6; i++)
                ot_delay(&u->rc_l[i], 700 + i * 160), ot_delay(&u->rc_v[i], 760 + i * 160);
            ot_delay(&u->rc_c, 1800);
        }
        ot_hide(&u->b_t, !bt), ot_hide(&u->b_c, !bt), ot_hide(&u->b_m, !bt || BOOT.visible <= BOOT.n);
        for (int i = 0; i < 4; i++) {
            const bool on = bt && i < BOOT.n && BOOT.visible > i;
            ot_hide(&u->b_l[i], !on), ot_hide(&u->b_v[i], !on);
            if (on) {
                ot_set(&u->b_l[i], BOOT.line[i]);
                ot_set(&u->b_v[i], BOOT.val[i]);
                ot_col(&u->b_v[i], AX_INK);
            }
        }
        if (bt) {
            ot_set(&u->b_t, BOOT.title);
            ot_set(&u->b_c, BOOT.visible >= 0 ? BOOT.craft : "");
        }
    }
}
