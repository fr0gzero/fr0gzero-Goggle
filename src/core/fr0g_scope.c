/*
 * fr0gOS 3.1 "Scope" theme (Mark 4-1, analog, ELRS telemetry). 3.1: text-only pops/recap/card, flashing low battery, spec sheet, no signal bars.
 * A four-channel oscilloscope: the sticks are the signals. CH1 throttle (yellow), CH2 roll (cyan), CH3 pitch
 * (magenta), CH4 yaw (green) scroll across a graticule; each stick pair is an X-Y plot with phosphor persistence.
 * Readouts in white on black like a scope's measurement panel, RUN/STOP badge for armed/disarmed, tricks shown
 * as the trigger. The attitude trace brightens and leaves persistence while you rotate fast.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

LV_FONT_DECLARE(fr0g_dvb_13); LV_FONT_DECLARE(fr0g_dvb_20);
LV_FONT_DECLARE(fr0g_dvb_18); LV_FONT_DECLARE(fr0g_dvb_27);
LV_FONT_DECLARE(fr0g_dvb_32); LV_FONT_DECLARE(fr0g_dvb_48);
LV_FONT_DECLARE(fr0g_dv_12); LV_FONT_DECLARE(fr0g_dv_18);

#define SC_BG lv_color_hex(0x050808)
#define SC_GRID lv_color_hex(0x223030)
#define SC_GRID2 lv_color_hex(0x3A4C4C)
#define SC_INK lv_color_hex(0xE8F0F0)
#define SC_DIM lv_color_hex(0x7A8C8C)
#define SC_CH1 lv_color_hex(0xF2E14C)
#define SC_CH2 lv_color_hex(0x4CD9F2)
#define SC_CH3 lv_color_hex(0xF24CC8)
#define SC_CH4 lv_color_hex(0x6CF24C)
#define SC_RED lv_color_hex(0xFF3B3B)
#define SC_YEL lv_color_hex(0xFFD21F)

typedef struct {
    float s;
    int SW, SH, BAR, IW;
    lv_obj_t *root, *name, *run, *volt, *vbar_f, *low, *pace, *row_v[4], *edge;
    lv_obj_t *motv[4], *mot[4], *spec_l[8], *spec_v[8];
    lv_obj_t *gch, *grec, *gbat, *gclk;
    lv_obj_t *tim, *mode, *air, *thr, *log[4], *logv[4], *tricks;
    lv_obj_t *tr, *xy[2];
    f3cv_t ctr, cxy[2];
    alert_t al;
    gimbal_t gm[2];
    otxt_t pop, pop_s, card[2], rc_t, rc_l[8], rc_v[8], rc_c, b_t, b_c, b_l[4], b_v[4], b_m;
} sc_t;
static sc_t P[2];
static bool p_made[2];
static lv_color_t b_tr[2][204 * 240], b_xy[2][2][96 * 96], b_xy_bg[2][2][96 * 96];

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
static void set_w(lv_obj_t *o, int w) {
    if (o && lv_obj_get_width(o) != w)
        lv_obj_set_width(o, w < 0 ? 0 : w);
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
    f3_clear(c, SC_BG);
    return cv;
}
// dotted graticule: nx x ny divisions, centre lines brighter, minor ticks on them
static void graticule(f3cv_t *c, int nx, int ny) {
    f3_clear(c, SC_BG);
    for (int i = 0; i <= nx; i++) {
        const int x = i * (c->w - 1) / nx;
        for (int y = 0; y < c->h; y += 3)
            c->b[y * c->w + x] = (i == nx / 2) ? SC_GRID2 : SC_GRID;
    }
    for (int j = 0; j <= ny; j++) {
        const int y = j * (c->h - 1) / ny;
        for (int x = 0; x < c->w; x += 3)
            c->b[y * c->w + x] = (j == ny / 2) ? SC_GRID2 : SC_GRID;
    }
}

void fr0g_scope_create(uint8_t fhd, lv_obj_t *parent) {
    sc_t *u = &P[fhd];
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
    u->s = s;
    u->SW = fhd ? 1920 : 1280, u->SH = fhd ? 1080 : 720, u->BAR = S(160);
    const lv_font_t *fl = fhd ? &fr0g_dv_18 : &fr0g_dv_12, *fs = fhd ? &fr0g_dvb_20 : &fr0g_dvb_13,
                    *fm = fhd ? &fr0g_dvb_27 : &fr0g_dvb_18, *fb = fhd ? &fr0g_dvb_48 : &fr0g_dvb_32,
                    *fx = &fr0g_dvb_48;
    const int x0 = S(12), iw = u->BAR - 2 * x0, xR = u->SW - u->BAR;
    u->IW = iw;
    u->root = box(parent);
    lv_obj_set_size(u->root, u->SW, u->SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, u->BAR, u->SH, SC_BG), *Rb = fill(R, xR, 0, u->BAR, u->SH, SC_BG);
    lv_obj_t *Lc = box(L), *Rc = box(Rb);
    lv_obj_set_pos(Lc, x0, 0), lv_obj_set_size(Lc, iw, u->SH);
    lv_obj_set_pos(Rc, x0, 0), lv_obj_set_size(Rc, iw, u->SH);

    // ---- left: name + RUN, battery (flashes when low), measurements, motors, quad spec sheet, goggle
    u->name = txt(Lc, fm, SC_INK, 0, S(8), "");
    u->run = rtxt(Lc, fs, SC_CH4, S(12));
    txt(Lc, fl, SC_DIM, 0, S(38), "BATT  V/CELL");
    u->volt = txt(Lc, fx, SC_INK, 0, S(50), "");
    lv_obj_t *vb = fill(Lc, 0, S(106), iw, S(5), SC_GRID);
    u->vbar_f = fill(vb, 0, 0, 0, S(5), SC_INK);
    u->low = txt(Lc, fm, SC_RED, 0, S(116), "");
    u->pace = txt(Lc, fl, SC_DIM, 0, S(140), "");
    static const char *ROWL[4] = {"AMPS", "USED", "LINK", "PEAK G"};
    for (int i = 0; i < 4; i++) {
        txt(Lc, fl, SC_DIM, 0, S(162 + i * 17), ROWL[i]);
        u->row_v[i] = rtxt(Lc, fs, SC_INK, S(160 + i * 17));
    }
    fill(Lc, 0, S(234), iw, 1, SC_GRID2);
    txt(Lc, fl, SC_DIM, 0, S(240), "MOTORS  k rpm");
    for (int k = 0; k < 4; k++) {
        const int y = S(258 + k * 15);
        char d[2] = {(char)('1' + k), 0};
        txt(Lc, fl, SC_DIM, 0, y, d);
        fill(Lc, S(14), y + S(4), iw - S(58), S(6), SC_GRID);
        u->mot[k] = fill(Lc, S(14), y + S(4), 0, S(6), SC_CH4);
        u->motv[k] = rtxt(Lc, fl, SC_INK, y);
    }
    fill(Lc, 0, S(322), iw, 1, SC_GRID2);
    txt(Lc, fl, SC_DIM, 0, S(328), "QUAD");
    for (int i = 0; i < 8; i++) {
        u->spec_l[i] = txt(Lc, fl, SC_DIM, 0, S(345 + i * 15), "");
        u->spec_v[i] = rtxt(Lc, fl, SC_INK, S(345 + i * 15));
    }
    u->gch = txt(Lc, fl, SC_DIM, 0, S(676), "");
    u->grec = rtxt(Lc, fs, SC_RED, S(675));
    u->gbat = txt(Lc, fl, SC_DIM, 0, S(694), "");
    u->gclk = rtxt(Lc, fl, SC_DIM, S(694));
    u->edge = fill(R, u->BAR - S(3), 0, S(3), u->SH, SC_RED);
    lv_obj_add_flag(u->edge, LV_OBJ_FLAG_HIDDEN);

    // ---- right: time, 4-channel trace, mode, log, X-Y sticks
    txt(Rc, fl, SC_DIM, 0, S(8), "TIME");
    u->tim = txt(Rc, fb, SC_INK, 0, S(20), "");
    u->tr = canvas(Rc, &u->ctr, b_tr[fhd], 0, S(68), iw, S(160));
    static const char *CHL[4] = {"1 THR", "2 ROLL", "3 PITCH", "4 YAW"};
    const lv_color_t CHC[4] = {SC_CH1, SC_CH2, SC_CH3, SC_CH4};
    for (int k = 0; k < 4; k++)
        txt(Rc, fl, CHC[k], S(2), S(69 + k * 40), CHL[k]);
    txt(Rc, fl, SC_DIM, 0, S(232), "5 s / screen");
    fill(Rc, 0, S(252), iw, 1, SC_GRID2);
    u->mode = txt(Rc, fm, SC_INK, 0, S(258), "");
    u->air = rtxt(Rc, fs, SC_CH4, S(262));
    u->thr = txt(Rc, fs, SC_INK, 0, S(284), "");
    fill(Rc, 0, S(306), iw, 1, SC_GRID2);
    txt(Rc, fl, SC_DIM, 0, S(312), "LOG");
    for (int i = 0; i < 4; i++) {
        u->log[i] = txt(Rc, fl, SC_INK, 0, S(330 + i * 17), "");
        u->logv[i] = rtxt(Rc, fl, SC_DIM, S(330 + i * 17));
    }
    u->tricks = txt(Rc, fs, SC_DIM, 0, S(402), "");
    const int sk = S(64), sy = S(612);
    const gimbal_style_t GS0 = {SC_BG, lv_color_hex(0x16191D), SC_GRID, SC_GRID2, SC_CH1, SC_CH1, SC_CH1, SC_DIM, false};
    const gimbal_style_t GS1 = {SC_BG, lv_color_hex(0x16191D), SC_GRID, SC_GRID2, SC_CH2, SC_CH2, SC_CH2, SC_DIM, false};
    gimbal_make(&u->gm[0], Rc, b_xy[fhd][0], b_xy_bg[fhd][0], 0, sy, sk, 0, &GS0, s);
    gimbal_make(&u->gm[1], Rc, b_xy[fhd][1], b_xy_bg[fhd][1], iw - sk, sy, sk, 1, &GS1, s);
    u->xy[0] = u->xy[1] = NULL;
    txt(Rc, fl, SC_DIM, 0, sy + sk + S(4), "YAW/THR");
    rtxt(Rc, fl, SC_DIM, sy + sk + S(4));
    lv_label_set_text(lv_obj_get_child(Rc, lv_obj_get_child_cnt(Rc) - 1), "ROLL/PITCH");

    // ---- over the picture, text only: trick pop, like & subscribe, recap, boot
    const int vx = u->BAR + S(36);
    ot_make(&u->pop, R, fb, SC_INK, vx, S(30), S(2));
    ot_make(&u->pop_s, R, fm, SC_CH2, vx, S(30) + lv_font_get_line_height(fb) + S(2), S(1));
    ot_make(&u->card[0], R, fm, SC_INK, vx, u->SH - S(84), S(2));
    ot_make(&u->card[1], R, fs, SC_CH1, vx, u->SH - S(58), S(1));
    ot_set(&u->card[0], "LIKE & SUBSCRIBE"), ot_set(&u->card[1], "youtube.com/@fr0gzerofpv");
    alert_make(&u->al, R, fb, fs, vx, u->SH, s);
    ot_hide(&u->card[0], true), ot_hide(&u->card[1], true);
    const int rx = u->BAR + S(48);
    ot_make(&u->rc_t, R, fb, SC_CH2, rx, S(90), S(2));
    ot_set(&u->rc_t, "FLIGHT RECAP");
    for (int i = 0; i < 8; i++) {
        ot_make(&u->rc_l[i], R, fm, SC_INK, rx, S(152 + i * 44), S(1));
        ot_make(&u->rc_v[i], R, fb, SC_INK, rx + S(300), S(144 + i * 44), S(2));
    }
    ot_make(&u->rc_c, R, fm, SC_CH1, rx, S(152 + 7 * 44), S(1));
    ot_make(&u->b_t, R, fb, SC_INK, rx, S(150), S(2));
    ot_make(&u->b_c, R, fm, SC_CH2, rx, S(196), S(1));
    for (int i = 0; i < 4; i++) {
        ot_make(&u->b_l[i], R, fm, SC_INK, rx, S(244 + i * 32), S(1));
        ot_make(&u->b_v[i], R, fm, SC_INK, rx + S(260), S(244 + i * 32), S(1));
    }
    ot_make(&u->b_m, R, fs, SC_DIM, rx, S(390), S(1));
    ot_set(&u->b_m, "Fly it. Break it. Fix it. Send it again.");

    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    p_made[fhd] = true;
#undef S
}

static void draw_trace(sc_t *u) {
    f3cv_t *c = &u->ctr;
    graticule(c, 10, 8);
    const float s = u->s;
    const int lane = c->h / 4;
    const int ch[4] = {1, 2, 3, 0};
    const lv_color_t col[4] = {SC_CH1, SC_CH2, SC_CH3, SC_CH4};
    if (F3.sticks)
        for (int k = 0; k < 4; k++) {
            f3_trace(c, ch[k], 0, k * lane + (int)(4 * s), c->w, lane - (int)(8 * s), lv_color_mix(col[k], SC_BG, 90), 2.0f * s);   // glow
            f3_trace(c, ch[k], 0, k * lane + (int)(4 * s), c->w, lane - (int)(8 * s), col[k], 0.9f * s);
        }
    lv_obj_invalidate(u->tr);
}
__attribute__((unused)) static void draw_xy(sc_t *u, int k) {
    f3cv_t *c = &u->cxy[k];
    graticule(c, 4, 4);
    const lv_color_t col = k ? SC_CH2 : SC_CH1;
    if (F3.sticks) {
        f3_xy(c, k, lv_color_mix(col, SC_BG, 90), SC_BG, 4.5f * u->s, 30);   // glow
        f3_xy(c, k, col, SC_BG, 2.6f * u->s, 30);
    }
    lv_obj_invalidate(u->xy[k]);
}

static void ot_hide_all(sc_t *u, otxt_t *t, int n, bool h) {
    (void)u;
    for (int i = 0; i < n; i++)
        ot_hide(&t[i], h);
}

void fr0g_scope_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (p_made[f])
            set_hidden(P[f].root, !show);
    if (!show)
        return;
    const bool armed = D.flags & 1, air = D.flags & 32, flash = (ms / 250) % 2, fr = D.has_fr0g;
    static float thr_s = 0, mfull = 20000;
    thr_s += (D.thr - thr_s) * 0.3f;
    for (int i = 0; i < 4; i++)
        if (D.mot[i] > mfull)
            mfull = D.mot[i];
    static uint32_t draw_ms = 0;
    const bool redraw = ms - draw_ms >= 33;
    if (redraw)
        draw_ms = ms;
    const uint32_t pa = ms - F3.pop_ms;
    const lv_color_t pcol = F3.pop_kind == F3_POP_PB ? (flash ? SC_INK : SC_CH1) : (pa < 180 ? SC_CH2 : SC_INK);
    const lv_opa_t popa = F3.pop_seq == 0 ? 0 : pa < 2500 ? 255 : pa < 3000 ? (lv_opa_t)(255 * (3000 - pa) / 500) : 0;
    char pop[40];
    snprintf(pop, sizeof(pop), "%s%s%s", F3.pop1, F3.pop2[0] ? " " : "", F3.pop2);

    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;
    char nm[16], volt[12], rows[4][20], pace[24], tim[12], mode[12], thr[16], tricks[20], gch[16], mv[4][8];
    snprintf(nm, sizeof(nm), "MK%s", cn[0] ? cn : "?");
    snprintf(volt, sizeof(volt), "%d.%02d", D.cv / 100, D.cv % 100);
    snprintf(rows[0], 20, "%d.%d A", D.da / 10, D.da % 10);
    snprintf(rows[1], 20, "%d mAh", D.mah);
    snprintf(rows[2], 20, "%d LQ", D.lq);
    snprintf(rows[3], 20, "%d.%d", F3.peak_g10 / 10, F3.peak_g10 % 10);
    const int lb = fr0g_low_batt();
    const bool blink = fr0g_low_blink(ms);
    if (lb && F3.pace_s >= 0)
        snprintf(pace, sizeof(pace), "~%d:%02d to 3.30", F3.pace_s / 60, F3.pace_s % 60);
    else if (F3.pace_s >= 0)
        snprintf(pace, sizeof(pace), "~%d:%02d left", F3.pace_s / 60, F3.pace_s % 60);
    else
        pace[0] = '\0';
    // flight time: the FC's own timer from the fr0gOS packet, else timed on the goggle while armed
    static uint32_t arm_acc = 0, last_t = 0;
    if (armed && last_t && ms - last_t < 500)
        arm_acc += ms - last_t;
    last_t = ms;
    const int tenths = fr ? D.tenths : (int)(arm_acc / 100);
    snprintf(tim, sizeof(tim), "%d:%02d", tenths / 600, (tenths / 10) % 60);
    snprintf(mode, sizeof(mode), "%s", (D.flags & 8) ? "ANGLE" : (D.flags & 16) ? "HORIZON" : "ACRO");
    if (fr)
        snprintf(thr, sizeof(thr), "THR %d%%", (int)lrintf(thr_s));
    else
        snprintf(thr, sizeof(thr), "THR --");
    int mavg = 0;
    for (int k = 0; k < 4; k++)
        mavg += D.mot[k] / 4;
    snprintf(tricks, sizeof(tricks), "TRICKS %d", F3.tricks);
    snprintf(gch, sizeof(gch), "%s ANALOG", FG.ch);
    const lv_color_t vcol = lb ? SC_RED : fr0g_batt_col(SC_INK, ms);
    static const int MORD[4] = {3, 1, 2, 0};
    for (int k = 0; k < 4; k++) {
        const int r = D.mot[MORD[k]];
        snprintf(mv[k], 8, "%d.%d", r / 1000, (r % 1000) / 100);
    }
    const bool cshow = card_t >= 0 && card_t < 8000 && !F3.recap;
    const char *sl[8], *sv[8];
    const int sn = fr0g_specs(cn, sl, sv, 8);
    // red edge on the inner side of the left bar pulses with the battery blink
    const lv_opa_t eopa = (lv_opa_t)(lb == 2 ? (blink ? 255 : 60) : 60 + 195 * (0.5f + 0.5f * sinf(ms * 0.0126f)));

    for (int f = 0; f < 2; f++) {
        if (!p_made[f])
            continue;
        sc_t *u = &P[f];
        set_txt(u->name, nm);
        set_txt(u->run, armed ? "RUN" : "STOP");
        set_tc(u->run, armed ? SC_CH4 : SC_RED);
        set_txt(u->volt, volt);
        set_tc(u->volt, vcol);
        set_opa(u->volt, 255);
        set_w(u->vbar_f, (int)(u->IW * clampf((D.cv - 320) / 100.0f)));
        set_bg(u->vbar_f, vcol);
        set_txt(u->low, "");
        set_txt(u->pace, pace);
        set_tc(u->pace, lb ? lv_color_hex(0xFF8A80) : SC_DIM);
        set_hidden(u->edge, !lb);
        if (lb)
            lv_obj_set_style_bg_opa(u->edge, eopa, 0);
        for (int i = 0; i < 4; i++)
            set_txt(u->row_v[i], rows[i]);
        set_tc(u->row_v[2], D.lq < 70 ? SC_YEL : SC_INK);
        set_tc(u->row_v[3], SC_CH1);
        for (int k = 0; k < 4; k++) {
            const int r = D.mot[MORD[k]];
            const bool lag = armed && mavg > 3000 && r < mavg * 85 / 100;
            set_w(u->mot[k], fr ? (int)((u->IW - lrintf(58 * u->s)) * clampf(r / mfull)) : 0);
            set_bg(u->mot[k], lag ? SC_RED : SC_CH4);
            set_txt(u->motv[k], fr ? mv[k] : "--");
        }
        for (int i = 0; i < 8; i++) {
            set_txt(u->spec_l[i], i < sn ? sl[i] : "");
            set_txt(u->spec_v[i], i < sn ? sv[i] : "");
        }
        set_txt(u->gch, gch);
        set_txt(u->grec, FG.nosd ? "NO SD" : FG.rec ? "REC" : "");
        set_tc(u->grec, FG.nosd ? SC_YEL : SC_RED);
        set_txt(u->gbat, FG.gbat);
        set_tc(u->gbat, FG.gbat_low && flash ? SC_RED : SC_DIM);
        set_txt(u->gclk, FG.clock);

        set_txt(u->tim, tim);
        set_txt(u->mode, mode);
        set_txt(u->air, air ? "AIR ON" : "AIR OFF");
        set_tc(u->air, air ? SC_CH4 : SC_DIM);
        set_txt(u->thr, thr);
        for (int i = 0; i < 4; i++) {
            const bool on = i < n_ev && ms - EV[i].born < 30000;
            set_txt(u->log[i], on ? EV[i].e : "");
            set_txt(u->logv[i], on ? EV[i].v : "");
            set_tc(u->log[i], i == 0 ? SC_INK : SC_DIM);
        }
        set_txt(u->tricks, tricks);
        gimbal_draw(&u->gm[0]), gimbal_draw(&u->gm[1]);
        if (redraw) {
            draw_trace(u);
        }

        // pop over the video
        ot_set(&u->pop, pop);
        ot_set(&u->pop_s, F3.pop3);
        ot_col(&u->pop, pcol);
        ot_col(&u->pop_s, F3.pop_kind == F3_POP_PB ? SC_CH1 : SC_CH2);
        ot_opa(&u->pop, popa), ot_opa(&u->pop_s, popa);
        const bool rc = F3.recap, bt = BOOT.show && !rc;
        ot_hide(&u->pop, rc || bt || popa == 0), ot_hide(&u->pop_s, rc || bt || popa == 0);
        ot_hide(&u->card[0], !cshow || bt), ot_hide(&u->card[1], !cshow || bt);
        ot_hide(&u->rc_t, !rc);
        alert_tick(&u->al, ms, rc || bt, SC_RED, SC_YEL, SC_INK);
        for (int i = 0; i < 8; i++) {
            const bool on = rc && i < F3.rc_n && i < 6;
            ot_hide(&u->rc_l[i], !on), ot_hide(&u->rc_v[i], !on);
            if (on) {
                ot_set(&u->rc_l[i], F3.rc_l[i]);
                ot_set(&u->rc_v[i], F3.rc_v[i]);
                ot_col(&u->rc_v[i], strstr(F3.rc_v[i], "PB") ? (flash ? SC_CH1 : SC_INK) : SC_INK);
            }
        }
        ot_hide(&u->rc_c, !rc);
        if (rc)
            ot_set(&u->rc_c, F3.rc_combo);
        ot_hide(&u->b_t, !bt), ot_hide(&u->b_c, !bt), ot_hide(&u->b_m, !bt || BOOT.visible <= BOOT.n);
        for (int i = 0; i < 4; i++) {
            const bool on = bt && i < BOOT.n && BOOT.visible > i;
            ot_hide(&u->b_l[i], !on), ot_hide(&u->b_v[i], !on);
            if (on) {
                ot_set(&u->b_l[i], BOOT.line[i]);
                ot_set(&u->b_v[i], BOOT.val[i]);
                ot_col(&u->b_v[i], BOOT.ok[i] ? SC_CH4 : SC_YEL);
            }
        }
        if (bt) {
            ot_set(&u->b_t, BOOT.title);
            ot_set(&u->b_c, BOOT.visible >= 0 ? BOOT.craft : "");
        }
        (void)ot_hide_all;
    }
}
