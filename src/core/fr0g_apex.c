/*
 * fr0gOS 4.0 "Apex" theme, every quad. 5.2: high-fidelity pass - the throttle and G arcs are drawn from signed
 * distance fields (rounded LED segments, anti-aliased on every edge, brighter cores, a glow off lit segments),
 * each motor gets its own tach ring in the same LED language, history bars are sub-pixel LED columns.
 * F1 timing-screen look: carbon side bars, black italic numerals,
 * timing colours (purple = G / best, green = good, amber = caution, red = live / stop).
 *
 * 4.0 is the refinement pass. The rules it follows:
 *  - Motion only means change. Nothing moves unless the quad, the sticks or the data did, and every
 *    transition settles inside a quarter second (the goggle redraws the whole screen for any change, so an
 *    idle HUD on the bench is a still HUD).
 *  - Numbers keep still. Tabular digits sit in fixed slots; throttle shows its leading zeros dimmed instead of
 *    the % sign jumping about; slow values (flight time, cell, mAh, LQ, FC temp) roll their changed digits
 *    like an odometer, up when the digit grew and down when it fell; fast values (throttle, G, amps) are
 *    smoothed, never animated.
 *  - Colour is status, never decoration. Text over the video stays white; colour rides in solid stripes.
 *  - Physical things behave physically. Arc segments are LEDs: instant on, short afterglow off; the
 *    throttle keeps a falling peak-hold; props spin at a speed that follows their RPM, blur into discs when
 *    they work hard and coast to a stop after disarm. On connect the gauges sweep and the motors chirp in
 *    Betaflight order, the way a car cluster self-tests and the ESCs beep on power-up.
 * Left = power: throttle + G arcs with their readouts at the centre, stick, the four motors as a plan view
 * of the quad, G trace. Right = systems: flight time, mode, cell, draw, video link, RC link, temperatures,
 * stick, log, parts.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fr0g_hud_int.h"
#include "fr0g_race_ui.h"
#include "../ar/ar_share.h"   // AR_AIM_Y
#include "fr0g_reticle.h"   // 6.8: the centre reticle

LV_FONT_DECLARE(fr0g_tbi_16); LV_FONT_DECLARE(fr0g_tbi_20); LV_FONT_DECLARE(fr0g_tbi_24);
LV_FONT_DECLARE(fr0g_tbi_26); LV_FONT_DECLARE(fr0g_tbi_30); LV_FONT_DECLARE(fr0g_tbi_34);
LV_FONT_DECLARE(fr0g_tbi_39); LV_FONT_DECLARE(fr0g_tbi_46); LV_FONT_DECLARE(fr0g_tbi_51);
LV_FONT_DECLARE(fr0g_tbi_69);
LV_FONT_DECLARE(fr0g_tbl_10); LV_FONT_DECLARE(fr0g_tbl_15);
LV_FONT_DECLARE(fr0g_tb_11); LV_FONT_DECLARE(fr0g_tb_12); LV_FONT_DECLARE(fr0g_tb_13);
LV_FONT_DECLARE(fr0g_tb_16); LV_FONT_DECLARE(fr0g_tb_18); LV_FONT_DECLARE(fr0g_tb_20);

#define AX_LOG 6   // lines of the log
#define AX_BG lv_color_hex(0x0C0D10)
#define AX_PLATE lv_color_hex(0x131519)
#define AX_TRK lv_color_hex(0x1A1D23)
#define AX_LINE lv_color_hex(0x23262D)
#define AX_ZERO lv_color_hex(0x23262D)   // dimmed leading zeros
#define AX_INK lv_color_hex(0xF2F4F7)
#define AX_DIM lv_color_hex(0x7C8391)
#define AX_RED lv_color_hex(0xFF2A3A)
#define AX_GRN lv_color_hex(0x2FE28A)
#define AX_YEL lv_color_hex(0xFFD23F)
#define AX_PUR lv_color_hex(0xB05CFF)
#define AX_CYA lv_color_hex(0x35C6FF)
#define AX_ORG lv_color_hex(0xFF8A1F)
#define AX_CALM lv_color_hex(0x34C89A)   // disarmed: a calm sea green
#define ZERO_HEX "23262D"
#define DIM_HEX "7C8391"
#define UNIT_HEX "4A505C"   // units beside secondary values

// gauge canvas: covers both arcs; bar coords x 28..140, y 60..440 (720p units)
#define GX 40
#define GY 56
#define GW 96
#define GH 252
#define NT 26   // throttle LED segments
#define NG 22   // G LED segments
#define HN 48   // history samples
// motors plan view (left column coords, 720p units)
#define PV_Y 506
#define PV_H 78
#define ODO_MS 230

typedef struct {   // a number whose changed digits roll like an odometer
    lv_obj_t *box, *a[8], *b[8];
    const lv_font_t *f;
    char cur[9];
    int n, w, cy, ch, ovh, tw;   // glyphs, box width, label y in the box, clip height, italic overhang, text width
    uint32_t t0[8];
    int8_t dir[8];
    bool anim, right;
    lv_color_t col;
} odo_t;
typedef struct {   // a state chip: the new state wipes in from the left
    lv_obj_t *bg, *wipe, *t;
    int w;
    char next[10];
    lv_color_t nbg, ntc;
    uint32_t t0;
} chip_t;

typedef struct {
    float s;
    int SW, SH, BAR, IW;
    lv_obj_t *root, *name, *model, *tally, *thr, *thr_p, *gbig, *gbig_u;
    lv_obj_t *gval, *gpk, *gch, *grec, *gdot, *gbat, *gclk;
    lv_obj_t *quad_l;   // 6.7: the power cluster's QUAD label - says LAND NOW when the pack is done
    lv_obj_t *tim_l, *tim_t, *cell_u, *draw, *mah_u, *hdl, *hd2, *hdv, *hdv_u, *rc2, *rcv_u, *vtx_v, *core_u;
    lv_obj_t *logt[AX_LOG], *loge[AX_LOG], *log_tab, *spec_l[4], *spec_v[4], *scan[2];
    lv_obj_t *lnk_l[3], *lnk_v[3];   // 6.9: live radio link, between the log and the specs
    lv_obj_t *cg, *chg, *ccell, *cdraw, *chd, *crc, *crot, *rotv[4];
    odo_t tim, cell, mah, lq, core;
    chip_t chip[2], lamp;
    f3cv_t g, hg, hcell, hdraw, hhd, hrc, rot;
    alert_t al;
    gimbal_t gm[2], gs[2];
    lv_obj_t *dark[4];
    int rot_q[4];   // 7.4: how much of each motor's ring is lit, in steps
    lv_obj_t *gr_v[2][2], *gs_v[2][2], *slotL[2], *slotR[2], *ctr2;   // slot[0] HDZero, slot[1] analog
    int hdv_x[2];
    f3cv_t tr2;
    bool rc_was;
    lv_obj_t *cfg, *fg_l[16];
    int fg_n, fg_x[16], fg_vw, fg_shift;   // 4.7: the flight graph in the session report
    f3cv_t fg;
    uint32_t rc_ms0;
    float fg_p;
    float g_sig, rot_sig;
    lv_obj_t *rc_bar;
    uint8_t pop_seen;
    otxt_t pop, pop_s, rc_h, rc_t, rc_l[6], rc_v[6], rc_c;
    lv_obj_t *pop_bar;
    // state skins: crash mode = amber hazard stripes crawling round both bars (bands, inner and outer edges,
    // amber labels); disarmed = calm green bands and inner edges, drifting slowly. Recovery splash.
    lv_obj_t *hz[4], *col[4], *rec_bar;
    f3cv_t hzc[4], colc[4];
    int skin, skin_ph;
    lv_obj_t *labs[64];
    int nlab;
    otxt_t rec, rec_s;
    lv_obj_t *rise[16];   // STILL I RISE, one letter each
    int16_t rise_x[16];
    int rise_n, rise_y;
    // 4.1: boot console, like & subscribe card, quiet low battery
    dos_t dos;
    menu_ui_t menu;   // 7.1
    subcard_t card;
    otxt_t bat_big;
    odo_t bat_t;
    lv_obj_t *bat_pill, *bat_shine;   // the time left sits on a solid pill (dark digits), a light sweeps across it
    lv_obj_t *bat_bar, *cell_tab, *cell2;
    int bat_h;
    uint32_t bat_seen;
    lv_obj_t *gapf, *gapl;   // 4.5: right bar's reach over the video edge
    lv_obj_t *edgel;          // the left bar's edge line
    int gap_now;
    // 5.3 slick layer: state frame (crash / safe / arm), the island (pops), the battery capsule, the report
    lv_obj_t *wash[2], *rail_c[2], *rail_s[2], *rail_a[2], *spill[2], *glow_s[2], *glow_a[2], *band[4], *brk[4][2];
    lv_obj_t *bandg[4], *edge[2][4];   // 6.5: sharp hazard frames round the bars - [0] crash amber, [1] safe green
    int ew;
    int sp_w, gl_w, bd_h, brk_len, brk_th;
    lv_obj_t *isl, *isl_dot, *isl_t, *isl_v;
    int isl_h, isl_wf, isl_y;
    uint32_t isl_sw;
    lv_obj_t *bc, *bc_bo, *bc_bn, *bc_bf, *bc_t, *bc_v;
    int bc_h, bc_wf, bc_y, bc_fw;
    uint32_t bc_sw;
    lv_obj_t *rp, *rp_dot, *rp_h, *rp_q, *rp_div, *rp_tl, *rp_time, *rp_pb, *rp_pbt, *rp_al, *rp_av;
    lv_obj_t *rp_sl[5], *rp_sv[5], *rp_spb[5], *rp_rule[5], *rp_cl, *rp_cv, *rp_head;
    int rp_x, rp_y, rp_w, rp_hh, rp_tw, rp_ty, rp_sy, rp_cw;
    const lv_font_t *f_isl, *f_cap;
    // 5.4: every message glyphs in (the refined decode in fr0g_otxt.c)
    otxt_t bw_v;            // 5.6 cell readout
    lv_obj_t *bw_u, *bw_p[8], *bw_c;
    lv_obj_t *hb_tab, *hb_gl;   // 5.9 heartbeat on the CELL row
    int hb_y, hb_h;
    // 6.4 power cluster: quad draw/mAh, the quad's charge bar, and the radio's and goggle's rows
    lv_obj_t *pw_draw, *pw_trk, *pw_fil, *pw_ic[2], *pw_lab[2], *pw_pip[2][5], *pw_v[2], *pw_low[2], *pw_gl[2], *pw_tab[2];
    const lv_font_t *pw_fbig, *pw_fsmall;   // 6.9j: PLUG goes in the small font so it can't run into the pips
    int pw_gy[2], pw_gh;
    int bw_pw, bw_ph, bw_sl, bw_y, bw_uy;
    otxt_t isl_ot, isl_ov, bc_ot, bc_ov, rp_oh, rp_oq, rp_otl, rp_oal, rp_ocl, rp_osl[5];
    uint32_t isl_seen, bc_seen, rp_seen;
    lv_obj_t *race, *xhair;   // 5.4: a tiny dot at the centre of the picture
} ax_t;
static ax_t A[2];
static bool a_made[2];
#define FG_W 720
#define FG_LH 48    // one lane
#define FG_LS 78    // lane pitch (lane + its legend row)
#define FG_H (2 * FG_LS + FG_LH)
#define RP_GRAPH_Y 360   // 5.3: the report graph sits right under the stats
static lv_color_t b_fg[2][1080 * 312];
static lv_color_t b_g[2][168 * 570];
static lv_color_t b_gm[2][2][232 * 232], b_gm_bg[2][2][232 * 232], b_gs[2][2][117 * 117], b_gs_bg[2][2][117 * 117], b_tr2[2][204 * 204];
static lv_color_t b_hz[2][4][256 * 18], b_col[2][4][8 * 1080];
static lv_color_t b_hg[2][204 * 96], b_cell[2][204 * 54], b_draw[2][204 * 54], b_hd[2][204 * 45], b_rc[2][204 * 45];
static lv_color_t b_rot[2][204 * 120], b_rot_bg[2][204 * 120];

// histories
static float h_g[HN], h_thr[HN], h_lq[HN];   // 8 Hz
static uint8_t h_ev[HN];                      // 8 Hz: a pop landed in this sample (kind + 1), marked on the G trace
static float h_cell[HN];                      // 2 Hz
static float h_da[24];                        // 2 Hz
static int h_hd[26];                          // 2 Hz

// motors: plan view seen from above, nose up. FL FR RL RR = Betaflight motors 4 2 3 1. Props out (the whoop
// default): front left and rear right turn anticlockwise, front right and rear left clockwise.
typedef struct {
    float x, y;
    int dir;   // +1 clockwise on screen
} rgeo_t;
static const rgeo_t RG[4] = {{44, 20, -1}, {92, 20, 1}, {44, 58, 1}, {92, 58, -1}};   // 4.7 Bloom: discs inboard, numbers outboard
static const int MORD[4] = {3, 1, 2, 0};
static float rot_ang[4], rot_om[4], rot_f[4], rot_blip[4];
static bool rot_lag[4];

static float clampf(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float ease_out(float t) {
    t = clampf(t);
    return 1 - (1 - t) * (1 - t) * (1 - t);
}
static float ease_io(float t) {
    t = clampf(t);
    return t < 0.5f ? 4 * t * t * t : 1 - (-2 * t + 2) * (-2 * t + 2) * (-2 * t + 2) / 2;
}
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
static ax_t *mk;                // the bar being built: its grey section labels are collected for the skins
static const lv_font_t *mk_lb;
static lv_obj_t *txt(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y, const char *s) {
    lv_obj_t *l = lv_label_create(p);
    if (mk && f == mk_lb && c.full == AX_DIM.full && mk->nlab < 64)
        mk->labs[mk->nlab++] = l;
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, s ? s : "");
    lv_obj_set_pos(l, x, y);
    return l;
}
// label y that puts the text's baseline at y_base
static int by(const lv_font_t *f, int y_base) { return y_base - (f->line_height - f->base_line); }
// right-aligned text in a fixed slot ending at x_right: the right edge never moves
static lv_obj_t *rlab(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x_right, int y, int w) {
    lv_obj_t *l = txt(p, f, c, x_right - w, y, "");
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
    return l;
}
static int tw(const lv_font_t *f, const char *s) {
    int w = 0;
    for (; *s; s++)
        w += lv_font_get_glyph_width(f, (uint8_t)s[0], (uint8_t)s[1]);
    return w;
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
static void set_bgo(lv_obj_t *o, lv_opa_t a) {
    if (o && lv_obj_get_style_bg_opa(o, 0) != a)
        lv_obj_set_style_bg_opa(o, a, 0);
}
static void set_w(lv_obj_t *o, int w) {
    if (o && lv_obj_get_width(o) != w)
        lv_obj_set_width(o, w);
}
static void set_y(lv_obj_t *o, int y) {
    if (o && lv_obj_get_y(o) != y)
        lv_obj_set_y(o, y);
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
// red "flash": a slanted bar made of 1-px rows, in a container that clips it (so its width can sweep)
static lv_obj_t *flashbar(lv_obj_t *p, int x, int y, int w, int h, lv_color_t c) {
    lv_obj_t *b = box(p);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w + h / 2 + 1, h);
    for (int i = 0; i < h; i++)
        fill(b, (h - 1 - i) / 2, i, w, 1, c);
    return b;
}
static void bar_col(lv_obj_t *b, lv_color_t c) {
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(b); i++)
        set_bg(lv_obj_get_child(b, (int32_t)i), c);
}

// ---- odometer
static void odo_layout(odo_t *o) {
    int adv[8], tot = 0;
    for (int i = 0; i < o->n; i++)
        adv[i] = lv_font_get_glyph_width(o->f, (uint8_t)o->cur[i], (uint8_t)o->cur[i + 1]), tot += adv[i];
    o->tw = tot;
    int x = o->right ? o->w - o->ovh - tot : 0;
    for (int i = 0; i < 8; i++) {
        lv_obj_set_x(o->a[i], x), lv_obj_set_x(o->b[i], x);
        if (i < o->n)
            x += adv[i];
    }
}
// x, y_base: the box's left edge and the text baseline. right: the digits end at x_end (an italic's lean
// overhangs past it into the box); left: x_end is the box's right edge
static void odo_make(odo_t *o, lv_obj_t *p, const lv_font_t *f, lv_color_t col, int x, int y_base, int x_end, bool right, bool italic) {
    memset(o, 0, sizeof(*o));
    o->f = f, o->col = col, o->right = right;
    lv_font_glyph_dsc_t g;
    int top = f->line_height - f->base_line - 2;
    if (lv_font_get_glyph_dsc(f, &g, '8', 0))
        top = g.ofs_y + g.box_h;   // digit top above the baseline
    const int pad = 1 + f->line_height / 40;
    o->ovh = italic ? (int)lrintf(top * 0.22f) : 0;
    o->w = x_end - x + (right ? o->ovh : 0);
    o->ch = top + 2 * pad;
    o->box = box(p);
    lv_obj_set_pos(o->box, x, y_base - top - pad);
    lv_obj_set_size(o->box, o->w, o->ch);
    o->cy = top + pad - (f->line_height - f->base_line);
    for (int i = 0; i < 8; i++) {
        o->a[i] = txt(o->box, f, col, 0, o->cy, "");
        o->b[i] = txt(o->box, f, col, 0, o->cy, "");
        lv_obj_add_flag(o->a[i], LV_OBJ_FLAG_HIDDEN), lv_obj_add_flag(o->b[i], LV_OBJ_FLAG_HIDDEN);
    }
}
static void odo_tick(odo_t *o, uint32_t ms) {
    if (!o->anim)
        return;
    bool any = false;
    for (int i = 0; i < o->n; i++) {
        if (!o->t0[i])
            continue;
        const float p = (float)(ms - o->t0[i]) / ODO_MS;
        if (p >= 1) {
            lv_obj_set_y(o->a[i], o->cy);
            lv_obj_set_style_text_opa(o->a[i], LV_OPA_COVER, 0);
            lv_obj_add_flag(o->b[i], LV_OBJ_FLAG_HIDDEN);
            o->t0[i] = 0;
            continue;
        }
        const float e = ease_out(p);
        lv_obj_set_y(o->a[i], o->cy + (int)lrintf(o->dir[i] * o->ch * (1 - e)));
        lv_obj_set_y(o->b[i], o->cy - (int)lrintf(o->dir[i] * o->ch * e));
        lv_obj_set_style_text_opa(o->a[i], (lv_opa_t)(255 * (0.4f + 0.6f * e)), 0);
        lv_obj_set_style_text_opa(o->b[i], (lv_opa_t)(255 * (1 - e)), 0);
        any = true;
    }
    o->anim = any;
}
static void odo_set(odo_t *o, const char *s, uint32_t ms) {
    char t[9];
    snprintf(t, sizeof(t), "%s", s);
    const int n = (int)strlen(t);
    if (n == o->n && !strcmp(t, o->cur)) {
        odo_tick(o, ms);
        return;
    }
    bool same = n == o->n;
    for (int i = 0; same && i < n; i++) {
        const bool d1 = t[i] >= '0' && t[i] <= '9', d0 = o->cur[i] >= '0' && o->cur[i] <= '9';
        if (d1 != d0 || (!d1 && t[i] != o->cur[i]))
            same = false;
    }
    if (!same) {   // a new shape (9:59 -> 10:00, first value): lay it out again, no roll
        memcpy(o->cur, t, sizeof(t));
        o->n = n;
        for (int i = 0; i < 8; i++) {
            const char c[2] = {i < n ? t[i] : 0, 0};
            lv_label_set_text(o->a[i], c);
            lv_obj_set_y(o->a[i], o->cy);
            lv_obj_set_style_text_opa(o->a[i], LV_OPA_COVER, 0);
            set_hidden(o->a[i], i >= n);   // unused slots out of the render tree
            lv_obj_add_flag(o->b[i], LV_OBJ_FLAG_HIDDEN);
            o->t0[i] = 0;
        }
        o->anim = false;
        odo_layout(o);
        return;
    }
    for (int i = 0; i < n; i++) {
        if (t[i] == o->cur[i])
            continue;
        char c[2] = {o->cur[i], 0};
        lv_label_set_text(o->b[i], c);
        c[0] = t[i];
        lv_label_set_text(o->a[i], c);
        const int d = t[i] - o->cur[i];
        o->dir[i] = (int8_t)(((d > 0 && d < 6) || d <= -6) ? 1 : -1);   // a 9 -> 0 carry still rolls up
        o->t0[i] = ms ? ms : 1;
        lv_obj_clear_flag(o->b[i], LV_OBJ_FLAG_HIDDEN);
        o->anim = true;
    }
    memcpy(o->cur, t, sizeof(t));
    odo_tick(o, ms);
}
static void odo_col(odo_t *o, lv_color_t c) {
    if (o->col.full == c.full)
        return;
    o->col = c;
    for (int i = 0; i < 8; i++)
        lv_obj_set_style_text_color(o->a[i], c, 0), lv_obj_set_style_text_color(o->b[i], c, 0);
}

// ---- chips
static void chip_make(chip_t *c, lv_obj_t *p, int x, int y, int w, int h, const lv_font_t *f) {
    memset(c, 0, sizeof(*c));
    c->w = w;
    c->bg = fill(p, x, y, w, h, AX_TRK);
    c->wipe = fill(c->bg, 0, 0, 1, h, AX_TRK);
    // 5.2: the wipe's leading edge catches the light
    lv_obj_set_style_border_side(c->wipe, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_border_width(c->wipe, h > 30 ? 3 : 2, 0);
    lv_obj_set_style_border_color(c->wipe, AX_INK, 0);
    lv_obj_set_style_border_opa(c->wipe, LV_OPA_70, 0);
    lv_obj_add_flag(c->wipe, LV_OBJ_FLAG_HIDDEN);
    c->t = txt(c->bg, f, AX_DIM, 0, 0, "");
}
static void chip_set(chip_t *c, const char *s, lv_color_t bg, lv_color_t tc, uint32_t ms) {
    if (strcmp(s, c->next) || bg.full != c->nbg.full || tc.full != c->ntc.full) {
        const bool first = !c->next[0];
        snprintf(c->next, sizeof(c->next), "%s", s);
        c->nbg = bg, c->ntc = tc;
        if (first) {
            set_bg(c->bg, bg), set_tc(c->t, tc), set_txt(c->t, s), lv_obj_center(c->t);
            return;
        }
        c->t0 = ms ? ms : 1;
        set_bg(c->wipe, bg), set_w(c->wipe, 1), set_hidden(c->wipe, false);
    }
    if (!c->t0)
        return;
    const float p = (float)(ms - c->t0) / 170.0f;
    if (p >= 1) {
        set_bg(c->bg, c->nbg), set_hidden(c->wipe, true);
        c->t0 = 0;
    } else
        set_w(c->wipe, 1 + (int)lrintf((c->w - 1) * ease_out(p)));
    if (p >= 0.45f) {
        set_tc(c->t, c->ntc);
        if (set_txt(c->t, c->next))
            lv_obj_center(c->t);
    }
}

// ---- gauge: 5.2 high-fidelity LED arcs. Each pixel stores which segment it is nearest to and its signed
// distance to that segment's rounded rectangle (an SDF, in 1/16 px), plus where it sits across the segment. Drawing
// then shades analytically: crisp anti-aliased edges on every side (the gaps too), a lit LED brighter along its
// centre line, and a faint glow spilling onto the dark track around lit segments.
typedef struct {
    uint8_t k;     // 0 none, 1 throttle, 2 G, 3 scale tick
    uint8_t j;     // segment
    uint8_t t;     // position along the arc 0..255 (colour)
    int8_t v;      // across the segment, -127 inner edge .. 127 outer edge
    int16_t d;     // signed distance to the segment / tick edge, 1/16 px (negative inside)
} gpx_t;
static gpx_t g_map[2][168 * 570];
static float rrect_sdf(float u, float v, float hu, float hv, float rc) {
    const float qx = fabsf(u) - hu + rc, qy = fabsf(v) - hv + rc;
    const float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - rc;
}
static void gauge_map(int fi, float s) {
    const int w = (int)lrintf(GW * s), h = (int)lrintf(GH * s);
    const float CX = -100, CY = 182;
    static const float RR[2] = {220, 192}, HW[2] = {9, 4.5f}, NS[2] = {NT, NG}, RC[2] = {1.6f, 1.2f};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const float X = GX + (x + 0.5f) / s, Y = GY + (y + 0.5f) / s;   // 720p units
            const float r = hypotf(X - CX, Y - CY), a = atan2f(Y - CY, X - CX);
            gpx_t best = {0, 0, 0, 0, 32767};
            for (int k = 0; k < 2; k++) {
                const float am = asinf(118.0f / RR[k]), L = 2 * am * RR[k], Ls = L / NS[k];
                const float sl = (am - a) * r;   // arc length from the bottom end, measured at this radius
                int j = (int)floorf(sl / Ls * RR[k] / r);
                j = j < 0 ? 0 : j >= NS[k] ? (int)NS[k] - 1 : j;
                const float uc = (j + 0.5f) * Ls * r / RR[k];
                const float sd = rrect_sdf(sl - uc, r - RR[k], Ls * 0.5f * 0.74f * r / RR[k], HW[k], RC[k]) * s;   // px
                if (sd < 8 * s && sd * 16 < best.d) {
                    best.k = (uint8_t)(k + 1), best.j = (uint8_t)j, best.d = (int16_t)lrintf(sd * 16);
                    best.t = (uint8_t)lrintf(255 * clampf(((j + 0.5f) / NS[k])));
                    best.v = (int8_t)lrintf(127 * fmaxf(-1, fminf(1, (r - RR[k]) / HW[k])));
                }
            }
            // scale ticks: outside the throttle arc 0 / 25 / 50 / 75 / 100 %, inside the G arc each whole G
            {
                const float am0 = asinf(118.0f / 220), am1 = asinf(118.0f / 192);
                for (int q = 0; q <= 4; q++) {
                    const float ak = am0 - q * 0.5f * am0, len = q % 2 ? 2.6f : 5.0f;
                    const float sd = rrect_sdf((a - ak) * r, r - (231.0f + len * 0.5f), 0.55f, len * 0.5f, 0.5f) * s;
                    if (sd < 1.5f * s && sd * 16 < best.d && sd < 0.6f)
                        best.k = 3, best.d = (int16_t)lrintf(sd * 16), best.t = (uint8_t)(q % 2 ? 140 : 255);
                }
                for (int q = 1; q <= 4; q++) {   // G arc 0..5 G
                    const float ak = am1 - q / 5.0f * 2 * am1;
                    const float sd = rrect_sdf((a - ak) * r, r - (192 - 4.5f - 4.2f), 0.5f, 1.6f, 0.5f) * s;
                    if (sd < 1.5f * s && sd * 16 < best.d && sd < 0.6f)
                        best.k = 3, best.d = (int16_t)lrintf(sd * 16), best.t = 110;
                }
            }
            g_map[fi][y * w + x] = best;
        }
}
static lv_color_t thr_col(float t) {   // green -> yellow -> red along the arc
    return t < 0.6f ? lv_color_mix(AX_YEL, AX_GRN, (uint8_t)(255 * t / 0.6f)) : lv_color_mix(AX_RED, AX_YEL, (uint8_t)(255 * (t - 0.6f) / 0.4f));
}
static lv_color_t g_col(float t) {   // G arc: violet, hotter toward red at the top
    return t < 0.6f ? lv_color_mix(AX_PUR, lv_color_hex(0x6A5CFF), (uint8_t)(255 * t / 0.6f)) : lv_color_mix(AX_RED, AX_PUR, (uint8_t)(255 * (t - 0.6f) / 0.4f));
}
// LED state, shared by both resolutions: brightness per segment, white marker segment per arc (-1 none)
static float led_t[NT], led_g[NG];
static float led_hot[NT], thr_punch;   // 6.5: a segment flares white as it lights; a fast punch brightens the arc
static int pk_seg_t = -1, pk_seg_g = -1;
// 7.2: a pixel belongs to one segment, so when a segment changes only its own pixels are coloured again and sent to the screen.
// The gauge is 45 000 pixels at 720p, 95 000 at 1080p; a segment is a few hundred
typedef struct {
    int from, to;                    // its pixels, in g_order
    lv_area_t box;
    float lit;                       // how it looked when it was last drawn
    uint8_t hot;
    bool pk;
} gseg_t;
static gseg_t g_seg[2][2][NT];       // NT > NG
static uint32_t g_order[2][168 * 570];
static bool g_drawn[2];              // the background and the scale are on the canvas
static void gauge_lists(int fi, int w, int h) {
    int n = 0;
    for (int arc = 0; arc < 2; arc++)
        for (int j = 0; j < (arc ? NG : NT); j++) {
            gseg_t *g = &g_seg[fi][arc][j];
            *g = (gseg_t){.from = n, .box = {w, h, -1, -1}};
            for (int i = 0; i < w * h; i++)
                if (g_map[fi][i].k == arc + 1 && g_map[fi][i].j == j) {
                    const lv_coord_t x = (lv_coord_t)(i % w), y = (lv_coord_t)(i / w);
                    g_order[fi][n++] = (uint32_t)i;
                    g->box.x1 = x < g->box.x1 ? x : g->box.x1, g->box.x2 = x > g->box.x2 ? x : g->box.x2;
                    g->box.y1 = y < g->box.y1 ? y : g->box.y1, g->box.y2 = y > g->box.y2 ? y : g->box.y2;
                }
            g->to = n;
        }
}
static void draw_gauge(ax_t *u, int fi) {
    f3cv_t *c = &u->g;
    static float glow_lut[129];   // glow by distance outside a lit segment (1/16 px steps, 0..8 px)
    static bool lut_ok;
    static lv_color_t tcol[2][256];
    if (!lut_ok) {
        for (int i = 0; i <= 128; i++)
            glow_lut[i] = 0.30f * expf(-(i / 16.0f) / 2.0f);
        for (int i = 0; i < 256; i++)
            tcol[0][i] = thr_col(i / 255.0f), tcol[1][i] = g_col(i / 255.0f);
        lut_ok = true;
    }
    const float px = u->s >= 1.4f ? 1.0f : 0.75f;   // glow reach scales with the resolution
    const lv_color_t unlit = lv_color_hex(0x1C1F26), unlit_hi = lv_color_hex(0x262A33);
    const bool first = !g_drawn[fi];
    if (first) {
        g_drawn[fi] = true;
        gauge_lists(fi, c->w, c->h);
        for (int i = 0; i < c->w * c->h; i++) {
            const gpx_t *m = &g_map[fi][i];
            c->b[i] = m->k != 3 ? AX_BG : lv_color_mix(lv_color_mix(AX_INK, AX_DIM, m->t), AX_BG, (uint8_t)(255 * clampf(0.5f - m->d / 16.0f)));   // ticks
        }
        lv_obj_invalidate(u->cg);
    }
    for (int arc = 0; arc < 2; arc++)
        for (int j = 0; j < (arc ? NG : NT); j++) {
            gseg_t *g = &g_seg[fi][arc][j];
            const float lit = arc == 0 ? led_t[j] : led_g[j];
            const bool pk = j == (arc == 0 ? pk_seg_t : pk_seg_g);
            // 6.5: the leading segment flares as it lights; a punch lifts the whole arc
            const float flare = arc == 0 && !pk ? fminf(1, led_hot[j] * 0.85f + thr_punch * 0.35f) : 0;
            const uint8_t hot = flare > 0.01f ? (uint8_t)(255 * flare) : 0;
            if (g->from == g->to || (!first && lit == g->lit && pk == g->pk && (hot == g->hot || lit == 0)))
                continue;
            g->lit = lit, g->pk = pk, g->hot = hot;
            const lv_color_t on = pk ? AX_INK : lv_color_mix(AX_INK, tcol[arc][g_map[fi][g_order[fi][g->from]].t], hot);
            const bool shines = lit > 0.02f || pk, alight = pk || lit > 0.01f;
            const float L = pk ? 1 : lit;
            const lv_color_t rim = lv_color_mix(on, AX_BG, 170);
            for (int n = g->from; n < g->to; n++) {
                const gpx_t *m = &g_map[fi][g_order[fi][n]];
                const float d = m->d / 16.0f;
                lv_color_t out = AX_BG;
                if (d > 0 && shines) {   // glow on the track around a lit segment
                    const int di = (int)(d / px * 16);
                    if (di <= 128)
                        out = lv_color_mix(on, AX_BG, (uint8_t)(255 * glow_lut[di] * L));
                }
                const float cov = clampf(0.5f - d);
                if (cov > 0) {
                    const float vv = m->v / 127.0f, core = 1 - vv * vv;   // 1 on the centre line, 0 at the edges
                    lv_color_t body;
                    if (alight) {
                        body = lv_color_mix(AX_INK, on, (uint8_t)(255 * 0.30f * core * core));   // brighter core
                        body = lv_color_mix(body, rim, (uint8_t)(255 * (0.78f + 0.22f * core)));   // darker rims
                        body = lv_color_mix(body, unlit, (uint8_t)(255 * L));
                    } else   // unlit: a dark LED with a faint lit upper rim, like moulded plastic
                        body = lv_color_mix(unlit_hi, unlit, (uint8_t)(255 * clampf(vv * 1.4f - 0.3f)));
                    out = lv_color_mix(body, out, (uint8_t)(255 * cov));
                }
                c->b[g_order[fi][n]] = out;
            }
            lv_area_t at = g->box;
            lv_area_move(&at, u->cg->coords.x1, u->cg->coords.y1);
            lv_obj_invalidate_area(u->cg, &at);
        }
}

// ---- motors
// an arc of a ring from fraction f0 to f1 of a turn, starting at 12 o'clock and running the rotor's way
__attribute__((unused)) static void arc(f3cv_t *c, float cx, float cy, float r, float w, float f0, float f1, int dir, lv_color_t col, lv_color_t hot, float hot_from, float a) {
    if (f1 <= f0)
        return;
    const int x0 = (int)floorf(cx - r - w), x1 = (int)ceilf(cx + r + w), y0 = (int)floorf(cy - r - w), y1 = (int)ceilf(cy + r + w);
    for (int yy = y0; yy <= y1; yy++)
        for (int xx = x0; xx <= x1; xx++) {
            const float dx = xx + 0.5f - cx, dy = yy + 0.5f - cy, d = hypotf(dx, dy);
            const float cr = w * 0.5f + 0.5f - fabsf(d - r);
            if (cr <= 0)
                continue;
            float an = atan2f(dir * dx, -dy);
            if (an < 0)
                an += 6.2831853f;
            const float fr = an / 6.2831853f, ca = fminf(fr - f0, f1 - fr) * 6.2831853f * d + 0.5f;
            if (ca <= 0)
                continue;
            aa_px(c, xx, yy, fr >= hot_from ? hot : col, a * fminf(cr, 1) * fminf(ca, 1));
        }
}
// a three-blade prop, motion-blurred over the angle it swept during the frame (blur, radians): crisp blades
// at rest, spinning blades at idle, a translucent disc when the motor works hard
// dir: which way the blades are shaped (how the prop is mounted); spin: which way it is turning now
// 7.2: where each pixel sits on the disc never changes, so that part is worked out once
#define PROP_N 44
typedef struct {
    int16_t x, y;
    float w, th, ir;   // half the blade's angle here, the angle from its swept-back middle line, 1 / distance
} propx_t;
static propx_t prop_px[2][4][PROP_N * PROP_N];
static int prop_n[2][4];
static void prop_map(int fi, int k, float cx, float cy, float R, float hub, int dir) {
    const int x0 = (int)floorf(cx - R - 1), x1 = (int)ceilf(cx + R + 1), y0 = (int)floorf(cy - R - 1), y1 = (int)ceilf(cy + R + 1);
    int n = 0;
    for (int yy = y0; yy <= y1; yy++)
        for (int xx = x0; xx <= x1; xx++) {
            const float dx = xx + 0.5f - cx, dy = yy + 0.5f - cy, r = hypotf(dx, dy);
            if (r > R || r < hub * 0.8f || n == PROP_N * PROP_N)
                continue;
            const float rho = r / R;
            const float hc = R * (0.23f - 0.08f * rho) * sqrtf(fmaxf(0, 1 - rho * rho * rho * rho * rho * rho));   // half chord: fat, round tip
            prop_px[fi][k][n++] = (propx_t){(int16_t)xx, (int16_t)yy, fminf(hc / r, 1.0f), atan2f(dy, dx) + dir * 0.38f * rho * rho, 1.0f / r};   // tips swept back against the rotation
        }
    prop_n[fi][k] = n;
}
static void prop(f3cv_t *c, const propx_t *p, int n, float ang, float blur, int spin, lv_color_t col, float a) {
    const float turn = 6.2831853f, half = 3.1415927f;
    ang -= turn * floorf(ang / turn);
    for (; n--; p++) {
        const float D = blur > p->ir ? blur : p->ir, w = p->w;
        float cov = 0, d = p->th - ang;   // -10 .. 4
        for (int b = 0; b < 3; b++, d -= 2.0943951f) {
            float e = d;
            while (e < -half)
                e += turn;
            if (e >= half)
                e -= turn;
            e = spin < 0 ? -e : e;
            // share of the shutter, u in [0, D], during which the blade (half width w) covered this pixel
            const float lo = -w - e > 0 ? -w - e : 0, hi = w - e < D ? w - e : D;
            if (hi > lo)
                cov += hi - lo;
        }
        cov /= D;
        if (cov > 0.004f)
            aa_px(c, p->x, p->y, col, a * (cov > 1 ? 1 : cov));
    }
}
// 5.2 TACH RINGS: each motor's well is ringed by its own little rev counter in the same LED language as the
// throttle arc: a 300 degree track with its gap facing the stack, filling in the direction the prop turns, green
// to yellow to red, a soft glow off the lit part. The prop inside is a crisp three-blade that motion-blurs into a
// disc as it spins up. Yellow when a motor lags the others, amber in crash mode (props turning backwards).
#define BL_R 15.4f
#define TR_R 16.6f     // tach ring radius
#define TR_HW 1.35f    // tach ring half width
#define TR_SWEEP 5.2359878f   // 300 deg
static float ring_gap_ang(int k) {   // the gap faces the stack
    return atan2f(39 - RG[k].y, 68 - RG[k].x);
}
// signed distance to the ring arc (px) and the position along the sweep (0..1) for a pixel
static float ring_sdf(float dx, float dy, float R, float hw, float g0, int dir, float *pos) {
    const float r = hypotf(dx, dy);
    float rel = atan2f(dy, dx) - g0;
    rel -= 6.2831853f * floorf((rel + 3.1415927f) / 6.2831853f);   // -pi..pi
    rel *= (float)dir;
    const float half_gap = (6.2831853f - TR_SWEEP) / 2;
    float p = rel - half_gap;
    if (p < 0)
        p += 6.2831853f;
    *pos = p / TR_SWEEP;
    if (fabsf(rel) >= half_gap)
        return fabsf(r - R) - hw;
    // in the gap: distance to the nearer end cap
    const float ea = g0 + dir * (rel > 0 ? half_gap : -half_gap);
    const float ex = R * cosf(ea), ey = R * sinf(ea);
    *pos = rel > 0 ? 0 : 1;
    return hypotf(dx - ex, dy - ey) - hw;
}
// precomputed per motor: for each pixel round the ring, distance to the ring (1/16 px), position along the
// sweep (0..65535) and how central across the ring it is (0..255), so drawing per frame is table lookups
#define RM_N 72
typedef struct {
    int16_t d;
    uint16_t pos;
    uint8_t core;
} rmpx_t;
static rmpx_t rmap[2][4][RM_N * RM_N];
static int rm_x0[2][4], rm_y0[2][4], rm_w[2];
static void rotor_bg(ax_t *u, int fi) {   // frame, wells and the dark tach tracks: drawn once
    f3cv_t b = {b_rot_bg[fi], u->rot.w, u->rot.h};
    const float s = u->s, bx = 68 * s, by_ = 39 * s;
    f3_clear(&b, AX_BG);
    for (int k = 0; k < 4; k++) {
        aa_line(&b, bx, by_, RG[k].x * s, RG[k].y * s, 4.5f * s, AX_PLATE, 1);
        aa_line(&b, bx, by_, RG[k].x * s, RG[k].y * s, 0.8f * s, AX_LINE, 1);
    }
    for (int yy = (int)(by_ - 8 * s); yy <= (int)(by_ + 8 * s); yy++)   // the stack
        for (int xx = (int)(bx - 9 * s); xx <= (int)(bx + 9 * s); xx++) {
            const float qx = fmaxf(fabsf(xx + 0.5f - bx) - 5 * s, 0), qy = fmaxf(fabsf(yy + 0.5f - by_) - 4 * s, 0);
            const float cov = 3.5f * s + 0.5f - hypotf(qx, qy);
            if (cov > 0)
                aa_px(&b, xx, yy, AX_PLATE, cov > 1 ? 1 : cov);
        }
    const lv_color_t track = lv_color_hex(0x1C1F26), track_hi = lv_color_hex(0x262A33);
    rm_w[fi] = (int)ceilf(2 * (TR_R + 5) * s) + 2;
    if (rm_w[fi] > RM_N)
        rm_w[fi] = RM_N;
    for (int k = 0; k < 4; k++) {
        const float x = RG[k].x * s, y = RG[k].y * s, g0 = ring_gap_ang(k);
        rm_x0[fi][k] = (int)floorf(x - rm_w[fi] / 2.0f), rm_y0[fi][k] = (int)floorf(y - rm_w[fi] / 2.0f);
        for (int j = 0; j < rm_w[fi]; j++)
            for (int i = 0; i < rm_w[fi]; i++) {
                float pos;
                const float dx = rm_x0[fi][k] + i + 0.5f - x, dy = rm_y0[fi][k] + j + 0.5f - y;
                const float sd = ring_sdf(dx, dy, TR_R * s, TR_HW * s, g0, RG[k].dir, &pos);
                const float vv = (hypotf(dx, dy) - TR_R * s) / (TR_HW * s);
                rmpx_t *m = &rmap[fi][k][j * RM_N + i];
                m->d = (int16_t)lrintf(fminf(sd, 1000) * 16), m->pos = (uint16_t)lrintf(clampf(pos) * 65535), m->core = (uint8_t)lrintf(255 * clampf(1 - vv * vv));
            }
    }
    for (int k = 0; k < 4; k++) {
        const float x = RG[k].x * s, y = RG[k].y * s;
        aa_disc(&b, x, y, (TR_R + TR_HW + 1.2f) * s, AX_BG, 1);
        // the well: darkest in the middle, a touch lighter at the rim
        for (int yy = (int)(y - BL_R * s) - 1; yy <= (int)(y + BL_R * s) + 1; yy++)
            for (int xx = (int)(x - BL_R * s) - 1; xx <= (int)(x + BL_R * s) + 1; xx++) {
                const float r = hypotf(xx + 0.5f - x, yy + 0.5f - y), cov = clampf((BL_R - 1.6f) * s + 0.5f - r);
                if (cov > 0)
                    aa_px(&b, xx, yy, lv_color_mix(lv_color_hex(0x15171C), lv_color_hex(0x0E0F12), (uint8_t)(255 * clampf(r / (BL_R * s)))), cov);
            }
        const float g0 = ring_gap_ang(k);
        for (int yy = (int)(y - (TR_R + 3) * s); yy <= (int)(y + (TR_R + 3) * s); yy++)
            for (int xx = (int)(x - (TR_R + 3) * s); xx <= (int)(x + (TR_R + 3) * s); xx++) {
                float pos;
                const float dx = xx + 0.5f - x, dy = yy + 0.5f - y;
                const float sd = ring_sdf(dx, dy, TR_R * s, TR_HW * s, g0, RG[k].dir, &pos);
                const float cov = clampf(0.5f - sd);
                if (cov > 0) {
                    const float vv = (hypotf(dx, dy) - TR_R * s) / (TR_HW * s);
                    aa_px(&b, xx, yy, lv_color_mix(track_hi, track, (uint8_t)(255 * clampf(vv * 1.4f - 0.3f))), cov);
                }
            }
    }
}
// 7.4: a ring per motor and nothing that spins. Drawn when a ring gains or loses a step, and only that quarter goes to the screen
#define ROT_STEPS 20
static void draw_rotors(ax_t *u, bool crash, unsigned which) {
    f3cv_t *c = &u->rot;
    const float s = u->s, bx = 68 * s, by_ = 39 * s;
    memcpy(c->b, b_rot_bg[u->SW > 1500], sizeof(lv_color_t) * c->w * c->h);
    for (int k = 0; k < 4; k++) {
        const float x = RG[k].x * s, y = RG[k].y * s;
        const float fill = (float)u->rot_q[k] / ROT_STEPS;
        // lit part of the tach ring, with its glow
        if (fill > 0.004f) {
            const int fi = u->SW > 1500, W = rm_w[fi];
            static float glow16[96];
            static bool gl_ok;
            if (!gl_ok) {
                for (int i = 0; i < 96; i++)
                    glow16[i] = 0.30f * expf(-(i / 16.0f) / 1.6f);
                gl_ok = true;
            }
            const float gs = 1.0f / s, lead = TR_SWEEP * TR_R * s;
            const lv_color_t fixed = crash ? AX_ORG : AX_YEL;
            const bool use_fixed = crash || rot_lag[k];
            for (int j = 0; j < W; j++) {
                const int yy = rm_y0[fi][k] + j;
                if (yy < 0 || yy >= c->h)
                    continue;
                for (int i = 0; i < W; i++) {
                    const int xx = rm_x0[fi][k] + i;
                    if (xx < 0 || xx >= c->w)
                        continue;
                    const rmpx_t *m = &rmap[fi][k][j * RM_N + i];
                    const float sd = m->d / 16.0f;
                    if (sd > 4 * s)
                        continue;
                    const float pos = m->pos / 65535.0f, along = clampf((fill - pos) * lead + 0.5f);
                    if (along <= 0)
                        continue;
                    const lv_color_t on = use_fixed ? fixed : thr_col(pos);
                    lv_color_t *px = &c->b[yy * c->w + xx];
                    if (sd > 0) {
                        const int gi = (int)(sd * gs * 16);
                        if (gi < 96)
                            *px = lv_color_mix(on, *px, (uint8_t)(255 * glow16[gi] * along));
                    } else {
                        const float core = m->core / 255.0f;
                        lv_color_t body = lv_color_mix(AX_INK, on, (uint8_t)(255 * 0.30f * core * core));
                        body = lv_color_mix(body, lv_color_mix(on, AX_BG, 170), (uint8_t)(255 * (0.78f + 0.22f * core)));
                        *px = lv_color_mix(body, *px, (uint8_t)(255 * clampf(0.5f - sd) * along));
                    }
                }
            }
        }
        const int pf = u->SW > 1500;
        if (!prop_n[pf][k])
            prop_map(pf, k, x, y, (BL_R - 2.6f) * s, 2.4f * s, RG[k].dir);
        prop(c, prop_px[pf][k], prop_n[pf][k], .6f + (float)k, 0, RG[k].dir, lv_color_mix(lv_color_hex(0xE8ECF2), lv_color_hex(0x4A505C), 90), 0.95f);
        aa_disc(c, x, y, 2.5f * s, lv_color_hex(0x0E0F12), 1);   // hub
        aa_ring(c, x, y, 2.5f * s, 0.9f * s, AX_LINE, 1);
    }
    aa_ring(c, bx, by_, 3.2f * s, 0.9f * s, AX_DIM, 1);
    lv_area_t a;
    lv_obj_get_coords(u->crot, &a);
    for (int k = 0; k < 4; k++) {
        if (!(which >> k & 1))
            continue;
        const bool right = RG[k].x > 68, low = RG[k].y > 39;
        const lv_area_t r = {a.x1 + (right ? (int)bx : 0), a.y1 + (low ? (int)by_ : 0), right ? a.x2 : a.x1 + (int)bx + 1, low ? a.y2 : a.y1 + (int)by_ + 1};
        lv_obj_invalidate_area(u->crot, &r);
    }
}

// ---- graphs
static void spark(f3cv_t *c, const float *v, int n, float lo, float hi, lv_color_t col, bool area, float s) {
    float xs[64], ys[64];
    const float m = 2.6f * s, H = (float)c->h;
    for (int i = 0; i < n && i < 64; i++) {
        xs[i] = 0.5f + i * (c->w - 1 - m) / (float)(n - 1);
        ys[i] = (H - 1.5f) - clampf((v[i] - lo) / (hi - lo)) * (H - 3.5f);
    }
    if (area) {   // fill that fades toward the floor
        int i = 0;
        for (int x = 0; x < c->w && x <= (int)xs[n - 1]; x++) {
            while (i < n - 2 && xs[i + 1] < x + 0.5f)
                i++;
            const float t = clampf((x + 0.5f - xs[i]) / (xs[i + 1] - xs[i])), y = ys[i] + (ys[i + 1] - ys[i]) * t;
            for (int yy = (int)y; yy < c->h; yy++) {
                const float k = 1 - (yy - y) / (H - y + 0.01f);
                aa_px(c, x, yy, col, 0.06f + 0.30f * k * k);
            }
        }
    }
    aa_poly(c, xs, ys, n, 1.3f * s, col, 1);
    aa_glow(c, xs[n - 1], ys[n - 1], 4.2f * s, col, 0.55f);   // now
    aa_disc(c, xs[n - 1], ys[n - 1], 1.5f * s, AX_INK, 1);
}
// 4.7: a trace centred on a baseline (1 G), filled toward it from both sides, fading away from the line
static void spark_mid(f3cv_t *c, const float *v, int n, float base, float lo, float hi, lv_color_t col, float s) {
    float xs[64], ys[64];
    const float m = 2.6f * s, H = (float)c->h;
    const float yb = (H - 1.5f) - clampf((base - lo) / (hi - lo)) * (H - 3.5f);
    for (int i = 0; i < n && i < 64; i++) {
        xs[i] = 0.5f + i * (c->w - 1 - m) / (float)(n - 1);
        ys[i] = (H - 1.5f) - clampf((v[i] - lo) / (hi - lo)) * (H - 3.5f);
    }
    int i = 0;
    for (int x = 0; x < c->w && x <= (int)xs[n - 1]; x++) {
        while (i < n - 2 && xs[i + 1] < x + 0.5f)
            i++;
        const float t = clampf((x + 0.5f - xs[i]) / (xs[i + 1] - xs[i])), y = ys[i] + (ys[i + 1] - ys[i]) * t;
        const int y0 = (int)fminf(y, yb), y1 = (int)fmaxf(y, yb);
        const float span = fmaxf(fabsf(yb - y), 0.01f);
        for (int yy = y0; yy <= y1; yy++) {
            const float d = fabsf(yy - yb) / span;   // 0 at the baseline, 1 at the line
            aa_px(c, x, yy, col, 0.04f + 0.30f * d * d);
        }
    }
    for (int x = 0; x < c->w; x += 4)   // the 1 G line
        aa_px(c, x, (int)yb, AX_DIM, 0.5f);
    aa_poly(c, xs, ys, n, 1.3f * s, col, 1);
    aa_glow(c, xs[n - 1], ys[n - 1], 4.2f * s, col, 0.55f);
    aa_disc(c, xs[n - 1], ys[n - 1], 1.5f * s, AX_INK, 1);
}
static void dashed(f3cv_t *c, int y, lv_color_t col) {
    if (y < 0 || y >= c->h)
        return;
    for (int x = 0; x < c->w; x += 5)
        for (int k = 0; k < 2 && x + k < c->w; k++)
            c->b[y * c->w + x + k] = col;
}
// bars, newest at the right; older bars fade back so the eye lands on now. 5.2: sub-pixel heights and edges,
// each column lit brighter toward its top with a thin bright cap, like an LED column
static void bars(f3cv_t *c, const float *v, int n, float hi, const float *lim, const lv_color_t *cols) {
    f3_clear(c, AX_BG);
    const float bw = (float)c->w / n, H = (float)c->h;
    for (int i = 0; i < n; i++) {
        const float hf = clampf(v[i] / hi) * H, top = H - (hf < 1 ? 1 : hf);
        const lv_color_t base = !lim ? cols[0] : v[i] > lim[1] ? cols[2] : v[i] > lim[0] ? cols[1] : cols[0];
        const float age = 0.30f + 0.70f * i / (n - 1);
        const float xa = i * bw + 0.15f * bw, xb = i * bw + 0.80f * bw;
        for (int x = (int)xa; x <= (int)xb && x < c->w; x++) {
            const float cx = clampf(fminf(x + 1 - xa, xb - x));   // edge coverage
            for (int y = (int)top; y < c->h; y++) {
                const float cy = clampf(y + 1 - top);
                lv_color_t col;
                if (hf < 1)
                    col = AX_LINE;
                else {
                    const float up = clampf((H - y) / (hf + 0.01f));   // 0 bottom .. 1 top
                    col = lv_color_mix(base, lv_color_mix(base, AX_BG, 110), (uint8_t)(255 * (0.55f + 0.45f * up)));
                    if (y - top < 1.5f)
                        col = lv_color_mix(AX_INK, col, 90);   // cap
                    col = lv_color_mix(col, AX_BG, (uint8_t)(255 * age));
                }
                aa_px(c, x, y, col, cx * cy);
            }
        }
    }
}

// =====================================================================================================
// 5.3 SLICK LAYER. Motion language: things arrive fast and settle (expo-out, or a spring with a little
// overshoot), leave faster than they came (cubic-in), and the parts of anything arrive in a quick cascade a few
// tens of ms apart. Most moves last 120-300 ms. Everything over the picture has crisp edges; only light (the
// crash spill and the state glows) is allowed to fade softly, and only from the bar's edge into the picture.
// Heavy pixels are drawn once into small tiles; per frame only positions, sizes, offsets and opacities move.
// =====================================================================================================
static float expo_out(float t) { t = clampf(t); return t >= 1 ? 1 : 1 - powf(2, -10 * t); }
static float ease_in3(float t) { t = clampf(t); return t * t * t; }
static float back_out(float t, float k) {   // a spring that overshoots by a few percent and settles
    t = clampf(t);
    const float u = t - 1;
    return 1 + (k + 1) * u * u * u + k * u * u;
}
#define SP_MAX 120   // spill tile width at 1080p
#define TP_MAX 24    // stripe period at 1080p
// tiles are several stripe periods big: LVGL draws a repeated image tile by tile, so few big tiles beat many small
#define GL_H 64
static lv_color_t b_sp[2][2][SP_MAX * 8 * TP_MAX], b_gl[2][2][80 * GL_H], b_bd[2][13 * TP_MAX * TP_MAX], b_wt[2][13 * TP_MAX * 4 * TP_MAX];
static lv_color_t b_bdg[2][13 * TP_MAX * TP_MAX], b_ve[2][2][12 * TP_MAX];   // 6.5: green bands, edge strips (amber, green)
static lv_img_dsc_t d_bdg[2], d_ve[2][2];
static lv_img_dsc_t d_sp[2][2], d_gl[2][2], d_bd[2], d_wt[2];
static void dsc_init(lv_img_dsc_t *d, lv_color_t *b, int w, int h) {
    memset(d, 0, sizeof(*d));
    d->header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA, d->header.w = (uint32_t)w, d->header.h = (uint32_t)h;
    d->data_size = (uint32_t)(w * h) * sizeof(lv_color_t), d->data = (const uint8_t *)b;
}
// anti-aliased diagonal stripe coverage at pixel (x, y): 4x4 samples
static float stripe_cov(int x, int y, float P) {
    int n = 0;
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            const float v = fmodf(x + (i + 0.5f) / 4 + y + (j + 0.5f) / 4, P);
            n += v < P * 0.5f;
        }
    return n / 16.0f;
}
static lv_color_t argb(lv_color_t c, float a) {
    c.ch.alpha = (uint8_t)lrintf(255 * clampf(a));
    return c;
}
static lv_obj_t *mkimg(lv_obj_t *p, const lv_img_dsc_t *d, int x, int y, int w, int h) {
    lv_obj_t *o = lv_img_create(p);
    lv_img_set_src(o, d);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);   // bigger than the tile: LVGL repeats it
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    return o;
}
static lv_obj_t *mkrect(lv_obj_t *p, int x, int y, int w, int h, lv_color_t c, int radius) {
    lv_obj_t *o = fill(p, x, y, w, h, c);
    if (radius)
        lv_obj_set_style_radius(o, radius, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    return o;
}
// 6.4: the radio and goggle icons for the power cluster, white ARGB (recoloured), drawn from shapes at 4x4 samples
static lv_color_t b_pwi[2][2][18 * 18];
static lv_img_dsc_t d_pwi[2][2];
static float pw_rr(float x, float y, float x0, float y0, float x1, float y1, float r) {   // rounded box distance
    const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
    const float qx = fabsf(x - cx) - hx, qy = fabsf(y - cy) - hy;
    return sqrtf(fmaxf(qx, 0) * fmaxf(qx, 0) + fmaxf(qy, 0) * fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - r;
}
static bool pw_in(int k, float x, float y) {   // x, y 0..1
    const float lw = 0.12f;
    if (k == 0) {   // radio: body, an aerial, two sticks
        if (fabsf(pw_rr(x, y, 0.06f, 0.36f, 0.94f, 0.96f, 0.14f)) < lw / 2)
            return true;
        if (fabsf(x - 0.5f) < lw / 2 && y > 0.02f && y < 0.38f)
            return true;
        return hypotf(x - 0.3f, y - 0.66f) < 0.1f || hypotf(x - 0.7f, y - 0.66f) < 0.1f;
    }
    if (fabsf(pw_rr(x, y, 0.02f, 0.26f, 0.98f, 0.80f, 0.18f)) < lw / 2)   // goggles: the strap-less front, two lenses
        return true;
    return hypotf(x - 0.28f, y - 0.53f) < 0.14f || hypotf(x - 0.72f, y - 0.53f) < 0.14f;
}
// 6.4: lub-dub for a low radio or goggle pack (the 5.9 cell heartbeat's shape, a steady 1.4 s)
static float pw_beat(uint32_t ms) {
    const float ph = fmodf((float)ms, 1400) / 1400;
    const float b1 = expf(-(ph - 0.06f) * (ph - 0.06f) / 0.0011f), b2 = 0.75f * expf(-(ph - 0.22f) * (ph - 0.22f) / 0.0011f);
    return clampf(b1 + b2);
}
static void pw_recol(lv_obj_t *o, lv_color_t c) {
    if (lv_obj_get_style_img_recolor(o, 0).full != c.full)
        lv_obj_set_style_img_recolor(o, c, 0);
}
static void pw_icons(int fhd, float s) {
    const int n = (int)lrintf(11 * s);
    for (int k = 0; k < 2; k++) {
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                int c = 0;
                for (int j = 0; j < 4; j++)
                    for (int i = 0; i < 4; i++)
                        c += pw_in(k, (x + (i + 0.5f) / 4) / n, (y + (j + 0.5f) / 4) / n);
                b_pwi[fhd][k][y * n + x] = argb(lv_color_white(), c / 16.0f);
            }
        dsc_init(&d_pwi[fhd][k], b_pwi[fhd][k], n, n);
    }
}
static lv_obj_t *mklab(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y, const char *t) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, t);
    lv_obj_set_pos(l, x, y);
    lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
    return l;
}
// a label that glyphs in (shared decode), hidden until used
static lv_obj_t *mkot(otxt_t *t, lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y, const char *txt0) {
    ot_make(t, p, f, c, x, y, 0);
    ot_mode(t, OT_DECODE, c);
    t->tgt[0] = '\0';
    (void)txt0;
    lv_obj_add_flag(t->l, LV_OBJ_FLAG_HIDDEN);
    return t->l;
}
// a capsule: dark, slightly see-through, 1 px edge in its colour
static lv_obj_t *mkpill(lv_obj_t *p, int h) {
    lv_obj_t *o = box(p);
    lv_obj_set_size(o, h, h);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, AX_BG, 0);
    lv_obj_set_style_bg_opa(o, 0, 0);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_border_opa(o, 0, 0);
    lv_obj_set_style_clip_corner(o, false, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    return o;
}

static void slick_make(ax_t *u, uint8_t fhd, lv_obj_t *R, const lv_font_t *lb, const lv_font_t *t11, const lv_font_t *t12,
                       const lv_font_t *t13, const lv_font_t *t16, const lv_font_t *i20, const lv_font_t *i34, const lv_font_t *i39,
                       const lv_font_t *i69, int rx) {
    const float s = u->s;
#define S(v) ((int)lrintf((v) * s))
    const int xR = u->SW - u->BAR, P = S(14);
    (void)i20;
    // ---- tiles: crash spill (stripes fading into the picture), state glow (white, recoloured), band stripes
    u->sp_w = S(80), u->gl_w = S(48);
    for (int side = 0; side < 2; side++) {
        for (int y = 0; y < 8 * P; y++)
            for (int x = 0; x < u->sp_w; x++) {
                const float d = (float)(side ? u->sp_w - 1 - x : x) / u->sp_w;   // 0 at the bar's edge
                const float fall = powf(1 - d, 1.3f), base = 0.16f * powf(1 - d, 2.2f);
                const float a = base + (1 - base) * 0.85f * fall * stripe_cov(x, y, (float)P);
                b_sp[fhd][side][y * u->sp_w + x] = argb(AX_YEL, a);
            }
        dsc_init(&d_sp[fhd][side], b_sp[fhd][side], u->sp_w, 8 * P);
        for (int y = 0; y < GL_H; y++)
            for (int x = 0; x < u->gl_w; x++) {
                const float d = (float)(side ? u->gl_w - 1 - x : x) / u->gl_w;
                b_gl[fhd][side][y * u->gl_w + x] = argb(lv_color_hex(0xFFFFFF), 0.30f * powf(1 - d, 2.2f));
            }
        dsc_init(&d_gl[fhd][side], b_gl[fhd][side], u->gl_w, GL_H);
    }
    const int TW = 13 * P;   // wider than a bar
    for (int y = 0; y < P; y++)
        for (int x = 0; x < TW; x++)
            b_bd[fhd][y * TW + x] = argb(lv_color_mix(AX_YEL, AX_BG, (uint8_t)(255 * stripe_cov(x, y, (float)P))), 1);
    dsc_init(&d_bd[fhd], b_bd[fhd], TW, P);
    for (int y = 0; y < P; y++)   // 6.5: the same sharp stripes in safe green, and narrow strips for the bars' edges
        for (int x = 0; x < TW; x++)
            b_bdg[fhd][y * TW + x] = argb(lv_color_mix(AX_CALM, AX_BG, (uint8_t)(255 * stripe_cov(x, y, (float)P))), 1);
    dsc_init(&d_bdg[fhd], b_bdg[fhd], TW, P);
    u->ew = S(6);
    for (int c = 0; c < 2; c++) {
        for (int y = 0; y < P; y++)
            for (int x = 0; x < u->ew; x++)
                b_ve[fhd][c][y * u->ew + x] = argb(lv_color_mix(c ? AX_CALM : AX_YEL, AX_BG, (uint8_t)(255 * stripe_cov(x, y, (float)P))), 1);
        dsc_init(&d_ve[fhd][c], b_ve[fhd][c], u->ew, P);
    }
    for (int y = 0; y < 4 * P; y++)   // crash texture over the whole bar: faint hazard stripes on a faint amber tint
        for (int x = 0; x < TW; x++)
            b_wt[fhd][y * TW + x] = argb(lv_color_white(), 0.07f + 0.27f * stripe_cov(x, y, (float)P));   // 5.7: recoloured per state, bolder
    dsc_init(&d_wt[fhd], b_wt[fhd], TW, 4 * P);

    // ---- state frame
    for (int i = 0; i < 2; i++) {
        u->wash[i] = mkimg(R, &d_wt[fhd], i ? xR - S(10) : 0, 0, u->BAR + (i ? S(10) : 0), u->SH);
        lv_obj_set_style_img_recolor_opa(u->wash[i], 255, 0), lv_obj_set_style_img_recolor(u->wash[i], AX_YEL, 0);
        u->glow_s[i] = mkimg(R, &d_gl[fhd][i], 0, 0, u->gl_w, u->SH);
        u->glow_a[i] = mkimg(R, &d_gl[fhd][i], 0, 0, u->gl_w, u->SH);
        lv_obj_set_style_img_recolor(u->glow_s[i], AX_CALM, 0), lv_obj_set_style_img_recolor_opa(u->glow_s[i], 255, 0);
        lv_obj_set_style_img_recolor(u->glow_a[i], AX_RED, 0), lv_obj_set_style_img_recolor_opa(u->glow_a[i], 255, 0);
        u->spill[i] = mkimg(R, &d_sp[fhd][i], 0, 0, 1, u->SH);
        u->rail_s[i] = mkrect(R, 0, 0, S(2), 1, AX_CALM, 0);
        u->rail_a[i] = mkrect(R, 0, 0, S(3), 1, AX_RED, 0);
        u->rail_c[i] = mkrect(R, 0, 0, S(4), 1, AX_YEL, 0);
    }
    u->bd_h = S(10);
    for (int i = 0; i < 4; i++) {   // 0/1 left top/bottom, 2/3 right top/bottom
        u->band[i] = mkimg(R, &d_bd[fhd], 0, (i & 1) ? u->SH - u->bd_h : 0, 1, u->bd_h);
        u->bandg[i] = mkimg(R, &d_bdg[fhd], 0, (i & 1) ? u->SH - u->bd_h : 0, 1, u->bd_h);
    }
    for (int c = 0; c < 2; c++)   // 0 left outer, 1 left inner, 2 right inner, 3 right outer
        for (int i = 0; i < 4; i++)
            u->edge[c][i] = mkimg(R, &d_ve[fhd][c], 0, 0, u->ew, 1);
    u->brk_len = S(34), u->brk_th = S(4);
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 2; k++)
            u->brk[i][k] = mkrect(R, 0, 0, k ? u->brk_th : u->brk_len, k ? u->brk_len : u->brk_th, AX_YEL, 0);

    // 6.8: the centre reticle - its own module, drawn with true alpha (fr0g_reticle.c)
    u->xhair = ret_create(R, u->SW / 2, u->SH / 2, u->s);   // 11.3: dead in the middle; where the shots go only while there is something to shoot
    lv_obj_add_flag(u->xhair, LV_OBJ_FLAG_HIDDEN);
    // ---- session report: a glass panel, the graph from 4.9 inside it
    u->rp_x = rx - S(24), u->rp_y = S(66), u->rp_w = S(FG_W) + S(48);
    u->rp_hh = S(RP_GRAPH_Y) + S(FG_H) + S(40) - u->rp_y;
    u->rp = box(R);
    lv_obj_set_pos(u->rp, u->rp_x, u->rp_y);
    lv_obj_set_size(u->rp, u->rp_w, u->rp_hh);
    lv_obj_set_style_radius(u->rp, S(8), 0);
    lv_obj_set_style_bg_color(u->rp, lv_color_hex(0x0A0B0E), 0);
    lv_obj_set_style_border_color(u->rp, lv_color_hex(0x2C3038), 0);
    lv_obj_set_style_border_width(u->rp, 1, 0);
    lv_obj_add_flag(u->rp, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(u->cfg);
    for (int i = 0; i < u->fg_n; i++)
        lv_obj_move_foreground(u->fg_l[i]);
    const int y0 = S(84);
    u->rp_dot = mkrect(R, rx, y0 + S(4), S(7), S(7), AX_RED, LV_RADIUS_CIRCLE);
    u->rp_h = mkot(&u->rp_oh, R, lb, AX_DIM, rx + S(14), y0, "");
    u->rp_q = mkot(&u->rp_oq, R, t12, AX_DIM, rx, y0 - S(2), "");
    lv_obj_set_width(u->rp_q, S(FG_W)), lv_obj_set_style_text_align(u->rp_q, LV_TEXT_ALIGN_RIGHT, 0);
    u->rp_div = mkrect(R, rx, y0 + S(22), 1, 1, lv_color_hex(0x2C3038), 0);
    u->rp_tl = mkot(&u->rp_otl, R, lb, AX_DIM, rx, S(120), "");
    u->rp_ty = S(132);
    u->rp_time = mklab(R, i69, AX_INK, rx, u->rp_ty, "");
    u->rp_pb = mkrect(R, rx, 0, S(30), S(17), AX_PUR, S(4));
    u->rp_pbt = mklab(u->rp_pb, t11, AX_BG, 0, 0, "PB");
    lv_obj_clear_flag(u->rp_pbt, LV_OBJ_FLAG_HIDDEN), lv_obj_center(u->rp_pbt);
    u->rp_al = mkot(&u->rp_oal, R, lb, AX_DIM, rx + S(360), S(120), "");
    u->rp_av = mklab(R, i39, AX_INK, rx + S(360), S(140), "");
    u->rp_cw = S(FG_W) / 5, u->rp_sy = S(232);
    for (int i = 0; i < 5; i++) {
        const int x = rx + i * u->rp_cw;
        u->rp_rule[i] = mkrect(R, x, u->rp_sy, 1, 1, lv_color_hex(0x2C3038), 0);
        u->rp_sl[i] = mkot(&u->rp_osl[i], R, lb, AX_DIM, x, u->rp_sy + S(10), "");
        u->rp_sv[i] = mklab(R, i34, AX_INK, x, u->rp_sy + S(26), "");
        u->rp_spb[i] = mkrect(R, x, 0, S(26), S(15), AX_PUR, S(4));
        lv_obj_t *t = mklab(u->rp_spb[i], t11, AX_BG, 0, 0, "PB");
        lv_obj_clear_flag(t, LV_OBJ_FLAG_HIDDEN), lv_obj_center(t);
    }
    u->rp_cl = mkot(&u->rp_ocl, R, lb, AX_DIM, rx, S(318), "");
    u->rp_cv = mklab(R, t16, AX_INK, rx + S(80), S(314), "");
    u->rp_head = mkrect(R, rx, S(RP_GRAPH_Y), S(2), S(FG_H), AX_INK, 0);

    // ---- the island: one capsule at the top of the picture for mode changes, tricks, PBs and crash mode
    u->f_isl = t16;
    u->isl_h = S(36), u->isl_y = S(16);   // 5.4: a size up, easier to read in the goggles
    u->isl = mkpill(R, u->isl_h);
    u->isl_dot = mkrect(R, 0, 0, S(9), S(9), AX_GRN, LV_RADIUS_CIRCLE);
    u->isl_t = mkot(&u->isl_ot, R, t16, AX_INK, 0, 0, "");
    u->isl_v = mkot(&u->isl_ov, R, t16, AX_GRN, 0, 0, "");

    // ---- battery capsule at the bottom of the picture: a little battery, what to do, the cell voltage
    u->f_cap = t16;
    u->bc_h = S(36), u->bc_y = u->SH - S(26) - u->bc_h;
    u->bc = mkpill(R, u->bc_h);
    u->bc_fw = S(22);
    u->bc_bo = box(R);
    lv_obj_set_size(u->bc_bo, u->bc_fw + S(4), S(13));
    lv_obj_set_style_radius(u->bc_bo, S(2), 0);
    lv_obj_set_style_border_width(u->bc_bo, (int)fmaxf(1, lrintf(1.5f * s)), 0);
    lv_obj_set_style_border_color(u->bc_bo, AX_ORG, 0);
    lv_obj_add_flag(u->bc_bo, LV_OBJ_FLAG_HIDDEN);
    u->bc_bn = mkrect(R, 0, 0, S(2), S(6), AX_ORG, 0);
    u->bc_bf = mkrect(R, 0, 0, 1, S(7), AX_ORG, S(1));
    u->bc_t = mkot(&u->bc_ot, R, t16, AX_INK, 0, 0, "");
    u->bc_v = mkot(&u->bc_ov, R, t16, AX_ORG, 0, 0, "");
    (void)t13;
#undef S
}

// ---- island and capsule geometry: width of their content, laid out left to right
static int isl_width(ax_t *u, const char *t, const char *v) {
    const float s = u->s;
    return (int)lrintf(12 * s) + (int)lrintf(8 * s) + (int)lrintf(8 * s) + tw(u->f_isl, t) + (v[0] ? (int)lrintf(8 * s) + tw(u->f_isl, v) : 0) + (int)lrintf(14 * s);
}
static void set_opa_bg(lv_obj_t *o, float a) {
    const lv_opa_t v = (lv_opa_t)lrintf(255 * clampf(a));
    if (lv_obj_get_style_bg_opa(o, 0) != v)
        lv_obj_set_style_bg_opa(o, v, 0);
}
static void set_opa_txt(lv_obj_t *o, float a) {
    const lv_opa_t v = (lv_opa_t)lrintf(255 * clampf(a));
    if (lv_obj_get_style_text_opa(o, 0) != v)
        lv_obj_set_style_text_opa(o, v, 0);
}
static void set_opa_img(lv_obj_t *o, float a) {
    const lv_opa_t v = (lv_opa_t)lrintf(255 * clampf(a));
    if (lv_obj_get_style_img_opa(o, 0) != v)
        lv_obj_set_style_img_opa(o, v, 0);
}
static void set_opa_border(lv_obj_t *o, float a) {
    const lv_opa_t v = (lv_opa_t)lrintf(255 * clampf(a));
    if (lv_obj_get_style_border_opa(o, 0) != v)
        lv_obj_set_style_border_opa(o, v, 0);
}
static void set_border_col(lv_obj_t *o, lv_color_t c) {
    if (lv_obj_get_style_border_color(o, 0).full != c.full)
        lv_obj_set_style_border_color(o, c, 0);
}
static void set_xywh(lv_obj_t *o, int x, int y, int w, int h) {
    if (lv_obj_get_x(o) != x || lv_obj_get_y(o) != y)
        lv_obj_set_pos(o, x, y);
    if (lv_obj_get_width(o) != w || lv_obj_get_height(o) != h)
        lv_obj_set_size(o, w < 1 ? 1 : w, h < 1 ? 1 : h);
}
static void set_pos(lv_obj_t *o, int x, int y) {
    if (lv_obj_get_x(o) != x || lv_obj_get_y(o) != y)
        lv_obj_set_pos(o, x, y);
}

// count-up: the final string's first number, shown at p (0..1) of its value, same format
static bool fmt_count(const char *fin, float p, char *out, size_t on) {
    char f[32];
    snprintf(f, sizeof(f), "%s", fin);
    bool pb = false;
    char *q = strstr(f, " PB");
    if (q)
        *q = '\0', pb = true;
    const char *c = strchr(f, ':');
    if (c && c > f && c[1] >= '0' && c[1] <= '9') {   // m:ss
        const int tot = atoi(f) * 60 + atoi(c + 1), v = (int)lrintf(tot * p);
        snprintf(out, on, "%d:%02d", v / 60, v % 60);
        return pb;
    }
    int i = 0;
    while (f[i] && !(f[i] >= '0' && f[i] <= '9'))
        i++;
    if (!f[i]) {
        snprintf(out, on, "%s", f);
        return pb;
    }
    char *end;
    const double v = strtod(f + i, &end);
    int dec = 0;
    const char *dp = strchr(f + i, '.');
    if (dp && dp < end)
        dec = (int)(end - dp - 1);
    char num[24];
    snprintf(num, sizeof(num), "%.*f", dec, v * p);
    snprintf(out, on, "%.*s%s%s", i, f, num, end);
    return pb;
}

// ---- 5.3 slick layer state, shared by both resolutions (times in ms)
typedef struct {
    uint32_t c_on, c_off, s_on, s_off, arm;
    bool c_was, s_was;
    // island
    char it[28], iv[24];
    lv_color_t ic, ivc;
    uint32_t i_on, i_end, i_sw, i_until;
    bool i_vis, i_persist;
    int i_seq;
    // battery capsule
    char bt[16], bv[12];
    lv_color_t bcol;
    uint32_t b_on, b_off, b_sw;
    int b_lvl;
    float b_fill;
    // report
    uint32_t r_on, r_off;
    bool r_was;
} sl_t;
static sl_t SL = {.i_seq = -1};
static void island_show(uint32_t ms, const char *t, const char *v, lv_color_t c, lv_color_t vc, uint32_t hold) {
    const bool same = SL.i_vis && !SL.i_end && !strcmp(SL.it, t) && !strcmp(SL.iv, v);
    if (!SL.i_vis || SL.i_end)   // a fresh arrival
        SL.i_on = ms ? ms : 1, SL.i_sw = 0, SL.i_end = 0;
    else if (!same)              // already up: morph to the new content
        SL.i_sw = ms ? ms : 1;
    snprintf(SL.it, sizeof(SL.it), "%s", t), snprintf(SL.iv, sizeof(SL.iv), "%s", v);
    SL.ic = c, SL.ivc = vc, SL.i_vis = true;
    SL.i_until = hold ? ms + hold : 0, SL.i_persist = hold == 0;
}
static bool pops_off;
static void slick_state(uint32_t ms, bool armed, bool crash, uint32_t arm_ms, bool rc, bool bat_on, int bat_lvl) {
    if (crash && !SL.c_was)
        SL.c_on = ms ? ms : 1, SL.c_off = 0;
    if (!crash && SL.c_was)
        SL.c_off = ms ? ms : 1;
    SL.c_was = crash;
    const bool safe = !armed && !crash;
    if (safe && !SL.s_was)
        SL.s_on = ms ? ms : 1, SL.s_off = 0;
    if (!safe && SL.s_was)
        SL.s_off = ms ? ms : 1;
    SL.s_was = safe;
    SL.arm = arm_ms;
    // island: crash mode holds it; otherwise each pop gets 1.7 s
    if (crash)
        island_show(ms, "CRASH MODE", "FLIP IT OVER", AX_YEL, AX_YEL, 0);
    else if (SL.i_persist && SL.i_vis && !SL.i_end)
        SL.i_end = ms ? ms : 1, SL.i_persist = false;
    if (F3.pop_seq != SL.i_seq) {
        if (SL.i_seq >= 0 && F3.pop_seq && !crash && !pops_off) {
            char t[28], v[24];
            lv_color_t c = AX_RED, vc = AX_DIM;
            if (F3.pop_kind == F3_POP_ON || F3.pop_kind == F3_POP_OFF) {
                snprintf(t, sizeof(t), "%s", F3.pop1), snprintf(v, sizeof(v), "%s", F3.pop2);
                c = F3.pop_kind == F3_POP_ON ? AX_GRN : AX_DIM, vc = c;
            } else if (F3.pop_kind == F3_POP_PB) {
                snprintf(t, sizeof(t), "NEW PB  %s", F3.pop2), snprintf(v, sizeof(v), "%s", F3.pop3);
                c = AX_PUR, vc = AX_PUR;
            } else {
                snprintf(t, sizeof(t), "%s%s%s", F3.pop1, F3.pop2[0] ? " " : "", F3.pop2), snprintf(v, sizeof(v), "%s", F3.pop3);
                c = AX_RED, vc = AX_DIM;
            }
            island_show(ms, t, v, c, vc, 1700);
        }
        SL.i_seq = F3.pop_seq;
    }
    if (SL.i_vis && !SL.i_end && SL.i_until && (int32_t)(ms - SL.i_until) >= 0)
        SL.i_end = ms ? ms : 1;
    if (SL.i_vis && SL.i_end && ms - SL.i_end > 320)
        SL.i_vis = false, SL.i_end = 0;
    // battery capsule
    if (bat_on) {
        if (!SL.b_on || SL.b_off)
            SL.b_on = ms ? ms : 1, SL.b_off = 0, SL.b_sw = 0, SL.b_lvl = bat_lvl;
        else if (bat_lvl != SL.b_lvl)
            SL.b_sw = ms ? ms : 1, SL.b_lvl = bat_lvl;
        snprintf(SL.bt, sizeof(SL.bt), "%s", SL.b_lvl >= 2 ? "LAND NOW" : "BATTERY LOW");
        const float cv = fr0g_batt_cv();
        if (cv > 0)
            snprintf(SL.bv, sizeof(SL.bv), "%.2fV", cv);
        SL.bcol = SL.b_lvl >= 2 ? AX_RED : AX_ORG;
        SL.b_fill = cv > 0 ? fmaxf(0.08f, clampf((cv - 3.30f) / (3.75f - 3.30f))) : 0.2f;
    } else if (SL.b_on && !SL.b_off)
        SL.b_off = ms ? ms : 1;
    if (SL.b_off && ms - SL.b_off > 320)
        SL.b_on = SL.b_off = 0;
    // report
    if (rc && !SL.r_was)
        SL.r_on = ms ? ms : 1, SL.r_off = 0;
    if (!rc && SL.r_was)
        SL.r_off = ms ? ms : 1;
    SL.r_was = rc;
}

// the state frame: crash mode floods the bars amber and spills hazard light into the picture; safe is a quiet
// green edge with a little light; arming flashes red down the edges and pulls away
static void frame_tick(ax_t *u, uint32_t ms, bool crash, bool safe, bool armed) {
    const float s = u->s;
    set_hidden(u->xhair, false);
    const int SH = u->SH, BAR = u->BAR, gap = u->gap_now < 0 ? 0 : u->gap_now, xRi = u->SW - BAR - gap;
    // crash
    float kr = 0, kw = 0, ksp = 0, kb = 0;
    bool cin = false, cout = false;
    float tc = 0;
    if (crash && SL.c_on) {
        tc = (float)(ms - SL.c_on), cin = true;
        kr = expo_out(tc / 220), kw = clampf(tc / 160), ksp = expo_out((tc - 30) / 280), kb = expo_out((tc - 60) / 260);
    } else if (SL.c_off && ms - SL.c_off < 400) {
        tc = (float)(ms - SL.c_off), cout = true;
        kr = 1 - ease_in3(tc / 200), kw = 1 - clampf(tc / 160), ksp = 1 - ease_in3(tc / 170), kb = 1 - ease_in3((tc - 20) / 170);
    }
    const bool con = cin || cout;
    const int P = (int)lrintf(14 * s);
    const int crawl = (int)((ms % 300) * P / 300);
    // 5.7: the bars fill with stripes again. Crash: amber hazard, crawling. Disarmed: calm green, drifting slowly.
    float kd = 0;
    if (!con) {
        if (safe && SL.s_on)
            kd = expo_out((ms - SL.s_on) / 260.0f);
        else if (SL.s_off && ms - SL.s_off < 250)
            kd = 1 - ease_in3((ms - SL.s_off) / 220.0f);
    }
    const bool calm = !con && kd > 0.01f;
    // 6.5: no more wash over the bars or spill into the picture - a sharp striped frame round each bar instead:
    // crash = amber/black hazard crawling, safe = the same pattern in calm green drifting slowly
    (void)kw, (void)ksp;
    for (int i = 0; i < 2; i++)
        set_hidden(u->wash[i], true), set_hidden(u->rail_c[i], true), set_hidden(u->spill[i], true);
    for (int c = 0; c < 2; c++) {
        const bool on = c ? calm : con;
        const float kk = c ? kd : fmaxf(kb, kr);
        const int mv = c ? (int)((ms % 2400) * P / 2400) : crawl;
        for (int i = 0; i < 4; i++) {
            lv_obj_t *b = c ? u->bandg[i] : u->band[i];
            const int w = (int)lrintf(BAR * (c ? kd : kb)), right = i >= 2;
            set_hidden(b, !on || w < 1);
            if (on && w >= 1) {
                set_xywh(b, right ? xRi : BAR - w, (i & 1) ? SH - u->bd_h : 0, w + (right ? gap : 0), u->bd_h);
                lv_img_set_offset_x(b, right ? -mv : mv);
            }
            const int eh = (int)lrintf(SH * kk), ex = i == 0 ? 0 : i == 1 ? BAR - u->ew : i == 2 ? xRi : u->SW - u->ew;
            set_hidden(u->edge[c][i], !on || eh < 2);
            if (on && eh >= 2) {
                set_xywh(u->edge[c][i], ex, (SH - eh) / 2, u->ew, eh);
                lv_img_set_offset_y(u->edge[c][i], (i & 1) ? -mv : mv);
            }
        }
    }
    {   // corner brackets on the picture snap in from outside, one after another
        const int in = (int)lrintf(18 * s), L = u->brk_len, T = u->brk_th;
        static const int8_t DX[4] = {-1, 1, -1, 1}, DY[4] = {-1, -1, 1, 1};
        for (int i = 0; i < 4; i++) {
            float off = 0, a = 0;
            if (cin) {
                const float t = tc - 90 - i * 30;
                off = (1 - back_out(t / 280, 1.3f)) * 30 * s, a = clampf(t / 120);
            } else if (cout) {
                const float q = clampf((tc - i * 15) / 150);
                off = ease_in3(q) * 22 * s, a = 1 - q;
            }
            const bool on = con && a > 0.01f;
            const int ox = (int)lrintf(DX[i] * off), oy = (int)lrintf(DY[i] * off);
            const int x0 = DX[i] < 0 ? BAR + in : xRi - in - L, y0 = DY[i] < 0 ? in : SH - in - T;
            const int vx = DX[i] < 0 ? BAR + in : xRi - in - T, vy = DY[i] < 0 ? in : SH - in - L;
            for (int k = 0; k < 2; k++) {
                set_hidden(u->brk[i][k], !on);
                if (on) {
                    set_pos(u->brk[i][k], (k ? vx : x0) + ox, (k ? vy : y0) + oy);
                    set_opa_bg(u->brk[i][k], a);
                }
            }
        }
    }
    // safe: a calm green edge grows out from the middle, a little light falls on the picture
    float ks = 0, kg = 0;
    if (safe && SL.s_on) {
        const float t = (float)(ms - SL.s_on);
        ks = expo_out(t / 300), kg = clampf((t - 60) / 260);
    } else if (SL.s_off && ms - SL.s_off < 300) {
        const float t = (float)(ms - SL.s_off);
        ks = 1 - ease_in3(t / 160), kg = 1 - clampf(t / 120);
    }
    // arming: the edges flash red at full height, then pull away to the middle as the red light fades
    float ka = 0, kga = 0;
    const uint32_t sa = SL.arm ? ms - SL.arm : 99999;
    if (armed && !crash && sa < 700) {
        ka = sa < 80 ? 1 : 1 - ease_in3((sa - 80) / 260.0f);
        kga = sa < 70 ? sa / 70.0f : 1 - clampf((sa - 70) / 330.0f);
    }
    for (int i = 0; i < 2; i++) {
        const int rw = (int)lrintf(2 * s), rh = (int)lrintf(SH * ks);
        set_hidden(u->rail_s[i], true);   // 5.5: no edge light down the sides
        if (0)
            set_xywh(u->rail_s[i], i ? xRi : BAR - rw, (SH - rh) / 2, rw, rh);
        set_hidden(u->glow_s[i], true);
        if (0) {
            set_xywh(u->glow_s[i], i ? xRi - u->gl_w : BAR, 0, u->gl_w, SH);
            set_opa_img(u->glow_s[i], 0.75f * kg);
        }
        const int aw = (int)lrintf(3 * s), ah = (int)lrintf(SH * ka);
        set_hidden(u->rail_a[i], true);
        if (0)
            set_xywh(u->rail_a[i], i ? xRi : BAR - aw, (SH - ah) / 2, aw, ah);
        set_hidden(u->glow_a[i], true);
        if (0) {
            set_xywh(u->glow_a[i], i ? xRi - u->gl_w : BAR, 0, u->gl_w, SH);
            set_opa_img(u->glow_a[i], kga);
        }
    }
}

// the island: grows out of a dot into a capsule (a spring), its parts arrive in a quick cascade; morphs when
// the content changes while it's up; leaves faster than it came
static void island_tick(ax_t *u, uint32_t ms, bool block) {
    lv_obj_t *parts[4] = {u->isl, u->isl_dot, u->isl_t, u->isl_v};
    if (!SL.i_vis || block) {
        for (int i = 0; i < 4; i++)
            set_hidden(parts[i], true);
        return;
    }
    const float s = u->s, h = (float)u->isl_h;
    const float W = (float)isl_width(u, SL.it, SL.iv);
    const float tin = (float)(ms - SL.i_on);
    if (u->isl_sw != SL.i_sw)
        u->isl_wf = lv_obj_get_width(u->isl), u->isl_sw = SL.i_sw;
    float w, tcn, bga = clampf(tin / 90), y = u->isl_y - 10 * s * (1 - expo_out(tin / 260));
    if (SL.i_sw) {
        const float ts = (float)(ms - SL.i_sw);
        w = u->isl_wf + (W - u->isl_wf) * back_out(ts / 300, 1.2f), tcn = ts;
    } else
        w = h + (W - h) * back_out((tin - 20) / 320, 1.25f), tcn = tin;
    {   // the words glyph in: on arrival and on every morph to new content
        const uint32_t key = SL.i_sw ? SL.i_sw : SL.i_on;
        if (u->isl_seen != key) {
            u->isl_seen = key;
            ot_set(&u->isl_ot, SL.it), ot_set(&u->isl_ov, SL.iv);
            ot_delay(&u->isl_ot, 70), ot_delay(&u->isl_ov, 150);
        }
    }
    float ad = clampf((tcn - 100) / 100), at = clampf((tcn - 60) / 60), av = clampf((tcn - 140) / 60);
    const float slide = 6 * s * (1 - expo_out((tcn - 70) / 220));
    if (SL.i_end) {
        const float te = (float)(ms - SL.i_end);
        av *= 1 - clampf(te / 70), at *= 1 - clampf((te - 20) / 80), ad *= 1 - clampf((te - 40) / 80);
        w = W - (W - h) * ease_in3((te - 40) / 180);
        bga *= 1 - clampf((te - 150) / 110), y -= 6 * s * ease_in3(te / 260);
    }
    const int iw = (int)lrintf(w), ix = u->SW / 2 - iw / 2, iy = (int)lrintf(y);
    for (int i = 0; i < 4; i++)
        set_hidden(parts[i], false);
    set_xywh(u->isl, ix, iy, iw, u->isl_h);
    set_opa_bg(u->isl, 0.90f * bga);
    set_border_col(u->isl, SL.ic);
    set_opa_border(u->isl, 0.55f * bga);
    const int ds = (int)lrintf(9 * s), lh = lv_font_get_line_height(u->f_isl);
    // the content is laid out for the full width and centred, so it doesn't shift as the capsule springs
    const int cx = u->SW / 2 - (int)W / 2;
    set_pos(u->isl_dot, cx + (int)lrintf(12 * s), iy + (u->isl_h - ds) / 2);
    set_bg(u->isl_dot, SL.ic);
    set_opa_bg(u->isl_dot, ad);
    const int tx = cx + (int)lrintf(28 * s) + (int)lrintf(slide);
    set_pos(u->isl_t, tx, iy + (u->isl_h - lh) / 2);
    set_opa_txt(u->isl_t, at);
    set_tc(u->isl_v, SL.ivc);
    set_pos(u->isl_v, tx + tw(u->f_isl, SL.it) + (int)lrintf(8 * s), iy + (u->isl_h - lh) / 2);
    set_opa_txt(u->isl_v, av);
    set_hidden(u->isl_v, !SL.iv[0]);
}

// battery capsule: rises into place, the little battery drains to the real level, then it just sits there.
// Low -> critical: it turns red and morphs to LAND NOW with one small nudge; never flashes

// ---- 5.6 low cell: Overwatch-style. Under 3.70 V a row of slanted segments slides in bottom-right of the picture
// with the live cell voltage over it. One segment per 0.05 V down to 3.30 (the last one fades with the fraction);
// a lost segment chips off (flash, drop, fade). Segments white, amber under 3.50, red under 3.40; number stays white.
// No flashing, no words. Leaves the same way it came once the cell reads healthy again.
#define BW_N 8
static lv_color_t b_pip[2][48 * 24];
static lv_img_dsc_t d_pip[2];
static void pip_make(int k, int pw, int ph, int sl) {
    const int w = pw + sl;
    for (int y = 0; y < ph; y++)
        for (int x = 0; x < w; x++) {
            int n = 0;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++) {
                    const float fy = y + (j + 0.5f) / 4, fx = x + (i + 0.5f) / 4 - sl * (1 - fy / ph);
                    n += fx >= 0 && fx < pw;
                }
            b_pip[k][y * w + x] = argb(lv_color_white(), n / 16.0f);
        }
    dsc_init(&d_pip[k], b_pip[k], w, ph);
}
static struct {
    float vf;
    uint32_t last, below, above, on, off, chip[BW_N];
    int lit;
    bool vis;
} BW;
static void bw_tick(ax_t *u, uint32_t ms, bool block, bool armed) {
    const float s = u->s;
    const float dt = BW.last ? (ms - BW.last) / 1000.0f : 0;
    BW.last = ms;
    const float v = D.cv / 100.0f;
    if (D.cv <= 0) {
        BW.vf = 0;
    } else {
        BW.vf = BW.vf <= 0 ? v : BW.vf + (v - BW.vf) * clampf(dt / 0.35f);
    }
    const bool lo = BW.vf > 0.5f && BW.vf < 3.70f, hi = BW.vf >= 3.78f;
    BW.below = lo ? (BW.below ? BW.below : ms | 1) : 0;
    BW.above = hi ? (BW.above ? BW.above : ms | 1) : 0;
    if (!BW.vis && BW.below && ms - BW.below >= 1000)
        BW.vis = true, BW.on = ms | 1, BW.off = 0, BW.lit = BW_N, memset(BW.chip, 0, sizeof(BW.chip)), ot_delay(&u->bw_v, 90);
    if (BW.vis && ((BW.above && ms - BW.above >= 3000) || (!armed && BW.vf >= 3.90f)))
        BW.vis = false, BW.off = ms | 1;
    lv_obj_t *all[BW_N + 2];
    for (int i = 0; i < BW_N; i++)
        all[i] = u->bw_p[i];
    all[BW_N] = u->bw_u, all[BW_N + 1] = u->bw_c;
    const bool gone = (!BW.vis && (!BW.off || ms - BW.off > 400)) || block || !BW.on;
    if (gone) {
        for (int i = 0; i < BW_N + 2; i++)
            set_hidden(all[i], true);
        ot_hide(&u->bw_v, true);
        return;
    }
    // level
    const float q = clampf((BW.vf - 3.30f) / 0.40f) * BW_N;
    int lit = (int)ceilf(q);
    if (lit < 1)
        lit = 1;
    if (BW.vis && lit < BW.lit) {
        for (int i = lit; i < BW.lit; i++)
            BW.chip[i] = ms | 1;
        BW.lit = lit;
    } else if (lit > BW.lit + 1)   // sag recovered a lot (a fresh pack): fill straight back
        BW.lit = lit;
    const lv_color_t pc = BW.vf < 3.40f ? AX_RED : BW.vf < 3.50f ? AX_ORG : AX_INK;
    const int pw = u->bw_pw, gap = (int)lrintf(3 * s), step = pw + gap;
    const int xr = u->SW - u->BAR - (int)lrintf(36 * s);   // right edge of the row
    const int x0 = xr - (BW_N * step - gap) - u->bw_sl, y0 = u->bw_y;
    const float tin = (float)(ms - BW.on), tout = BW.off ? (float)(ms - BW.off) : -1;
    for (int i = 0; i < BW_N; i++) {
        // in: left to right, slide from the left with a little lean; out: right to left, slide away left
        float k = expo_out((tin - 40 - i * 26) / 200.0f), dx = -(1 - k) * 14 * s;
        if (tout >= 0) {
            const float ko = clampf((tout - (BW_N - 1 - i) * 18) / 150.0f);
            k *= 1 - ko * ko, dx -= ko * ko * 18 * s;
        }
        float a, dy = 0;
        lv_color_t c = pc;
        if (i < BW.lit - 1 || (i == BW.lit - 1 && BW.lit == lit))
            a = i == lit - 1 ? 0.35f + 0.65f * clampf(q - (lit - 1)) : 1;
        else if (BW.chip[i] && ms - BW.chip[i] < 520) {   // chip: white flash, drop, fade to the empty slot
            const float t = (ms - BW.chip[i]) / 520.0f;
            c = lv_color_mix(AX_INK, pc, (uint8_t)(255 * clampf(1 - t * 3)));
            a = 1 - 0.8f * t, dy = 5 * s * ease_out(t);
        } else
            a = 0.2f;
        lv_obj_t *o = u->bw_p[i];
        set_hidden(o, k <= 0.01f);
        if (k > 0.01f) {
            set_pos(o, x0 + i * step + (int)lrintf(dx), y0 + (int)lrintf(dy));
            set_opa_img(o, a * k);
            if (lv_obj_get_style_img_recolor(o, 0).full != c.full)
                lv_obj_set_style_img_recolor(o, c, 0);
        }
    }
    // the thin base rule under the row, drawn from the right
    {
        float k = expo_out((tin - 20) / 260.0f);
        if (tout >= 0)
            k *= 1 - clampf(tout / 260.0f);
        const int w = (int)lrintf((BW_N * step - gap + u->bw_sl) * k);
        set_hidden(u->bw_c, w < 2);
        if (w >= 2)
            set_xywh(u->bw_c, xr - w, y0 + u->bw_ph + (int)lrintf(4 * s), w, (int)lrintf(1 * s) < 1 ? 1 : (int)lrintf(1 * s));
        set_opa_bg(u->bw_c, 0.35f);
    }
    // number: decodes in once, then just ticks
    char b[8];
    const int cv = (int)(BW.vf * 100);   // truncated: under 3.70 never reads 3.70
    snprintf(b, sizeof(b), "%d.%02d", cv / 100, cv % 100);
    ot_set(&u->bw_v, b);
    ot_hide(&u->bw_v, false);
    lv_obj_update_layout(u->bw_v.l);
    float ka = clampf((tin - 80) / 160.0f);
    if (tout >= 0)
        ka *= 1 - clampf(tout / 180.0f);
    ot_opa(&u->bw_v, (lv_opa_t)(255 * ka));
    const int uw = lv_obj_get_width(u->bw_u);
    ot_right(&u->bw_v, xr - uw - (int)lrintf(3 * s));
    set_hidden(u->bw_u, false);
    set_pos(u->bw_u, xr - uw, u->bw_uy);
    set_opa_txt(u->bw_u, clampf((tin - 200) / 160.0f) * (tout >= 0 ? 1 - clampf(tout / 140.0f) : 1));
}
static void capsule_tick(ax_t *u, uint32_t ms, bool block) {
    lv_obj_t *parts[6] = {u->bc, u->bc_bo, u->bc_bn, u->bc_bf, u->bc_t, u->bc_v};
    if (!SL.b_on || block) {
        for (int i = 0; i < 6; i++)
            set_hidden(parts[i], true);
        return;
    }
    const float s = u->s, h = (float)u->bc_h;
    const int gw = u->bc_fw + (int)lrintf(4 * s), nub = (int)lrintf(2 * s);
    const float W = (float)((int)lrintf(14 * s) + gw + nub + (int)lrintf(10 * s) + tw(u->f_cap, SL.bt) + (int)lrintf(10 * s) +
                            tw(u->f_cap, SL.bv) + (int)lrintf(16 * s));
    const float tin = (float)(ms - SL.b_on);
    if (u->bc_sw != SL.b_sw)
        u->bc_wf = lv_obj_get_width(u->bc), u->bc_sw = SL.b_sw;
    float w, tcn, bga = clampf(tin / 100), y = u->bc_y + 12 * s * (1 - expo_out(tin / 280));
    if (SL.b_sw) {
        const float ts = (float)(ms - SL.b_sw);
        w = u->bc_wf + (W - u->bc_wf) * back_out(ts / 320, 1.2f), tcn = ts;
        y -= 4 * s * (ts < 240 ? sinf(3.1415927f * ts / 240) : 0);   // the nudge
    } else
        w = h + (W - h) * back_out((tin - 20) / 320, 1.2f), tcn = tin;
    {   // its words glyph in when it arrives and when it escalates; the voltage then just ticks over
        const uint32_t key = SL.b_sw ? SL.b_sw : SL.b_on;
        if (u->bc_seen != key) {
            u->bc_seen = key;
            ot_set(&u->bc_ot, SL.bt), ot_set(&u->bc_ov, SL.bv);
            ot_delay(&u->bc_ot, 100), ot_delay(&u->bc_ov, 170);
        }
        ot_set(&u->bc_ov, SL.bv);
    }
    float ag = clampf((tin - 140) / 100), at = clampf((tcn - 90) / 60), av = clampf((tcn - 160) / 60);   // icon once the capsule is open
    const float fill = 1 - (1 - SL.b_fill) * expo_out((tin - 120) / 600);
    if (SL.b_off) {
        const float te = (float)(ms - SL.b_off);
        av *= 1 - clampf(te / 70), at *= 1 - clampf((te - 20) / 80), ag *= 1 - clampf((te - 40) / 80);
        w = W - (W - h) * ease_in3((te - 40) / 180);
        bga *= 1 - clampf((te - 150) / 110), y += 10 * s * ease_in3(te / 260);
    }
    const int iw = (int)lrintf(w), ix = u->SW / 2 - iw / 2, iy = (int)lrintf(y);
    for (int i = 0; i < 6; i++)
        set_hidden(parts[i], false);
    set_xywh(u->bc, ix, iy, iw, u->bc_h);
    set_opa_bg(u->bc, 0.90f * bga);
    set_border_col(u->bc, SL.bcol);
    set_opa_border(u->bc, 0.55f * bga);
    const int cx = u->SW / 2 - (int)W / 2, gx = cx + (int)lrintf(14 * s), gh = lv_obj_get_height(u->bc_bo);
    const int gy = iy + (u->bc_h - gh) / 2;
    set_pos(u->bc_bo, gx, gy);
    set_border_col(u->bc_bo, SL.bcol);
    set_opa_border(u->bc_bo, ag);
    set_xywh(u->bc_bn, gx + gw, gy + (gh - (int)lrintf(6 * s)) / 2, nub, (int)lrintf(6 * s));
    set_bg(u->bc_bn, SL.bcol), set_opa_bg(u->bc_bn, ag);
    const int pad = (int)lrintf(2 * s), fw = (int)lrintf(u->bc_fw * fill);
    set_xywh(u->bc_bf, gx + pad, gy + pad, fw < 1 ? 1 : fw, gh - 2 * pad);
    set_bg(u->bc_bf, SL.bcol), set_opa_bg(u->bc_bf, ag);
    const int lh = lv_font_get_line_height(u->f_cap), tx = gx + gw + nub + (int)lrintf(10 * s);
    set_pos(u->bc_t, tx, iy + (u->bc_h - lh) / 2);
    set_opa_txt(u->bc_t, at);
    set_tc(u->bc_v, SL.bcol);
    set_pos(u->bc_v, tx + tw(u->f_cap, SL.bt) + (int)lrintf(10 * s), iy + (u->bc_h - lh) / 2);
    set_opa_txt(u->bc_v, av);
}

#define RP_GRAPH_T0 760   // the report graph starts drawing
// the session report: a dark glass panel opens (a quick settle from 94 % height), the header and a rule draw in,
// the flight time counts up to its value, the stats cascade in column by column (rule, label, count-up), PB
// badges pop, then the graph lanes draw left to right behind a playhead. It all leaves in under 0.2 s.
static void report_tick(ax_t *u, uint32_t ms, bool rc, const char *craft, const lv_font_t *ftime, const lv_font_t *fval) {
    lv_obj_t *all[] = {u->rp, u->rp_dot, u->rp_h, u->rp_q, u->rp_div, u->rp_tl, u->rp_time, u->rp_pb, u->rp_al, u->rp_av, u->rp_cl, u->rp_cv, u->rp_head};
    const int NA = sizeof(all) / sizeof(all[0]);
    float fo = 1;
    bool on = rc && SL.r_on;
    if (!rc && SL.r_off && ms - SL.r_off < 200)
        fo = 1 - clampf((ms - SL.r_off) / 180.0f), on = SL.r_on != 0;
    if (!on || fo <= 0) {
        for (int i = 0; i < NA; i++)
            set_hidden(all[i], true);
        for (int i = 0; i < 5; i++)
            set_hidden(u->rp_sl[i], true), set_hidden(u->rp_sv[i], true), set_hidden(u->rp_spb[i], true), set_hidden(u->rp_rule[i], true);
        return;
    }
    const float s = u->s, tin = (float)(ms - SL.r_on);
    const int rx = u->rp_x + (int)lrintf(24 * s), fw = (int)lrintf(FG_W * s);
    if (u->rp_seen != SL.r_on) {   // the words glyph in, in the same cascade as everything else
        u->rp_seen = SL.r_on;
        char q[40];
        snprintf(q, sizeof(q), "%s   %s", craft, FG.clock);
        ot_set(&u->rp_oh, "SESSION REPORT"), ot_delay(&u->rp_oh, 80);
        ot_set(&u->rp_oq, q), ot_delay(&u->rp_oq, 140);
        ot_set(&u->rp_otl, "FLIGHT TIME"), ot_delay(&u->rp_otl, 150);
        ot_set(&u->rp_oal, "TOTAL AIRTIME"), ot_delay(&u->rp_oal, 210);
        ot_set(&u->rp_ocl, "COMBOS"), ot_delay(&u->rp_ocl, 650);
        int n2 = 0;
        for (int i = 1; i < F3.rc_n && i < 8 && n2 < 5; i++)
            if (strcmp(F3.rc_l[i], "TOTAL AIRTIME"))
                ot_set(&u->rp_osl[n2], F3.rc_l[i]), ot_delay(&u->rp_osl[n2], 330 + 55 * n2), n2++;
    }
    // panel
    const float kp = expo_out(tin / 280), hh = u->rp_hh * (fo < 1 ? 0.97f + 0.03f * fo : 0.94f + 0.06f * kp);
    set_hidden(u->rp, false);
    set_xywh(u->rp, u->rp_x, u->rp_y + (int)lrintf((u->rp_hh - hh) / 2), u->rp_w, (int)lrintf(hh));
    set_opa_bg(u->rp, 0.80f * expo_out(tin / 200) * fo);
    set_opa_border(u->rp, expo_out(tin / 200) * fo);
    // header
    set_hidden(u->rp_dot, false), set_opa_bg(u->rp_dot, clampf((tin - 60) / 120) * fo);
    set_hidden(u->rp_h, false), set_opa_txt(u->rp_h, fo);
    set_pos(u->rp_h, rx + (int)lrintf(14 * s + 6 * s * (1 - expo_out((tin - 80) / 220))), lv_obj_get_y(u->rp_h));
    set_hidden(u->rp_q, false), set_opa_txt(u->rp_q, fo);
    const int dw = (int)lrintf(fw * expo_out((tin - 100) / 420));
    set_hidden(u->rp_div, dw < 1);
    if (dw >= 1)
        set_xywh(u->rp_div, rx, lv_obj_get_y(u->rp_div), dw, 1), set_opa_bg(u->rp_div, fo);
    // hero: flight time
    char b[32];
    const bool pb0 = fmt_count(F3.rc_n > 0 ? F3.rc_v[0] : "0:00", 1 - powf(1 - clampf((tin - 180) / 700), 3), b, sizeof(b));
    set_hidden(u->rp_tl, false), set_opa_txt(u->rp_tl, fo);
    set_hidden(u->rp_time, false), set_txt(u->rp_time, b), set_opa_txt(u->rp_time, clampf((tin - 180) / 120) * fo);
    {
        char fin[32];
        fmt_count(F3.rc_n > 0 ? F3.rc_v[0] : "0:00", 1, fin, sizeof(fin));
        const float t = tin - 900;
        set_hidden(u->rp_pb, !pb0 || t < 0);
        if (pb0 && t >= 0) {
            const int py = u->rp_ty + (int)lrintf(lv_font_get_line_height(ftime) * 0.30f + 8 * s * (1 - back_out(t / 260, 1.6f)));
            set_pos(u->rp_pb, rx + tw(ftime, fin) + (int)lrintf(14 * s), py);
            set_opa_bg(u->rp_pb, clampf(t / 100) * fo);
        }
    }
    // total airtime beside it, the rest as columns
    int air = -1, idx[5], n = 0;
    for (int i = 1; i < F3.rc_n && i < 8; i++) {
        if (!strcmp(F3.rc_l[i], "TOTAL AIRTIME"))
            air = i;
        else if (n < 5)
            idx[n++] = i;
    }
    set_hidden(u->rp_al, air < 0), set_hidden(u->rp_av, air < 0);
    if (air >= 0) {
        set_opa_txt(u->rp_al, fo);
        fmt_count(F3.rc_v[air], 1 - powf(1 - clampf((tin - 240) / 650), 3), b, sizeof(b));
        set_txt(u->rp_av, b), set_opa_txt(u->rp_av, clampf((tin - 240) / 120) * fo);
    }
    for (int k = 0; k < 5; k++) {
        const bool used = k < n;
        const float t0 = 300 + 55.0f * k;
        set_hidden(u->rp_rule[k], !used), set_hidden(u->rp_sl[k], !used), set_hidden(u->rp_sv[k], !used);
        if (!used) {
            set_hidden(u->rp_spb[k], true);
            continue;
        }
        const int x = rx + k * u->rp_cw;
        const int rw = (int)lrintf((u->rp_cw - 16 * s) * expo_out((tin - t0) / 380));
        set_xywh(u->rp_rule[k], x, u->rp_sy, rw < 1 ? 1 : rw, (int)fmaxf(1, lrintf(1.5f * s)));
        set_opa_bg(u->rp_rule[k], fo);
        set_pos(u->rp_sl[k], x, u->rp_sy + (int)lrintf(10 * s));
        set_opa_txt(u->rp_sl[k], fo);
        const bool pb = fmt_count(F3.rc_v[idx[k]], 1 - powf(1 - clampf((tin - t0 - 60) / 600), 3), b, sizeof(b));
        set_txt(u->rp_sv[k], b);
        set_tc(u->rp_sv[k], pb ? AX_PUR : AX_INK);
        set_opa_txt(u->rp_sv[k], clampf((tin - t0 - 60) / 120) * fo);
        const float tp = tin - t0 - 700;
        set_hidden(u->rp_spb[k], !pb || tp < 0);
        if (pb && tp >= 0) {
            char fin[32];
            fmt_count(F3.rc_v[idx[k]], 1, fin, sizeof(fin));
            set_pos(u->rp_spb[k], x + tw(fval, fin) + (int)lrintf(10 * s),
                    u->rp_sy + (int)lrintf(34 * s + 8 * s * (1 - back_out(tp / 260, 1.6f))));
            set_opa_bg(u->rp_spb[k], clampf(tp / 100) * fo);
        }
    }
    // combos
    const bool cb = F3.rc_combo[0] != 0;
    set_hidden(u->rp_cl, !cb), set_hidden(u->rp_cv, !cb);
    if (cb) {
        set_opa_txt(u->rp_cl, fo);
        set_txt(u->rp_cv, F3.rc_combo[0] == ' ' ? F3.rc_combo + 2 : F3.rc_combo);
        set_pos(u->rp_cv, rx + (int)lrintf(80 * s + 8 * s * (1 - expo_out((tin - 690) / 240))), lv_obj_get_y(u->rp_cv));
        set_opa_txt(u->rp_cv, clampf((tin - 690) / 160) * fo);
    }
    // the graph's playhead: rides the first lane's reveal, fades as it lands
    const float q = clampf((tin - RP_GRAPH_T0) / 1100.0f), pp = 1 - (1 - q) * (1 - q);
    const bool ph = q > 0 && q < 1 && fo >= 1;
    set_hidden(u->rp_head, !ph);
    if (ph) {
        set_pos(u->rp_head, rx + (int)lrintf(fw * pp) - (int)lrintf(1 * s), lv_obj_get_y(u->rp_head));
        set_opa_bg(u->rp_head, 0.85f * (1 - clampf((q - 0.85f) / 0.15f)));
    }
    lv_obj_set_style_img_opa(u->cfg, (lv_opa_t)lrintf(255 * fo), 0);
}

#include "fr0g_livery.inc"   // 6.0: 4-2's race livery
#include "fr0g_ar_show.h"
#include "fr0g_cab.h"         // 7.0: the Arcade cabinet, the standard bars on every quad
#include "fr0g_pilot.h"       // 6.7: the FR0GZERO pilot, on every quad
static float spr_thr_pk;      // 6.6: the throttle peak-hold, for the cabinet's throttle segments

void fr0g_apex_create(uint8_t fhd, lv_obj_t *parent) {
    fhd = FR0G_ONLY_720 ? 0 : fhd;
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
    mk = u, mk_lb = lb;
    u->root = box(parent);
    lv_obj_set_size(u->root, u->SW, u->SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, u->BAR, u->SH, AX_BG), *Rb = fill(R, xR, 0, u->BAR, u->SH, AX_BG);
    // 4.5: the decoded picture stops a few pixels short of the right bar (a black sliver between video and
    // column): the right bar reaches over it, its edge line moving with it
    // (HDZero: ~2 px; analog: the overlay sits ~4 px right of the picture, so ~6 px). Sized per source in the tick.
    const int gapR = S(3);
    u->gapf = fill(R, xR - gapR, 0, gapR, u->SH, AX_BG);
    u->edgel = fill(R, u->BAR - 1, 0, 1, u->SH, AX_LINE), u->gapl = fill(R, xR - gapR, 0, 1, u->SH, AX_LINE);
    u->gap_now = -1;   // the first tick places it for the source
    gauge_map(fhd, s);   // the gauge sits under the left bar's text
    u->cg = canvas(L, &u->g, b_g[fhd], S(GX), S(GY), S(GW), S(GH));
    lv_obj_t *Lc = box(L), *Rc = box(Rb);
    lv_obj_set_pos(Lc, x0, 0), lv_obj_set_size(Lc, iw, u->SH);
    lv_obj_set_pos(Rc, x0, 0), lv_obj_set_size(Rc, iw, u->SH);
    lv_obj_add_flag(Lc, LV_OBJ_FLAG_OVERFLOW_VISIBLE), lv_obj_add_flag(Rc, LV_OBJ_FLAG_OVERFLOW_VISIBLE);   // italic overhang into the margin

    // ---- left: power
    u->name = txt(Lc, i34, AX_INK, 0, S(4), "");
    u->tally = flashbar(Lc, S(64), S(22), S(22), S(6), AX_RED);   // the tally light: dim when safe, red when live
    u->model = txt(Lc, lb, AX_DIM, 0, S(46), "");
    // readouts at the centre of the arcs (the arcs run y 64..300, centred on 182)
    txt(Lc, lb, AX_DIM, 0, by(lb, S(146)), "THR");
    u->thr = txt(Lc, i34, AX_INK, 0, by(i34, S(178)), "");
    lv_label_set_recolor(u->thr, true);
    u->thr_p = txt(Lc, i16, AX_DIM, 3 * lv_font_get_glyph_width(i34, '0', '0') + S(3), by(i16, S(178)), "%");
    txt(Lc, lb, AX_PUR, 0, by(lb, S(200)), "G-FORCE");
    u->gbig = txt(Lc, i26, AX_INK, 0, by(i26, S(228)), "");
    u->gbig_u = txt(Lc, i16, AX_DIM, 0, by(i16, S(228)), "G");
    // big left gimbal
    const gimbal_style_t GS = {AX_BG, lv_color_hex(0x14161B), AX_LINE, AX_DIM, AX_INK, AX_RED, AX_RED, AX_CYA, false};
    for (int k = 0; k < 2; k++) {
        u->slotL[k] = box(Lc), u->slotR[k] = box(Rc);
        lv_obj_set_size(u->slotL[k], iw, S(172)), lv_obj_set_pos(u->slotL[k], 0, S(316));
        lv_obj_set_size(u->slotR[k], iw, S(172)), lv_obj_set_pos(u->slotR[k], 0, S(346));   // 6.9j: was 334
        lv_obj_add_flag(u->slotL[k], LV_OBJ_FLAG_OVERFLOW_VISIBLE), lv_obj_add_flag(u->slotR[k], LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    }
    // HDZero: one big stick per side. 6.5: as big as the bar allows (152, reaching into the margins), the axis
    // readouts moved up to the header line so the box gets the room
    static const char *GRL[2][2] = {{"THR", "YAW"}, {"ROL", "PIT"}};
    for (int k = 0; k < 2; k++) {
        lv_obj_t *sl = k ? u->slotR[0] : u->slotL[0];
        const int yb = S(10);
        txt(sl, lb, AX_DIM, 0, by(lb, yb), GRL[k][0]);
        u->gr_v[k][0] = rlab(sl, t11, AX_INK, S(52), by(t11, yb), S(36));
        txt(sl, lb, AX_DIM, S(74), by(lb, yb), GRL[k][1]);
        u->gr_v[k][1] = rlab(sl, t11, AX_INK, iw, by(t11, yb), S(36));
        gimbal_make(&u->gm[k], sl, b_gm[fhd][k], b_gm_bg[fhd][k], -S(8), S(16), S(152), k, &GS, s);
    }
    // analog: both sticks in one column, the 4-channel stick trace in the other. 4.7: stacked, bigger
    // (76 instead of 64), each with its two axes read out beside it
    {
        const int sk = S(74), yA = S(16), yB = yA + sk + S(6), xl = sk + S(9);
        txt(u->slotL[1], lb, AX_DIM, 0, 0, "STICKS");
        for (int k = 0; k < 2; k++) {
            const int y0 = k ? yB : yA;
            gimbal_make(&u->gs[k], u->slotL[1], b_gs[fhd][k], b_gs_bg[fhd][k], 0, y0, sk, k, &GS, s);
            for (int j = 0; j < 2; j++) {
                const int yb = y0 + S(22) + j * S(30);
                txt(u->slotL[1], lb, AX_DIM, xl, by(lb, yb - S(12)), GRL[k][j]);
                u->gs_v[k][j] = rlab(u->slotL[1], t13, AX_INK, iw, by(t13, yb), iw - xl);
            }
        }
    }
    // motors: the quad from above
    txt(Lc, lb, AX_DIM, 0, S(488), "MOTORS");
    u->crot = canvas(Lc, &u->rot, b_rot[fhd], 0, S(PV_Y), iw, S(PV_H));
    rotor_bg(u, fhd);
    memcpy(u->rot.b, b_rot_bg[fhd], sizeof(lv_color_t) * u->rot.w * u->rot.h);
    for (int k = 0; k < 4; k++) {
        const bool right = k & 1, rear = k >= 2;
        const int y = by(t12, S(PV_Y + (rear ? 62 : 24)));   // 4.7: outboard of the discs, level with their hubs
        u->rotv[k] = right ? txt(Lc, t12, AX_DIM, S(112), y, "") : rlab(Lc, t12, AX_DIM, S(24), y, S(26));
    }
    u->rot_sig = -1;
    // 6.7: the G trace makes way for the FR0GZERO pilot (the G and its peak stay readable top right)
    u->gval = rlab(Lc, i16, AX_INK, iw, S(582), S(40));
    u->gpk = rlab(Lc, lb, AX_PUR, iw, S(606), S(60));
    u->chg = canvas(Lc, &u->hg, b_hg[fhd], 0, S(606), iw, S(62));
    lv_obj_add_flag(u->chg, LV_OBJ_FLAG_HIDDEN);
    pilot_create(fhd, Lc, 0, S(584), S(86) * 144 / 150, S(86), AX_BG);
    u->gch = txt(Lc, t11, AX_DIM, 0, S(678), "");
    u->grec = rlab(Lc, t11, AX_RED, iw, S(678), S(40));
    u->gdot = fill(Lc, iw - tw(t11, "REC") - S(9), S(678) + (t11->line_height - t11->base_line) - S(7), S(6), S(6), AX_RED);
    lv_obj_set_style_radius(u->gdot, LV_RADIUS_CIRCLE, 0);
    u->gbat = txt(Lc, t11, AX_DIM, 0, S(694), "");
    u->gclk = rlab(Lc, t11, AX_DIM, iw, S(694), S(50));

    // ---- right: systems. Rows share one rule: label left, value right on the same baseline, unit small
    u->tim_l = txt(Rc, lb, AX_DIM, 0, S(10), "FLIGHT");
    odo_make(&u->tim, Rc, i34, AX_DIM, 0, S(57), S(116), false, true);
    u->tim_t = txt(Rc, i20, AX_DIM, 0, by(i20, S(57)), "");
    chip_make(&u->chip[0], Rc, 0, S(64), S(52), S(16), t11);
    chip_make(&u->chip[1], Rc, S(58), S(64), S(40), S(16), t11);
    chip_make(&u->lamp, Rc, iw - S(74), S(4), S(74), S(16), t11);   // 7.4: the quad's front lights, while they are on
    lv_obj_add_flag(u->lamp.bg, LV_OBJ_FLAG_HIDDEN);
    // values end a few pixels before their unit (the italic's lean needs the room)
#define UNIT_X(str) (iw - tw(t12, str) - S(4))
    // 6.4 power cluster (Tom's pick, C "hero + pips"): the quad's cell stays the big readout with its draw and mAh on
    // the label row; the radio's and the goggle's own packs ride underneath as five pips each, red and beating when low
    u->quad_l = txt(Rc, lb, AX_DIM, 0, by(lb, S(104)), "BATTERY");   // 6.9j: was QUAD
    u->pw_draw = rlab(Rc, t11, AX_DIM, iw, by(t11, S(104)), S(110));
    odo_make(&u->cell, Rc, i34, AX_INK, 0, S(137), UNIT_X("V"), true, true);
    u->cell_u = rlab(Rc, t12, AX_DIM, iw, by(t12, S(137)), S(20));
    lv_label_set_text(u->cell_u, "V");
    {
        const int bh = S(3) < 2 ? 2 : S(3);
        u->pw_trk = fill(Rc, 0, S(143), iw, bh, AX_TRK);
        u->pw_fil = fill(Rc, 0, S(143), 1, bh, AX_GRN);
    }
    pw_icons(fhd, s);
    for (int k = 0; k < 2; k++) {
        const int yb = S(165 + 21 * k);
        u->pw_ic[k] = mkimg(Rc, &d_pwi[fhd][k], 0, yb - S(10), S(11), S(11));
        lv_obj_set_style_img_recolor(u->pw_ic[k], AX_DIM, 0), lv_obj_set_style_img_recolor_opa(u->pw_ic[k], 255, 0);
        lv_obj_clear_flag(u->pw_ic[k], LV_OBJ_FLAG_HIDDEN);
        u->pw_lab[k] = txt(Rc, lb, AX_DIM, S(16), by(lb, yb), k ? "GOG" : "RAD");
        for (int i = 0; i < 5; i++) {
            u->pw_pip[k][i] = fill(Rc, S(44) + i * S(11), yb - S(7), S(9), S(6), AX_TRK);
            lv_obj_set_style_radius(u->pw_pip[k][i], S(1), 0);
        }
        u->pw_low[k] = txt(Rc, t11, AX_RED, S(44), by(t11, yb), "");
        u->pw_v[k] = rlab(Rc, i20, AX_INK, iw, by(i20, yb + S(1)), S(56));
        u->pw_fbig = i20, u->pw_fsmall = t11;
        u->pw_gy[k] = yb - S(15);
    }
    u->pw_gh = S(20);
    // the old CELL trend, CELL extras and DRAW row stay built but out of sight (their histories still feed the report)
    u->ccell = canvas(Rc, &u->hcell, b_cell[fhd], 0, S(120), iw, S(26));
    u->cell2 = txt(Rc, t11, AX_ORG, 0, 0, "");
    u->cell_tab = fill(Rb, x0 - S(7), S(112) - S(10), S(2), S(10), AX_ORG);
    {   // 5.9 low cell heartbeat: a red tab on the bar's edge beside the cell and a red light it throws across it;
        // 6.4: the radio and goggle rows get the same when their packs run low
        static lv_color_t b_hb[2][170 * GL_H];
        static lv_img_dsc_t d_hb[2];
        const int gw = S(110);
        for (int y = 0; y < GL_H; y++)
            for (int x = 0; x < gw; x++)
                b_hb[fhd][y * gw + x] = argb(lv_color_white(), 0.55f * powf(1 - (float)x / gw, 1.7f));
        dsc_init(&d_hb[fhd], b_hb[fhd], gw, GL_H);
        u->hb_y = S(90), u->hb_h = S(60);
        u->hb_gl = mkimg(Rb, &d_hb[fhd], S(4), u->hb_y, gw, u->hb_h);
        lv_obj_set_style_img_recolor(u->hb_gl, AX_RED, 0), lv_obj_set_style_img_recolor_opa(u->hb_gl, 255, 0);
        u->hb_tab = mkrect(Rb, S(3), u->hb_y, S(4), u->hb_h, AX_RED, 0);
        for (int k = 0; k < 2; k++) {
            u->pw_gl[k] = mkimg(Rb, &d_hb[fhd], S(4), u->pw_gy[k], gw, u->pw_gh);
            lv_obj_set_style_img_recolor(u->pw_gl[k], AX_RED, 0), lv_obj_set_style_img_recolor_opa(u->pw_gl[k], 255, 0);
            u->pw_tab[k] = mkrect(Rb, S(3), u->pw_gy[k], S(4), u->pw_gh, AX_RED, 0);
        }
    }
    lv_obj_add_flag(u->cell_tab, LV_OBJ_FLAG_HIDDEN);
    odo_make(&u->mah, Rc, t11, AX_DIM, 0, S(166), S(84), false, false);
    u->mah_u = txt(Rc, lb, AX_DIM, 0, 0, "");
    u->draw = rlab(Rc, i20, AX_INK, iw, 0, S(60));
    u->cdraw = canvas(Rc, &u->hdraw, b_draw[fhd], 0, S(174), iw, S(26));
    {
        lv_obj_t *const off[] = {u->ccell, u->cell2, u->mah.box, u->mah_u, u->draw, u->cdraw};
        for (size_t i = 0; i < sizeof(off) / sizeof(off[0]); i++)
            lv_obj_add_flag(off[i], LV_OBJ_FLAG_HIDDEN);
    }
    // video link
    // the two links, named in parallel: VIDEO (HDZero quality 0-8, or the analog channel) and RADIO (ELRS)
    u->hdl = txt(Rc, lb, AX_DIM, 0, by(lb, S(220)), "VIDEO");
    u->hd2 = txt(Rc, t11, AX_DIM, tw(lb, "VIDEO") + S(6), by(t11, S(220)), "");
    u->hdv_u = rlab(Rc, t12, AX_DIM, iw, by(t12, S(220)), S(30));
    u->hdv = rlab(Rc, i20, AX_GRN, UNIT_X("/8"), by(i20, S(220)), S(50));
    u->hdv_x[0] = UNIT_X("/8") - S(50), u->hdv_x[1] = iw + S(3) - S(50);
    u->chd = canvas(Rc, &u->hhd, b_hd[fhd], 0, S(228), iw, S(20));
    // rc link: LQ right, dBm secondary
    txt(Rc, lb, AX_DIM, 0, by(lb, S(280)), "RADIO");   // 6.9j: the radio block, laid out like the video one
    u->rc2 = txt(Rc, t11, AX_DIM, tw(lb, "RADIO") + S(6), by(t11, S(280)), "");
    lv_label_set_recolor(u->rc2, true);
    u->rcv_u = rlab(Rc, t12, AX_DIM, iw, by(t12, S(280)), S(24));
    lv_label_set_text(u->rcv_u, "LQ");
    odo_make(&u->lq, Rc, i20, AX_INK, S(60), S(280), UNIT_X("LQ"), true, true);
    u->crc = canvas(Rc, &u->hrc, b_rc[fhd], 0, S(288), iw, S(18));
    // temperatures - 6.9j (layout A): the video link's detail row, right under its graph
    txt(Rc, lb, AX_DIM, 0, by(lb, S(262)), "VTX");
    u->vtx_v = txt(Rc, t12, AX_INK, S(24), by(t12, S(262)), "");
    txt(Rc, lb, AX_DIM, iw - S(48), by(lb, S(262)), "FC");
    u->core_u = rlab(Rc, t12, AX_DIM, iw, by(t12, S(262)), S(12));
    lv_label_set_text(u->core_u, "C");
    odo_make(&u->core, Rc, t12, AX_INK, iw - S(40), S(262), iw - tw(t12, "C") - S(1), true, false);
#undef UNIT_X
    // big right gimbal is made above with the left one; analog: the stick trace
    txt(u->slotR[1], lb, AX_DIM, 0, 0, "STICK TRACE  5 S");
    u->ctr2 = canvas(u->slotR[1], &u->tr2, b_tr2[fhd], 0, S(16), iw, iw);
    {
        static const char *CL[4] = {"THR", "ROLL", "PITCH", "YAW"};
        const lv_color_t CC[4] = {AX_INK, AX_CYA, AX_PUR, AX_GRN};
        for (int k = 0; k < 4; k++)
            txt(u->slotR[1], lb, CC[k], S(2), S(16) + k * iw / 4 + S(1), CL[k]);
    }
    txt(Rc, lb, AX_DIM, 0, S(524), "LOG");   // 6.9j: was 512
    for (int i = 0; i < AX_LOG; i++) {
        u->logt[i] = txt(Rc, t12, AX_DIM, 0, S(540 + i * 17), "");   // 6.9: 17 apart (was 19) to make room for the link
        u->loge[i] = txt(Rc, t12, AX_INK, S(32), S(540 + i * 17), "");
        lv_label_set_recolor(u->loge[i], true);
    }
    u->log_tab = fill(Rb, x0 - S(7), S(540) + S(5), S(2), S(10), AX_RED);
    lv_obj_add_flag(u->log_tab, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < 3; i++) {   // 6.9j: the radio link's detail rows, under its graph: rate + ratio | power, telemetry
        u->lnk_l[i] = txt(Rc, t11, i ? AX_DIM : AX_INK, 0, S(310 + i * 13), "");
        u->lnk_v[i] = rlab(Rc, t11, i ? AX_DIM : AX_INK, iw, S(310 + i * 13), S(90));
    }
    lv_obj_add_flag(u->lnk_l[2], LV_OBJ_FLAG_HIDDEN), lv_obj_add_flag(u->lnk_v[2], LV_OBJ_FLAG_HIDDEN);
    fill(Rc, 0, S(646), iw, 1, AX_LINE);   // 6.9j: a hairline above the parts
    for (int i = 0; i < 4; i++) {
        u->spec_l[i] = txt(Rc, t11, AX_DIM, 0, S(654 + i * 15), "");   // 6.9j: the static parts, at the very bottom
        u->spec_v[i] = rlab(Rc, t11, AX_DIM, iw, S(654 + i * 15), S(110));
    }
    for (int i = 0; i < 4; i++) {   // bands: 0/1 left top/bottom, 2/3 right top/bottom
        u->hz[i] = canvas(R, &u->hzc[i], b_hz[fhd][i], i < 2 ? 0 : xR - S(3), (i & 1) ? u->SH - S(12) : 0, u->BAR + (i < 2 ? 0 : S(10)), S(12));
        lv_obj_add_flag(u->hz[i], LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < 4; i++) {   // edge columns: 0 left inner, 1 right inner, 2 left outer, 3 right outer
        const int x = i == 0 ? u->BAR - S(5) : i == 1 ? xR - S(3) : i == 2 ? 0 : u->SW - S(5);
        u->col[i] = canvas(R, &u->colc[i], b_col[fhd][i], x, 0, S(5), u->SH);
        lv_obj_add_flag(u->col[i], LV_OBJ_FLAG_HIDDEN);
    }
    u->skin = -1;
    for (int i = 0; i < 2; i++) {   // arming: a light runs down both inner edges
        u->scan[i] = fill(R, i ? xR - S(3) : u->BAR - S(2), -S(90), S(2), S(90), AX_BG);
        lv_obj_set_style_bg_grad_color(u->scan[i], AX_RED, 0);
        lv_obj_set_style_bg_grad_dir(u->scan[i], LV_GRAD_DIR_VER, 0);
        lv_obj_add_flag(u->scan[i], LV_OBJ_FLAG_HIDDEN);
    }

    // ---- over the picture, text only
    const int vx = u->BAR + S(36);
    ot_make(&u->pop, R, i46, AX_INK, vx, S(26), S(2));
    {   // recovery splash: white text, green stripe, at the pop's spot
        u->rec_bar = flashbar(R, vx, S(26) + lv_font_get_line_height(i34) + S(10), S(56), S(5), AX_GRN);
        lv_obj_add_flag(u->rec_bar, LV_OBJ_FLAG_HIDDEN);
        ot_make(&u->rec, R, i34, AX_INK, vx, S(26), 0);
        ot_make(&u->rec_s, R, t13, AX_INK, vx + S(40), S(26) + lv_font_get_line_height(i34) + S(5), 0);
        ot_mode(&u->rec, OT_DECODE, AX_GRN), ot_mode(&u->rec_s, OT_TYPE, AX_GRN);
        ot_set(&u->rec, "RECOVERED"), ot_set(&u->rec_s, "BACK IN THE AIR");
        ot_hide(&u->rec, true), ot_hide(&u->rec_s, true);
        // 4.3: after a crash, four seconds of real flight: STILL I RISE. Big, white, each letter rising up out of
        // the stripe one after another, then drifting on upward as it fades
        static const char RISE[] = "STILL I RISE";
        lv_obj_set_y(u->rec_bar, S(26) + lv_font_get_line_height(i46) + S(10));
        int xx = vx;
        u->rise_y = S(26);
        for (int i = 0; RISE[i] && u->rise_n < 16; i++) {
            const char c[2] = {RISE[i], 0};
            lv_obj_t *l = txt(R, i46, AX_INK, xx, u->rise_y, c);
            lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
            u->rise_x[u->rise_n] = (int16_t)xx;
            u->rise[u->rise_n++] = l;
            xx += lv_font_get_glyph_width(i46, (uint8_t)RISE[i], (uint8_t)RISE[i + 1]);
        }
    }
    u->pop_bar = flashbar(R, vx, S(26) + lv_font_get_line_height(i46) + S(10), S(28), S(5), AX_RED);
    ot_make(&u->pop_s, R, i20, AX_INK, vx + S(40), S(26) + lv_font_get_line_height(i46) + S(2), S(1));
    subcard_make(&u->card, R, fhd, vx, u->SH);
    alert_make(&u->al, R, i34, t13, vx, u->SH, s);
    fr0g_alert_no_batt = true;
    {   // low battery, persistent and calm: a stripe, BAT LOW, and the time left rolling down second by second
        const int y = u->SH - S(176), bw = S(4), gap = S(10);
        const int lh = lv_font_get_line_height(i26);
        u->bat_h = lh * 5 / 8;
        u->bat_bar = fill(R, vx, y + lh - i26->base_line - u->bat_h + S(1), bw, u->bat_h, AX_ORG);
        lv_obj_add_flag(u->bat_bar, LV_OBJ_FLAG_HIDDEN);
        ot_make(&u->bat_big, R, i26, AX_INK, vx + bw + gap, y, 0);
        ot_mode(&u->bat_big, OT_DECODE, AX_ORG);
        ot_hide(&u->bat_big, true);
        const int tx = vx + bw + gap + tw(i26, "BAT LOW") + S(20);
        u->bat_pill = fill(R, tx - S(7), 0, S(10), S(10), AX_ORG);   // sized once the odometer exists
        lv_obj_set_style_radius(u->bat_pill, S(3), 0);
        u->bat_shine = fill(u->bat_pill, -S(20), 0, S(7), S(60), lv_color_hex(0xFFE2B8));
        lv_obj_add_flag(u->bat_shine, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(u->bat_pill, LV_OBJ_FLAG_HIDDEN);
        odo_make(&u->bat_t, R, i26, AX_BG, tx, y + lh - i26->base_line, tx + S(80), false, true);
        lv_obj_add_flag(u->bat_t.box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_update_layout(u->bat_t.box);
        lv_obj_set_y(u->bat_pill, lv_obj_get_y(u->bat_t.box) - S(4));
        lv_obj_set_height(u->bat_pill, u->bat_t.ch + S(8));
    }
    {   // 5.6 low cell readout (see bw_tick)
        const int k = fhd ? 1 : 0;
        u->bw_pw = S(11), u->bw_ph = S(7), u->bw_sl = S(4);
        pip_make(k, u->bw_pw, u->bw_ph, u->bw_sl);
        u->bw_y = u->SH - S(44);
        for (int i = 0; i < BW_N; i++) {
            u->bw_p[i] = mkimg(R, &d_pip[k], 0, u->bw_y, u->bw_pw + u->bw_sl, u->bw_ph);
            lv_obj_set_style_img_recolor_opa(u->bw_p[i], LV_OPA_COVER, 0);
            lv_obj_set_style_img_recolor(u->bw_p[i], AX_INK, 0);
        }
        u->bw_c = mkrect(R, 0, 0, 1, 1, AX_INK, 0);
        const int ny = u->bw_y - S(6) - lv_font_get_line_height(i34);
        mkot(&u->bw_v, R, i34, AX_INK, 0, ny, "");
        u->bw_u = mklab(R, i20, lv_color_hex(0x9AA3B0), 0, ny + (lv_font_get_line_height(i34) - i34->base_line) - (lv_font_get_line_height(i20) - i20->base_line), "V");
        lv_obj_update_layout(u->bw_u);
        u->bw_uy = lv_obj_get_y(u->bw_u);
    }
    const int rx = (u->SW - S(FG_W)) / 2;   // 5.3: the report is centred on the picture
    u->rc_bar = flashbar(R, rx, S(104), S(22), S(6), AX_RED);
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
    {   // 4.9 flight graph: three lanes, each with a legend row under it (solid swatches + white words)
        const int gy = S(RP_GRAPH_Y);
        u->cfg = lv_canvas_create(R);
        u->fg.b = b_fg[fhd], u->fg.w = S(FG_W), u->fg.h = S(FG_H);
        lv_canvas_set_buffer(u->cfg, b_fg[fhd], u->fg.w, u->fg.h, LV_IMG_CF_TRUE_COLOR_ALPHA);
        lv_obj_set_pos(u->cfg, rx, gy);
        lv_obj_add_flag(u->cfg, LV_OBJ_FLAG_HIDDEN);
        static const char *LW[3][2] = {{"THROTTLE", "CELL 3.3-4.3V"}, {"VIDEO", "RADIO LQ"}, {"G-FORCE", ""}};
        const lv_color_t LC[3][2] = {{AX_CYA, AX_INK}, {AX_GRN, AX_INK}, {AX_PUR, AX_INK}};
        int n = 0;
        for (int k = 0; k < 3; k++) {
            const int ly = gy + k * S(FG_LS) + S(FG_LH) + S(5);
            int x = rx;
            for (int j = 0; j < 2; j++) {
                if (!LW[k][j][0])
                    continue;
                u->fg_l[n++] = fill(R, x, ly + S(6), S(10), S(4), LC[k][j]);
                u->fg_l[n++] = txt(R, t13, AX_INK, x + S(15), ly, LW[k][j]);
                x += S(15) + tw(t13, LW[k][j]) + S(18);
            }
            if (k == 1) {
                u->fg_l[n++] = fill(R, x, ly + S(6), S(10), S(4), AX_RED);
                u->fg_l[n++] = txt(R, t13, AX_INK, x + S(15), ly, "DROPOUT");
            }
            if (k == 2) {
                u->fg_l[n++] = txt(R, t13, AX_INK, x, ly, "");   // 12: the peak
                u->fg_l[n++] = rlab(R, t13, AX_INK, rx + S(FG_W), ly, S(120));   // 13: flight time
            }
        }
        u->fg_n = n;
        for (int i = 0; i < n; i++) {
            lv_obj_update_layout(u->fg_l[i]);   // (x reads 0 before a layout pass)
            u->fg_x[i] = lv_obj_get_x(u->fg_l[i]);
            lv_obj_add_flag(u->fg_l[i], LV_OBJ_FLAG_HIDDEN);
        }
        u->fg_vw = S(15) + tw(t13, "VIDEO") + S(18), u->fg_shift = 0;   // analog: the LINK legend closes up
    }
    liv_make(fhd, u, L, Rb, Lc, Rc);   // 6.0: on top of the bars' own content, under every overlay
    cab_create(fhd, R), cab_show(fhd, false);   // 7.0
    slick_make(u, fhd, R, lb, t11, t12, t13, i20, i20, F(fr0g_tbi_34, fr0g_tbi_51), F(fr0g_tbi_39, fr0g_tbi_51), F(fr0g_tbi_46, fr0g_tbi_69), rx);
    dos_make(&u->dos, R, fhd, u->SW, u->SH);
    u->race = race_create(R, u->SW, u->SH, u->s);   // 11.4
    menu_make(&u->menu, R, fhd, u->SW, u->SH);
    ot_mode(&u->pop, OT_DECODE, AX_RED), ot_mode(&u->pop_s, OT_DECODE, AX_CYA);
    ot_mode(&u->al.big, OT_DECODE, AX_YEL), ot_mode(&u->al.sub, OT_TYPE, AX_RED);
    ot_mode(&u->rc_h, OT_TYPE, AX_INK), ot_mode(&u->rc_t, OT_DECODE, AX_RED), ot_mode(&u->rc_c, OT_TYPE, AX_RED);
    for (int i = 0; i < 6; i++)
        ot_mode(&u->rc_l[i], OT_TYPE, AX_RED), ot_mode(&u->rc_v[i], OT_DECODE, AX_CYA);
    otxt_t *hide[] = {&u->rc_h, &u->rc_t, &u->rc_c, &u->pop, &u->pop_s};
    for (size_t i = 0; i < sizeof(hide) / sizeof(hide[0]); i++)
        ot_hide(hide[i], true);
    for (int i = 0; i < 6; i++)
        ot_hide(&u->rc_l[i], true), ot_hide(&u->rc_v[i], true);
    lv_obj_add_flag(u->pop_bar, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    mk = NULL;
    // 7.4: what goes dark while he fights: the motors on the left, the log on the right. The sticks stay (8.3)
    u->dark[0] = fill(R, 0, S(490), u->BAR, S(584) - S(490), AX_BG);
    u->dark[1] = fill(R, u->SW - u->BAR, S(522), u->BAR, S(644) - S(522), AX_BG);
    lv_obj_update_layout(R);
    for (int k = 0; k < 2; k++) {   // 10.4: and the sticks too, if he wants it slim
        lv_area_t a, r;
        lv_obj_get_coords(k ? u->slotR[0] : u->slotL[0], &a), lv_obj_get_coords(R, &r);
        u->dark[2 + k] = fill(R, k ? u->SW - u->BAR : 0, a.y1 - r.y1, u->BAR, S(172), AX_BG);
    }
    for (int k = 0; k < 4; k++)
        lv_obj_add_flag(u->dark[k], LV_OBJ_FLAG_HIDDEN);
    a_made[fhd] = true;
#undef S
#undef F
}

static void push(float *v, int n, float x) {
    memmove(v, v + 1, sizeof(float) * (n - 1));
    v[n - 1] = x;
}
// ignition sweep: up, hold, down (a cluster's needle sweep), 0..1
static float sweep(int32_t el) {
    if (el < 0)
        return 0;
    if (el < 420)
        return ease_out(el / 420.0f);
    if (el < 600)
        return 1;
    if (el < 1150)
        return 1 - ease_io((el - 600) / 550.0f);
    return 0;
}

// ---- 4.7 flight graph: throttle as solid columns, cell voltage as a line, the whole flight squeezed to
// FG_N samples (the recorder halves its resolution whenever it fills). Hard-edged pixels only (fully opaque
// or fully clear) so nothing soft gets blended over the video.
#define FG_N 120
static float fg_thr[FG_N], fg_cell[FG_N], fg_lq[FG_N], fg_vq[FG_N], fg_g[FG_N];
static int fg_n, fg_step = 250, fg_t10;
static uint32_t fg_last;
static float fg_pk;
static void fg_record(uint32_t ms, bool armed, bool arm_edge) {
    if (arm_edge)
        fg_n = 0, fg_step = 250, fg_last = ms - 1000, fg_pk = 1;
    if (armed)
        fg_t10 = D.tenths;
    if (!armed || ms - fg_last < (uint32_t)fg_step)
        return;
    fg_last = ms;
    if (fg_n == FG_N) {   // full: halve the resolution (keeping the extremes), double the step
        for (int i = 0; i < FG_N / 2; i++) {
            const int a = 2 * i, b = a + 1;
            fg_thr[i] = fmaxf(fg_thr[a], fg_thr[b]), fg_cell[i] = fminf(fg_cell[a], fg_cell[b]);
            fg_lq[i] = fminf(fg_lq[a], fg_lq[b]), fg_vq[i] = fminf(fg_vq[a], fg_vq[b]);
            fg_g[i] = fabsf(fg_g[a] - 1) > fabsf(fg_g[b] - 1) ? fg_g[a] : fg_g[b];
        }
        fg_n = FG_N / 2, fg_step *= 2;
    }
    const float g = D.g10 / 10.0f;
    fg_thr[fg_n] = (float)D.thr, fg_cell[fg_n] = D.cv / 100.0f, fg_lq[fg_n] = (float)D.lq;
    fg_vq[fg_n] = (float)FG.vlq, fg_g[fg_n] = g, fg_n++;
    fg_pk = fmaxf(fg_pk, g);
}
static inline void fg_px(f3cv_t *c, int x, int y, lv_color_t col) {
    if (x < 0 || y < 0 || x >= c->w || y >= c->h)
        return;
    col.ch.alpha = 0xFF;
    c->b[y * c->w + x] = col;
}
static void fg_rect(f3cv_t *c, int x0, int y0, int x1, int y1, lv_color_t col) {
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            fg_px(c, x, y, col);
}
// a 2-px line with a dark keyline through py[0..m), hard edged
static void fg_line(f3cv_t *c, const int *py, int m, float cw, float s, lv_color_t col) {
    for (int pass = 0; pass < 2; pass++) {
        const int th = pass ? (int)fmaxf(2, 2 * s) : (int)fmaxf(4, 4 * s);
        const lv_color_t cc = pass ? col : AX_BG;
        for (int i = 0; i + 1 < m; i++) {
            const int xa = (int)((i + 0.5f) * cw), xb = (int)((i + 1.5f) * cw);
            for (int x = xa; x <= xb; x++) {
                const float t = xb > xa ? (float)(x - xa) / (xb - xa) : 0;
                const int yc = (int)lrintf(py[i] + (py[i + 1] - py[i]) * t), ylo = yc - th / 2;
                fg_rect(c, x - (pass ? 0 : 1), ylo, x + 1, ylo + th, cc);
            }
        }
        if (m >= 1) {   // the pen
            const int x = (int)((m - 0.5f) * cw), r = pass ? (int)(2 * s) : (int)(3 * s);
            fg_rect(c, x - r, py[m - 1] - r, x + r + 1, py[m - 1] + r + 1, cc);
        }
    }
}
// three lanes, each revealed left to right a moment after the one above (p[k] 0..1):
//   POWER  throttle columns (cyan), cell voltage line (white, 3.3..4.3 V)
//   LINK   video signal columns (green, 0..8; HDZero only), radio LQ line (white), red ticks under dropouts
//   G      columns up/down from a 1 G line (violet), the peak marked
static void fg_draw(ax_t *u, const float *p) {
    f3cv_t *c = &u->fg;
    const float s = u->s;
    lv_color_t clr = AX_BG;
    clr.ch.alpha = 0;
    for (int i = 0; i < c->w * c->h; i++)
        c->b[i] = clr;
    const int n = fg_n, W = c->w, LH = (int)(FG_LH * s), LS = (int)(FG_LS * s), pad = (int)(3 * s);
    if (n < 2)
        return;
    const float cw = (float)W / n;
    const int bw = cw >= 3 * s ? (int)(cw - 1 * s) : (int)fmaxf(1, cw);
    int py[FG_N];
    for (int k = 0; k < 3; k++) {
        const int y0 = k * LS, top = y0 + pad, bot = y0 + LH - pad;
        for (int x = 0; x < W; x += (int)(4 * s))   // floor
            fg_px(c, x, y0 + LH - 1, AX_DIM);
        const int m = (int)(clampf(p[k]) * n + 0.5f);
        for (int i = 0; i < m; i++) {
            const int x0 = (int)(i * cw);
            if (k == 0) {
                const int h = (int)lrintf(clampf(fg_thr[i] / 100.0f) * (bot - top));
                const lv_color_t col = lv_color_mix(AX_CYA, lv_color_mix(AX_CYA, AX_BG, 120), (uint8_t)(255 * clampf(fg_thr[i] / 70.0f)));
                fg_rect(c, x0, bot - h, x0 + bw, bot, col);
                fg_rect(c, x0, bot - h, x0 + bw, bot - h + (int)fmaxf(1, s), AX_INK);
                py[i] = bot - (int)lrintf(clampf((fg_cell[i] - 3.3f) / 1.0f) * (bot - top));
            } else if (k == 1) {
                if (fg_vq[i] >= 0) {
                    const float v = fg_vq[i] / 8.0f;
                    const int h = (int)lrintf(clampf(v) * (bot - top));
                    const lv_color_t col = v >= 0.85f ? AX_GRN : v >= 0.6f ? AX_YEL : AX_RED;
                    fg_rect(c, x0, bot - h, x0 + bw, bot, lv_color_mix(col, AX_BG, 200));
                    fg_rect(c, x0, bot - h, x0 + bw, bot - h + (int)fmaxf(1, s), col);
                }
                py[i] = bot - (int)lrintf(clampf(fg_lq[i] / 100.0f) * (bot - top));
                if (fg_lq[i] < 70 || (fg_vq[i] >= 0 && fg_vq[i] < 4))   // a dropout: red tick under the floor
                    fg_rect(c, x0, y0 + LH + (int)(1 * s), x0 + (int)fmaxf(bw, 2 * s), y0 + LH + (int)(4 * s), AX_RED);
            } else {
                float span = 0.6f;
                for (int j = 0; j < n; j++)
                    span = fmaxf(span, fabsf(fg_g[j] - 1) * 1.1f);
                const int yb = (top + bot) / 2;
                const int yv = yb - (int)lrintf(clampf((fg_g[i] - 1) / span * 0.5f + 0.5f) * (bot - top)) + (bot - top) / 2;
                const lv_color_t col = lv_color_mix(AX_PUR, lv_color_mix(AX_PUR, AX_BG, 110), (uint8_t)(255 * clampf(fabsf(fg_g[i] - 1) / span)));
                fg_rect(c, x0, yv < yb ? yv : yb, x0 + bw, (yv < yb ? yb : yv) + 1, col);
                fg_rect(c, x0, yv, x0 + bw, yv + (int)fmaxf(1, s), AX_INK);
                if (fg_g[i] >= fg_pk - 0.001f && fg_pk > 1.2f) {   // the peak
                    const int r = (int)(3 * s), xc = x0 + bw / 2;
                    fg_rect(c, xc - r, yv - 2 * r - (int)(2 * s), xc + r + 1, yv - (int)(2 * s), AX_INK);
                }
            }
        }
        if (k == 1) {   // the 1 G line lives in lane 2; here the LQ line
            fg_line(c, py, m, cw, s, AX_INK);
        } else if (k == 0)
            fg_line(c, py, m, cw, s, AX_INK);
        else {
            const int yb = (top + bot) / 2;
            for (int x = 0; x < W; x += (int)(3 * s))
                fg_px(c, x, yb, AX_INK);
        }
    }
    lv_obj_invalidate(u->cfg);
}

static bool arc_was = true;
// 7.4: between two whole pictures only the sticks move, and since 8.3 they always do. False = there is nothing to draw
bool fr0g_apex_sticks(uint32_t ms) {
    bool any = false;
    const bool fight = fr0g_ar_fighting();
    for (int f = 0; f < 2; f++) {
        ax_t *u = &A[f];
        if (!a_made[f] || lv_obj_has_flag(u->root, LV_OBJ_FLAG_HIDDEN) || lv_obj_has_flag(lv_obj_get_parent(u->root), LV_OBJ_FLAG_HIDDEN))
            continue;
        if (fight)   // the muzzle flash on the frog's face can't wait
            any |= arc_was ? cab_light(f) : pilot_relight(f);
        if (arc_was)
            cab_sticks(f, ms);
        else
            gimbal_draw(&u->gm[0]), gimbal_draw(&u->gm[1]);
        race_draw(u->race, ms, (D.flags & 1) != 0, false);   // 11.5: the lap clock runs with the sticks, 60 times a second
        any = true;
    }
    return any;
}
void fr0g_apex_tick(uint32_t ms, int64_t card_t, bool show) {
    fr0g_modes_io(ms, (D.flags & 1) != 0);
    for (int f = 0; f < 2; f++)
        if (a_made[f])
            set_hidden(A[f].root, !show);
    if (!show)
        return;
    static uint32_t last_ms = 0;
    const float dt = last_ms && ms - last_ms < 300 ? (ms - last_ms) / 1000.0f : 0.033f;
    last_ms = ms;
    const bool armed = D.flags & 1, air = D.flags & 32;
    const bool liv_on = false;   // 6.5: 4-2 runs the black Apex look now (the livery is out of rotation)
    // 7.1: Retro (the pixel cabinet) or Apex (the black bars), picked in the theme menu while the quad starts up
    const bool arc_on = fr0g_menu_theme(ms, armed) == THEME_RETRO;
    if (arc_on != arc_was) {   // Apex's bars only draw what has moved: after a change, everything has
        arc_was = arc_on;
        for (int f = 0; f < 2; f++)
            A[f].g_sig = A[f].rot_sig = -1e9f, A[f].gm[0].lx = A[f].gm[1].lx = 9;
    }
    const bool own_bars = liv_on || arc_on;               // Apex's own bar content is skipped under either
    // 7.4: while he fights monsters, the motors and the log are out of sight, and cost nothing
    const bool fight = fr0g_ar_fighting();
    for (int f = 0; f < 2; f++)
        if (a_made[f])
            for (int k = 0; k < 4; k++) {
                const bool dark = fight && !own_bars && k < 2;   // 11.5: the sticks are always there
                if (lv_obj_has_flag(A[f].dark[k], LV_OBJ_FLAG_HIDDEN) == dark)
                    set_hidden(A[f].dark[k], !dark);
            }
    for (int f = 0; f < 2; f++) {   // 4.5: right bar reaches over the black sliver at the picture's edge
        ax_t *g = &A[f];
        // 4.8: 5 px on HDZero, 10 on analog (the analog overlay sits ~4 px right of the picture and its edge
        // fades), and everything on the right bar's inner edge (skin stripes, bands, arming light) moves with it
        const int want = (int)lrintf((D.analog ? 10 : 5) * g->s);
        if (!a_made[f] || g->gap_now == want)
            continue;
        const int xR = g->SW - g->BAR;
        lv_obj_set_pos(g->gapf, xR - want, 0), lv_obj_set_width(g->gapf, want);
        lv_obj_set_pos(g->gapl, xR - want, 0);
        lv_obj_set_x(g->col[1], xR - want), lv_obj_set_x(g->scan[1], xR - want);
        lv_obj_set_x(g->hz[2], xR - want), lv_obj_set_x(g->hz[3], xR - want);
        g->gap_now = want;
    }
    static float thr_s = 0, g_s = 1, da_s = 0, rfull = 45000;
    {
        static char rf_name[8] = "";
        if (strncmp(rf_name, D.name, sizeof(rf_name) - 1)) {
            snprintf(rf_name, sizeof(rf_name), "%s", D.name);
            // whoops spin hard (1S/2S high KV), 3.5" less, 5" least
            rfull = strstr(D.name, "4-") || strstr(D.name, "5-") ? 45000 : strstr(D.name, "6-") ? 34000 : 26000;
        }
    }
    const float k77 = 1 - expf(-dt / 0.077f);   // same feel as 0.35 per 30 Hz frame, at any frame rate
    // 4.2: throttle straight from the radio when its sticks are coming in (~66 Hz): quicker, smoother
    const bool rs = fr0g_rs_fresh();
    const float thr_in = rs ? (fr0g_rs(1) + 1) * 50 : (float)D.thr;
    thr_s += (thr_in - thr_s) * (rs ? 1 - expf(-dt / 0.035f) : k77);
    g_s += (D.g10 / 10.0f - g_s) * k77;
    da_s += (D.da - da_s) * (1 - expf(-dt / 0.25f));   // amps settle over a quarter second: readable, still live
    int mavg = 0;
    for (int k = 0; k < 4; k++) {
        mavg += D.mot[k] / 4;
        if (D.mot[k] > rfull)
            rfull = D.mot[k];
    }

    // arming edge: the tally flashes, a light runs down the inner edges
    static bool was_armed = false;
    static uint32_t arm_ms = 0;
    if (armed && !was_armed)
        arm_ms = ms ? ms : 1;
    fg_record(ms, armed, armed && !was_armed);
    was_armed = armed;
    const uint32_t since_arm = arm_ms ? ms - arm_ms : 99999;
    // a new peak G this flight: its readout lights up white for a moment
    static int pk_last = 0;
    static uint32_t pk_ms = 0;
    if (F3.peak_g10 > pk_last && F3.peak_g10 >= 20)
        pk_ms = ms ? ms : 1;
    pk_last = F3.peak_g10;
    const bool pk_new = pk_ms && ms - pk_ms < 700;

    // boot: gauge sweep and the motor chirp in Betaflight order
    const int32_t bt = BOOT.show ? (int32_t)(ms - BOOT.ms0) : 99999;
    const float sw_t = sweep(bt - DOS_T_LOAD), sw_g = sweep(bt - DOS_T_LOAD - 90);   // with the console's LOADING bar

    // ---- LEDs: instant on, ~110 ms afterglow off; throttle peak-hold falls after a second
    {
        const float dthr = fmaxf(clampf(thr_s / 100.0f), sw_t), dg = fmaxf(clampf(g_s / 5.0f), sw_g);
        const float dec = expf(-dt / 0.11f);
        const float hdec = expf(-dt / 0.14f);
        for (int j = 0; j < NT; j++) {
            const float tg = clampf(dthr * NT - j);
            if (tg > 0.5f && led_t[j] < 0.5f)
                led_hot[j] = 1;   // 6.5: it just lit
            led_hot[j] *= hdec;
            if (led_hot[j] < 0.02f)
                led_hot[j] = 0;
            led_t[j] = fmaxf(tg, led_t[j] * dec);
            if (led_t[j] < 0.02f)
                led_t[j] = 0;
        }
        {   // 6.5: a punch (throttle climbing faster than ~3 full scales a second) lights the arc up for a moment
            static float lthr = 0;
            const float rate = dt > 0.0005f ? (clampf(thr_s / 100.0f) - lthr) / dt : 0;
            lthr = clampf(thr_s / 100.0f);
            if (rate > 3.0f)
                thr_punch = fmaxf(thr_punch, clampf((rate - 3.0f) / 4.0f));
            thr_punch *= expf(-dt / 0.25f);
            if (thr_punch < 0.02f)
                thr_punch = 0;
        }
        for (int j = 0; j < NG; j++) {
            const float tg = clampf(dg * NG - j);
            led_g[j] = fmaxf(tg, led_g[j] * dec);
            if (led_g[j] < 0.02f)
                led_g[j] = 0;
        }
        static float pk = 0;
        static uint32_t pk_until = 0;
        const float rthr = clampf(thr_s / 100.0f);
        if (rthr >= pk)
            pk = rthr, pk_until = ms + 1000;
        else if ((int32_t)(ms - pk_until) > 0)
            pk = fmaxf(rthr, pk - 0.6f * dt);
        const int top = (int)(dthr * NT - 0.5f);   // highest segment that is on
        const int ps = (int)(pk * NT - 0.5f);
        pk_seg_t = ps > top && ps < NT && (bt < DOS_T_LOAD || bt > DOS_T_LOAD + 1150) ? ps : -1;
        spr_thr_pk = pk;
        const int gp = (int)(clampf(F3.peak_g10 / 50.0f) * NG - 0.5f);
        pk_seg_g = F3.peak_g10 > 12 && gp >= 0 ? gp : -1;
    }

    // ---- motors: speed follows RPM, inertia up and (longer) down, chirp on boot
    {
        for (int k = 0; k < 4; k++) {
            const int r = D.mot[MORD[k]];
            rot_f[k] = clampf(r / rfull);
            rot_lag[k] = armed && mavg > 3000 && r < mavg * 85 / 100;
            const float tgt = r > 300 ? 6.2831853f * (0.55f + 2.6f * rot_f[k]) : 0;
            const float tau = tgt > rot_om[k] ? 0.12f : 0.5f;
            rot_om[k] += (tgt - rot_om[k]) * (1 - expf(-dt / tau));
            if (tgt == 0 && rot_om[k] < 0.2f)
                rot_om[k] = 0;
            const int sd = (D.flags & 64) ? -RG[k].dir : RG[k].dir;   // crash mode runs the motors backwards
            float ang = rot_ang[k] + sd * rot_om[k] * dt;
            // the chirp: Betaflight motor m (0..3) twitches a third of a turn and its ring flicks full
            static float blip_e[4];
            const int m = MORD[k];
            const float p = (bt - (DOS_T_MOT + DOS_CHIRP0 + m * DOS_CHIRP_STEP)) / 420.0f;   // with the console's MOTORS line
            if (p >= 0 && p <= 1.2f && !armed) {
                const float e = ease_io(p);
                ang += RG[k].dir * 2.0943951f * (e - blip_e[k]);
                blip_e[k] = e;
                rot_blip[k] = p <= 1 ? sinf(3.1415927f * p) : 0;
            } else
                blip_e[k] = 0, rot_blip[k] = 0;
            rot_ang[k] = fmodf(ang, 6.2831853f);
        }
    }

    // histories
    static uint32_t h8 = 0, h2 = 0;
    static int h8n = 0, h2n = 0;   // 6.2: bumps each sample (the Arcade bars redraw their traces on it)
    if (ms - h8 >= 125) {
        h8 = ms, h8n++;
        push(h_g, HN, D.g10 / 10.0f), push(h_thr, HN, D.thr), push(h_lq, HN, D.lq);
        static int ev_seq = -1;
        memmove(h_ev, h_ev + 1, HN - 1);
        h_ev[HN - 1] = ev_seq >= 0 && ev_seq != F3.pop_seq ? (uint8_t)(F3.pop_kind + 1) : 0;
        ev_seq = F3.pop_seq;
    }
    if (ms - h2 >= 500) {
        h2 = ms, h2n++;
        push(h_cell, HN, D.cv / 100.0f);
        push(h_da, 24, D.da / 10.0f);
        memmove(h_hd, h_hd + 1, sizeof(int) * 25);
        h_hd[25] = FG.vlq;
    }
    static bool hist_init = false;
    if (!hist_init && D.cv > 0) {
        for (int i = 0; i < HN; i++)
            h_cell[i] = D.cv / 100.0f, h_lq[i] = D.lq, h_g[i] = 1;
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
    // 4.1: "back in the air" has to be proven: crash mode off, armed, upright, throttle on for four seconds in
    // total, and the quad has to have moved (attitude swung 15 degrees or the G left 0.6..1.4)
    static int rst = 0, r0 = 0, p0 = 0;
    static uint32_t rst_ms = 0, rec_ms = 0, fly_acc = 0, low_ms = 0;
    static bool moved = false;
    const bool inv = D.roll > 1100 || D.roll < -1100 || D.pitch > 1100 || D.pitch < -1100;
    const bool upright = D.roll < 600 && D.roll > -600 && D.pitch < 600 && D.pitch > -600;
    if (crash && inv) {
        if (rst != 1)
            rst = 1, rst_ms = ms ? ms : 1;
    } else if (rst == 1 && !inv)
        rst = 2, rst_ms = ms ? ms : 1;
    if (rst == 2 && !crash && armed)
        rst = 3, rst_ms = ms ? ms : 1, fly_acc = 0, moved = false, low_ms = 0;
    if (rst == 3) {
        if (crash || inv || !armed)
            fly_acc = 0, moved = false, rst = crash ? 2 : 3;   // flipped again: the crash branch above takes it
        else if (upright && D.thr >= 20) {
            if (!fly_acc)
                r0 = D.roll, p0 = D.pitch;
            fly_acc += (uint32_t)(dt * 1000);
            low_ms = 0;
            moved |= D.roll - r0 > 150 || r0 - D.roll > 150 || D.pitch - p0 > 150 || p0 - D.pitch > 150 || D.g10 >= 14 || D.g10 <= 6;
            if (fly_acc >= 4000 && moved)   // 4.3: four seconds airborne
                rst = 0, rec_ms = ms ? ms : 1;
        } else if (D.thr < 10) {   // throttle chopped for a moment: start counting again
            if (!low_ms)
                low_ms = ms ? ms : 1;
            if (ms - low_ms > 400)
                fly_acc = 0, moved = false;
        }
    }
    if (rst && ms - rst_ms > 60000)
        rst = 0, rst_ms = 0;
    if (!rst)
        rst_ms = 0;
    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;

    // ---- the words and numbers
    char nm[12], thr[40], gb[12], mv[4][8], gv[12], gpk[16], tim[12], timt[6], cell[12], draw[12], mah[12], hdv[8], hd2[16];
    char rc2[32], lq[8], vtx[16], core[8], gch[16];
    snprintf(nm, sizeof(nm), "%s", cn[0] ? cn : "?");
    {   // throttle in three fixed slots, leading zeros dimmed; the ignition sweep counts it up and back
        const int tv = (int)lrintf(fmaxf(thr_s, sw_t * 100));
        if (tv >= 100)
            snprintf(thr, sizeof(thr), "100");
        else if (tv >= 10)
            snprintf(thr, sizeof(thr), "#" ZERO_HEX " 0#%d", tv);
        else
            snprintf(thr, sizeof(thr), "#" ZERO_HEX " 00#%d", tv < 0 ? 0 : tv);
        const float g = fmaxf(g_s, sw_g * 5);
        const int g10 = (int)(g * 10 + 0.5f);
        snprintf(gb, sizeof(gb), "%d.%d", g10 / 10, g10 % 10);
    }
    for (int k = 0; k < 4; k++) {
        const int r = D.mot[MORD[k]];
        snprintf(mv[k], 8, "%d.%d", r / 1000, (r % 1000) / 100);
    }
    snprintf(gv, sizeof(gv), "%d.%d", D.g10 / 10, D.g10 % 10);
    snprintf(gpk, sizeof(gpk), "PK %d.%d", F3.peak_g10 / 10, F3.peak_g10 % 10);
    snprintf(tim, sizeof(tim), "%d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
    snprintf(timt, sizeof(timt), ".%d", D.tenths % 10);
    fr0g_race_bar_t race;   // racing: the lap instead of the flight, and the race where the parts are
    const bool racing = fr0g_race_bar(ms, armed, &race);
    const int tenths = racing ? (int)(race.clock / 100) : D.tenths;
    if (racing) {
        snprintf(tim, sizeof(tim), "%d:%02d", tenths / 600, (tenths / 10) % 60);
        snprintf(timt, sizeof(timt), ".%02d", (int)(race.clock / 10 % 100));
    }
    {   // cell: the smoothed value with a little hysteresis, so the last digit doesn't chatter
        static int cv_shown = -1;
        const float cvs = fr0g_batt_cv();
        const int cvi = cvs > 0 ? (int)lrintf(cvs * 100) : D.cv;
        if (cv_shown < 0 || cvi > cv_shown + 1 || cvi < cv_shown - 1 || (cvi != cv_shown && ms % 1000 < 40))
            cv_shown = cvi;
        snprintf(cell, sizeof(cell), "%d.%02d", cv_shown / 100, cv_shown % 100);
    }
    {
        const int da = (int)lrintf(da_s);
        snprintf(draw, sizeof(draw), "%d.%d", da / 10, da % 10);
    }
    if (D.mah >= 1000)   // big packs: amp-hours, so the slot never grows past four characters
        snprintf(mah, sizeof(mah), "%d.%02d", D.mah / 1000, (D.mah % 1000) / 10);
    else
        snprintf(mah, sizeof(mah), "%d", D.mah);
    const bool an = D.analog;
    if (an)
        snprintf(hdv, sizeof(hdv), "%s", FG.ch), snprintf(hd2, sizeof(hd2), "ANALOG");
    else if (FG.vlq >= 0)
        snprintf(hdv, sizeof(hdv), "%d", FG.vlq), snprintf(hd2, sizeof(hd2), "%s", FG.ch);
    else
        snprintf(hdv, sizeof(hdv), "--"), snprintf(hd2, sizeof(hd2), "%s", FG.ch);
    if (D.rssi_dbm)
        snprintf(rc2, sizeof(rc2), "%d #" UNIT_HEX " dBm#", D.rssi_dbm);
    else
        rc2[0] = '\0';
    snprintf(lq, sizeof(lq), "%d", D.lq);
    if (an)
        snprintf(vtx, sizeof(vtx), "ANALOG");
    else if (FG.vtx_temp > 0)
        snprintf(vtx, sizeof(vtx), "%d/8", FG.vtx_temp);
    else
        snprintf(vtx, sizeof(vtx), "--");
    static int core_c = -1;
    {
        const int ct = core_temp(D.wtxt);
        if (ct >= 0)
            core_c = ct;
        if (D.temp_c > 0)
            core_c = D.temp_c;
    }
    if (core_c >= 0)
        snprintf(core, sizeof(core), "%d", core_c);
    else
        snprintf(core, sizeof(core), "--");
    snprintf(gch, sizeof(gch), "%s  %s", FG.ch, an ? "ANALOG" : "HDZ");   // the small face's space is narrow

    // ---- battery, quietly: the CELL value changes colour (steady, never flashing); each step down is announced
    // once where the alert block lives (LAND NOW again every 20 s while flying), then it lives in the CELL
    // row: a stripe tab beside it and the time left as its secondary value
    const int lbat = fr0g_low_batt(), blvl = fr0g_batt_level();
    const lv_color_t ccol = lbat == 2 || blvl >= 3 ? AX_RED : lbat || blvl == 2 ? AX_ORG : blvl == 1 ? AX_YEL : AX_INK;
    // time left: the pace estimate (seconds to 3.30 V, in 10 s steps, every 2 s) becomes a smooth countdown
    static float left_s = -1;
    static int pace_last = -1;
    static uint32_t bat_on_ms = 0;
    if (F3.pace_s >= 0 && F3.pace_s != pace_last) {
        if (left_s < 0 || fabsf(F3.pace_s - left_s) > 12)
            left_s = (float)F3.pace_s;
        else
            left_s += (F3.pace_s - left_s) * 0.3f;
    }
    pace_last = F3.pace_s;
    if (left_s > 0 && armed)
        left_s -= dt;
    if (left_s < 0 && left_s > -1)
        left_s = 0;
    // 4.4: once up it stays at least 5 s, and until the battery has read healthy for 5 s straight, so sag and
    // recovery on the throttle don't make it flicker in and out
    static uint32_t bat_low_ms = 0;
    static int bat_lvl = 0;
    if (lbat)
        bat_low_ms = ms ? ms : 1, bat_lvl = lbat > bat_lvl || !bat_on_ms ? lbat : bat_lvl;
    if (lbat && !bat_on_ms)
        bat_on_ms = ms ? ms : 1;
    else if (!lbat && bat_on_ms && ms - bat_low_ms >= 5000 && ms - bat_on_ms >= 5000)
        bat_on_ms = 0, bat_lvl = 0, left_s = F3.pace_s >= 0 ? left_s : -1;
    else if (!lbat && bat_on_ms && !armed && D.cv >= 395)   // 4.5: a fresh pack clears it at once
        bat_on_ms = 0, bat_lvl = 0, left_s = -1;
    const uint32_t bat_a = bat_on_ms ? ms - bat_on_ms : 0;
    char cell2[4] = "", bat_tm[12] = "";
    if (left_s >= 0) {
        const int sec = (int)ceilf(left_s);
        snprintf(bat_tm, sizeof(bat_tm), "%d:%02d", sec / 60, sec % 60);
    }
    const lv_color_t bcol = (lbat == 2 || bat_lvl == 2) ? AX_RED : AX_ORG;
    const char *sl[8], *sv[8];
    const int sn = fr0g_specs(cn, sl, sv, 4);
    const char *mode = (D.flags & 8) ? "ANGLE" : (D.flags & 16) ? "HORZ" : "ACRO";

    // pop: the stripe sweeps in first, the words decode behind it, the stripe pulls them away at the end
    const uint32_t pa = ms - F3.pop_ms;
    const lv_opa_t popa = F3.pop_seq == 0 ? 0 : pa < 2500 ? 255 : pa < 3000 ? (lv_opa_t)(255 * (3000 - pa) / 500) : 0;
    const float pop_w = F3.pop_seq == 0 ? 0 : pa < 170 ? ease_out(pa / 170.0f) : pa < 2600 ? 1 : 1 - ease_io((pa - 2600) / 350.0f);
    char pop[40];
    snprintf(pop, sizeof(pop), "%s%s%s", F3.pop1, F3.pop2[0] ? " " : "", F3.pop2);
    const lv_color_t pc = F3.pop_kind == F3_POP_PB ? AX_PUR : F3.pop_kind == F3_POP_ON ? AX_GRN : F3.pop_kind == F3_POP_OFF ? AX_INK : AX_RED;
    const bool rc = F3.recap, quiet = rc || fr0g_ar_tally() || fr0g_race_board();   // quiet: something else has the middle of the picture, the report or Doom's own
    pops_off = quiet;
    char rct[32];
    snprintf(rct, sizeof(rct), "%s", F3.rc_n > 0 ? F3.rc_v[0] : "--");
    char *spb = strstr(rct, " PB");
    if (spb)
        *spb = '\0';

    slick_state(ms, armed, crash, arm_ms, rc, bat_on_ms && !rc, bat_lvl > lbat ? bat_lvl : lbat);
    for (int f = 0; f < 2; f++) {
        if (!a_made[f])
            continue;
        ax_t *u = &A[f];
        if (lv_obj_has_flag(lv_obj_get_parent(u->root), LV_OBJ_FLAG_HIDDEN) && a_made[!f])
            continue;   // only the resolution on screen does the work (halves the drawing)
        const float s = u->s;
        static uint32_t menu_boot;   // the menu takes the start-up screen's place, and it doesn't come back after
        if (fr0g_menu_open())
            menu_boot = BOOT.ms0;
        u->dos.theme = arc_on ? "RETRO" : "APEX";
        const bool bt_on = dos_tick(&u->dos, ms, BOOT.show && menu_boot != BOOT.ms0, BOOT.ms0, core_c) && !quiet;
        race_draw(u->race, ms, armed, bt_on);
        menu_draw(&u->menu, ms);
        set_txt(u->name, nm);
        const char *wheel = armed ? NULL : fr0g_wheel_hint();
        set_txt(u->model, wheel ? wheel : fr0g_model(cn, an));
        // the tally: dim when safe, red when live, a double flash as it goes live
        bar_col(u->tally, !armed ? lv_color_mix(AX_RED, AX_BG, 70) : (since_arm < 70 || (since_arm >= 140 && since_arm < 210) || since_arm >= 280) ? AX_RED : lv_color_mix(AX_RED, AX_BG, 70));
        for (int i = 0; i < 2; i++) {
            const bool on = false;   // 5.3: the state frame's arming flash replaced the running light
            set_hidden(u->scan[i], !on);
            if (on)
                set_y(u->scan[i], -(int)(90 * s) + (int)lrintf((u->SH + 90 * s) * ease_io(since_arm / 520.0f)));
        }
        // 4.8: analog gets the same big stick per column as HDZero (the small pair + trace are parked)
        set_hidden(u->slotL[0], false), set_hidden(u->slotR[0], false);
        set_hidden(u->slotL[1], true), set_hidden(u->slotR[1], true);
        set_hidden(u->chd, an);
        set_txt(u->thr, thr);
        if (set_txt(u->gbig, gb)) {
            lv_obj_update_layout(u->gbig);
            lv_obj_set_x(u->gbig_u, lv_obj_get_width(u->gbig) + (int)(2 * s));
        }
        // motors
        for (int k = 0; k < 4; k++) {
            (void)mv, set_txt(u->rotv[k], "");   // 7.4: the rings say it; no numbers
        }
        {
            unsigned which = u->rot_sig < 0 ? 15 : 0;
            for (int k = 0; k < 4; k++) {
                const float at = clampf(fmaxf(rot_f[k], rot_blip[k])) * ROT_STEPS;
                if (fabsf(at - (float)u->rot_q[k]) < 0.7f && u->rot_sig >= 0)   // doesn't flicker between two
                    continue;
                which |= 1u << k, u->rot_q[k] = (int)lrintf(at);
            }
            const float sig = (crash ? 1 : 0) + (rot_lag[0] ? 2 : 0) + (rot_lag[1] ? 4 : 0) + (rot_lag[2] ? 8 : 0) + (rot_lag[3] ? 16 : 0);
            if (sig != u->rot_sig)
                which = 15;
            if (fight)
                u->rot_sig = -1;   // out of sight: all of it again afterwards
            else if (which && !own_bars)
                u->rot_sig = sig, draw_rotors(u, crash, which);
        }
        set_txt(u->gval, gv);
        set_txt(u->gpk, F3.peak_g10 > 10 ? gpk : "");
        set_tc(u->gpk, pk_new ? AX_INK : AX_PUR);
        set_txt(u->gch, gch);
        set_txt(u->grec, FG.nosd ? "NO SD" : FG.rec ? "REC" : "");
        set_tc(u->grec, FG.nosd ? AX_YEL : AX_RED);
        set_hidden(u->gdot, !FG.rec || FG.nosd || (ms % 1000) >= 650);   // the camera's REC light
        {   // 4.5: say whose battery this is (it read like the quad's)
            char gb[24];
            snprintf(gb, sizeof(gb), "GOG %s", FG.gbat);
            set_txt(u->gbat, gb);
        }
        set_tc(u->gbat, FG.gbat_low && (ms / 250) % 2 ? AX_RED : AX_DIM);
        set_txt(u->gclk, FG.clock);

        // flight time: dim while the clock is stopped, white while it runs
        set_txt(u->tim_l, racing ? race.head : "FLIGHT");
        odo_col(&u->tim, racing ? lv_color_hex(race.ink) : armed ? AX_INK : AX_DIM);
        odo_set(&u->tim, tim, ms);
        set_tc(u->tim_t, armed ? AX_DIM : AX_LINE);
        set_txt(u->tim_t, timt);
        if (lv_obj_get_x(u->tim_t) != u->tim.tw + (int)(1 * s))
            lv_obj_set_x(u->tim_t, u->tim.tw + (int)(1 * s));
        chip_set(&u->chip[0], crash ? "CRASH" : armed ? mode : "SAFE", crash ? AX_YEL : armed ? AX_INK : AX_CALM, AX_BG, ms);
        chip_set(&u->chip[1], "AIR", air ? AX_GRN : AX_TRK, air ? AX_BG : AX_DIM, ms);
        {
            const int li = fr0g_lights();
            set_hidden(u->lamp.bg, !li);
            if (li == 1)
                chip_set(&u->lamp, "HIGH BEAMS", lv_color_hex(0xFFF2C0), AX_BG, ms);
            else if (li == 2)   // red, blue, twice a second
                chip_set(&u->lamp, "POLICE", lv_color_hex(ms / 500 & 1 ? 0xE0182C : 0x2050FF), lv_color_hex(0xFFFFFF), ms);
        }
        // state skins. Crash mode: amber hazard stripes crawl round both bars (bands, inner and outer edges)
        // and the section labels go amber. Disarmed: the same frame in a calm green, drifting slowly.
        {
            const int sk = crash ? 2 : !armed ? 1 : 0;
            const int ph = sk == 2 ? (int)(ms / 40) : sk == 1 ? (int)(ms / 125) : 0;
            if (sk != u->skin) {
                for (int i = 0; i < 4; i++)
                    set_hidden(u->hz[i], true), set_hidden(u->col[i], true);   // 5.3: the state frame draws the states
                const lv_color_t lc = sk == 2 ? lv_color_mix(AX_YEL, AX_DIM, 215) : AX_DIM;
                for (int i = 0; i < u->nlab; i++)
                    set_tc(u->labs[i], lc);
                u->skin_ph = -1;
            }
            if (0 && sk && ph != u->skin_ph) {
                const lv_color_t a = sk == 2 ? AX_YEL : AX_CALM, b = sk == 2 ? AX_BG : lv_color_mix(AX_CALM, AX_BG, 70);
                const int w = (int)((sk == 2 ? 8 : 10) * s), per = 2 * w, p = ph % per;
                for (int i = 0; i < 8; i++) {
                    if (i >= 6 && sk != 2)
                        continue;
                    f3cv_t *c = i < 4 ? &u->hzc[i] : &u->colc[i - 4];
                    // edge columns run vertically; outer ones the other way round, so the frame circulates
                    const int dir = i >= 4 && (i - 4) % 2 ? -1 : 1;
                    for (int y = 0; y < c->h; y++)
                        for (int x = 0; x < c->w; x++)
                            c->b[y * c->w + x] = ((((x + y + dir * p) % per + per) % per) < w) ? a : b;
                    lv_obj_invalidate(i < 4 ? u->hz[i] : u->col[i - 4]);
                }
                u->skin_ph = ph;
            }
            u->skin = sk;
        }
        odo_set(&u->cell, cell, ms);
        odo_col(&u->cell, ccol);
        set_txt(u->cell2, cell2);
        set_tc(u->cell2, bcol);
        set_hidden(u->cell_tab, true);   // 5.9: the heartbeat tab took its place
        set_bg(u->cell_tab, bcol);
        {   // 6.4 power cluster: quad draw/mAh and charge bar; the radio's and the goggle's rows
            char pd[28];
            snprintf(pd, sizeof(pd), "%sA  %s %s", draw, mah, D.mah >= 1000 ? "Ah" : "mAh");
            set_txt(u->pw_draw, pd);
            const float cvq = fr0g_batt_cv() > 0 ? fr0g_batt_cv() : D.cv / 100.0f;
            const int fw = (int)lrintf(lv_obj_get_width(u->pw_trk) * clampf((cvq - 3.30f) / 0.90f));
            set_w(u->pw_fil, fw < 1 ? 1 : fw);
            set_bg(u->pw_fil, ccol.full == AX_INK.full ? AX_GRN : ccol);
            fr0g_pack_t pk[2];
            fr0g_packs(&pk[0], &pk[1]);
            const float pb = pw_beat(ms);
            const lv_color_t lc = crash ? lv_color_mix(AX_YEL, AX_DIM, 215) : AX_DIM;
            for (int k = 0; k < 2; k++) {
                const fr0g_pack_t *p = &pk[k];
                const bool low = p->have && p->low;
                set_tc(u->pw_lab[k], low ? lv_color_mix(AX_RED, lc, (uint8_t)(255 * (0.55f + 0.45f * pb))) : lc);
                pw_recol(u->pw_ic[k], low ? AX_RED : lc);
                char vb[12];
                if (p->plugged)
                    snprintf(vb, sizeof(vb), "PLUG");
                else if (p->have)
                    snprintf(vb, sizeof(vb), "%.1f", p->v);
                else
                    snprintf(vb, sizeof(vb), "--");
                {   // 6.9j: "PLUG" in the big italic numerals ran over the pips: small cyan text, sat on the same baseline
                    const lv_font_t *want = p->plugged ? u->pw_fsmall : u->pw_fbig;
                    if (lv_obj_get_style_text_font(u->pw_v[k], 0) != want) {
                        lv_obj_set_style_text_font(u->pw_v[k], want, 0);
                        const int yb = (int)lrintf(u->s * (165 + 21 * k));
                        lv_obj_set_y(u->pw_v[k], p->plugged ? by(want, yb) : by(want, yb + (int)lrintf(u->s)));
                    }
                }
                set_txt(u->pw_v[k], vb);
                set_tc(u->pw_v[k], p->plugged ? AX_CYA : low ? AX_RED : p->have ? AX_INK : AX_LINE);
                const int lit = p->have ? (int)(p->pct * 5 + 0.5f) : 0;
                const lv_color_t pc = p->plugged ? AX_CYA : p->pct <= 0.25f ? AX_ORG : AX_GRN;
                for (int i = 0; i < 5; i++) {
                    set_hidden(u->pw_pip[k][i], low);
                    set_bg(u->pw_pip[k][i], i < lit ? pc : AX_TRK);
                }
                char lw[16];
                if (low)
                    snprintf(lw, sizeof(lw), "LOW %d%%", (int)lrintf(p->pct * 100));
                else
                    lw[0] = 0;
                set_txt(u->pw_low[k], lw);
                set_hidden(u->pw_tab[k], !low), set_hidden(u->pw_gl[k], !low);
                if (low) {
                    set_opa_txt(u->pw_low[k], 0.55f + 0.45f * pb);
                    set_opa_bg(u->pw_tab[k], 0.45f + 0.55f * pb);
                    set_opa_img(u->pw_gl[k], 0.15f + 0.75f * pb);
                }
            }
        }
        set_txt(u->draw, draw);
        odo_set(&u->mah, mah, ms);
        set_txt(u->mah_u, D.mah >= 1000 ? "Ah" : "mAh");
        {
            const int mx = lv_obj_get_x(u->mah.box) + u->mah.tw + (int)(3 * s);
            if (lv_obj_get_x(u->mah_u) != mx)
                lv_obj_set_x(u->mah_u, mx);
        }
        set_txt(u->hdv, hdv);
        set_txt(u->hdv_u, an ? "" : "/8");
        set_txt(u->hd2, hd2);
        if (lv_obj_get_x(u->hdv) != u->hdv_x[an])
            lv_obj_set_x(u->hdv, u->hdv_x[an]);
        set_tc(u->hdv, an ? AX_INK : FG.vlq >= 7 ? AX_GRN : FG.vlq >= 5 ? AX_YEL : AX_RED);
        set_txt(u->rc2, rc2);
        odo_set(&u->lq, lq, ms);
        odo_col(&u->lq, D.lq < 70 ? AX_YEL : AX_INK);
        set_txt(u->vtx_v, vtx);
        set_tc(u->vtx_v, FG.vtx_temp >= 7 ? AX_RED : FG.vtx_temp >= 5 ? AX_YEL : an ? AX_DIM : AX_INK);
        odo_set(&u->core, core, ms);
        odo_col(&u->core, core_c > 80 ? AX_RED : AX_INK);

        // log: the newest line types on behind a red tab, lines fade back as they age, values in grey
        for (int i = 0; i < AX_LOG; i++) {
            const bool on = i < n_ev && ms - EV[i].born < 60000;
            char t[12], e[64];
            snprintf(t, sizeof(t), "%d:%02d", EV[i].tenths / 600, (EV[i].tenths / 10) % 60);
            e[0] = '\0';
            if (on) {
                const uint32_t age = ms - EV[i].born;
                const int le = (int)strlen(EV[i].e), lv = (int)strlen(EV[i].v), tot = le + (lv ? lv + 1 : 0);
                const int k = i == 0 && age < (uint32_t)tot * 24 ? (int)(age / 24) : tot;
                if (k <= le)
                    snprintf(e, sizeof(e), "%.*s", k, EV[i].e);
                else
                    snprintf(e, sizeof(e), "%s #" DIM_HEX " %.*s#", EV[i].e, k - le - 1, EV[i].v);
                if (k < tot)
                    strncat(e, "#" DIM_HEX " _#", sizeof(e) - strlen(e) - 1);
                const float fade = clampf((age - 6000.0f) / 2000.0f);
                set_tc(u->loge[i], lv_color_mix(AX_DIM, AX_INK, (uint8_t)(255 * fade)));
            }
            set_txt(u->logt[i], on ? t : "");
            set_txt(u->loge[i], e);
        }
        {
            const uint32_t age = n_ev ? ms - EV[0].born : 99999;
            set_hidden(u->log_tab, age >= 3000);
            if (age < 3000)
                set_bg(u->log_tab, EV[0].c), set_bgo(u->log_tab, (lv_opa_t)(age < 2400 ? 255 : 255 * (3000 - age) / 600));
        }
        {   // 6.9: the radio link
            static char l1[24], l2[28], l3[28];
            const bool lf = fr0g_link_fresh(), rf = fr0g_radio_fresh();
            char ratio[8];
            if (rf && FL.tlm_denom > 1)
                snprintf(ratio, sizeof(ratio), "1:%d", FL.tlm_denom);
            else
                snprintf(ratio, sizeof(ratio), "%s", rf && FL.tlm_denom == 1 ? "TLM OFF" : "");
            if (lf || rf)
                snprintf(l1, sizeof(l1), "%s  %s", fr0g_rate_name(FL.rate), ratio);
            else
                snprintf(l1, sizeof(l1), "--");
            if ((lf || rf) && FL.up_mw > 0) {
                if (rf && FL.max_mw > 0)
                    snprintf(l2, sizeof(l2), "%d/%d mW", FL.up_mw, FL.max_mw);
                else
                    snprintf(l2, sizeof(l2), "%d mW", FL.up_mw);
            } else
                snprintf(l2, sizeof(l2), "--");
            if (lf && FL.dn_lq >= 0)
                snprintf(l3, sizeof(l3), "%s  TLM %d%%", FG.ch, FL.dn_lq);
            else
                snprintf(l3, sizeof(l3), "%s", FG.ch[0] ? FG.ch : "--");
            // 6.9j: row 0 "500Hz 1:64 | 25/100 mW", row 1 "TLM 98%  -61 dBm | DYN"
            static char t1[24], t2[16];
            if (lf && FL.dn_lq >= 0 && FL.dn_rssi)
                snprintf(t1, sizeof(t1), "TLM %d%%  %d dBm", FL.dn_lq, FL.dn_rssi);
            else if (lf && FL.dn_lq >= 0)
                snprintf(t1, sizeof(t1), "TLM %d%%", FL.dn_lq);
            else
                snprintf(t1, sizeof(t1), "TLM --");
            const int old = fr0g_quad_age();   // 10.6: 6-1's battery stood still for up to 16 s and looked as live as ever
            if (old >= 3000)
                snprintf(t1, sizeof(t1), "QUAD DATA %d s OLD", old / 1000 > 99 ? 99 : old / 1000);
            set_tc(u->lnk_l[1], old >= 3000 ? AX_RED : AX_DIM);
            snprintf(t2, sizeof(t2), "%s", old >= 3000 ? "" : rf ? (FL.dyn ? "DYN" : "FIXED") : "");
            set_txt(u->lnk_l[0], l1), set_txt(u->lnk_v[0], l2);
            set_txt(u->lnk_l[1], t1), set_txt(u->lnk_v[1], t2);
            (void)l3;
        }
        for (int i = 0; i < 4; i++) {
            set_txt(u->spec_l[i], racing ? race.l[i] : i < sn ? sl[i] : "");
            set_txt(u->spec_v[i], racing ? race.v[i] : i < sn ? sv[i] : "");
            set_tc(u->spec_v[i], racing ? lv_color_hex(race.c[i]) : AX_DIM);
        }
        if (!own_bars)
            gimbal_draw(&u->gm[0]), gimbal_draw(&u->gm[1]);
        if (false && an && redraw) {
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
        if (!own_bars) {
            char t[12];
            snprintf(t, sizeof(t), "%d", (int)lrintf((fr0g_gimbal_y(0) + 1) * 50));
            set_txt(u->gr_v[0][0], t), set_txt(u->gs_v[0][0], t);
            const float sv[3] = {fr0g_gimbal_x(0), fr0g_gimbal_x(1), fr0g_gimbal_y(1)};
            lv_obj_t *const so[3] = {u->gr_v[0][1], u->gr_v[1][0], u->gr_v[1][1]}, *const so2[3] = {u->gs_v[0][1], u->gs_v[1][0], u->gs_v[1][1]};
            for (int i = 0; i < 3; i++) {
                const int v = (int)lrintf(sv[i] * 100);
                if (v >= -1 && v <= 1)
                    snprintf(t, sizeof(t), "0");
                else
                    snprintf(t, sizeof(t), "%+d", v);
                set_txt(so[i], t), set_txt(so2[i], t);
            }
        }
        {
            float sig = pk_seg_t * 1000.0f + pk_seg_g * 100000.0f + thr_punch * 31;
            for (int j = 0; j < NT; j++)
                sig += led_t[j] * (j + 1) * 7 + led_hot[j] * (j + 1) * 3;
            for (int j = 0; j < NG; j++)
                sig += led_g[j] * (j + 1) * 13;
            if (fabsf(sig - u->g_sig) > 0.05f && !own_bars) {
                u->g_sig = sig;
                draw_gauge(u, f);
            }
        }
        if (redraw && hist_due && !own_bars) {
            f3_clear(&u->hg, AX_BG);
            // 4.7: centred on 1 G and scaled to what the flight is doing (hovering wiggles, punches fill it)
            static float g_span = 0.6f;
            float dev = 0.25f;
            for (int i = 0; i < HN; i++)
                dev = fmaxf(dev, fabsf(h_g[i] - 1));
            dev *= 1.15f;
            g_span += (dev - g_span) * (dev > g_span ? 0.5f : 0.08f);   // grows at once, relaxes slowly
            spark_mid(&u->hg, h_g, HN, 1, 1 - g_span, 1 + g_span, AX_PUR, s);
            for (int i = 0; i < HN; i++)   // what happened when: each trick / toggle is a pin on the trace
                if (h_ev[i]) {
                    const float x = 0.5f + i * (u->hg.w - 1 - 2.6f * s) / (float)(HN - 1);
                    const int k = h_ev[i] - 1;
                    const lv_color_t ec = k == F3_POP_PB ? AX_PUR : k == F3_POP_ON ? AX_GRN : k == F3_POP_OFF ? AX_INK : AX_RED;
                    for (int y = (int)(4 * s); y < u->hg.h; y += (int)(3 * s))
                        aa_px(&u->hg, (int)x, y, AX_INK, 0.35f);
                    aa_disc(&u->hg, x, 2.2f * s, 1.7f * s, ec, 1);
                }
            lv_obj_invalidate(u->chg);
            f3_clear(&u->hcell, AX_BG);
            dashed(&u->hcell, (int)((u->hcell.h - 1.5f) - (3.50f - 3.4f) / 0.85f * (u->hcell.h - 3.5f)), lv_color_mix(AX_YEL, AX_BG, 150));
            spark(&u->hcell, h_cell, HN, 3.4f, 4.25f, lbat ? AX_RED : AX_GRN, true, s);
            lv_obj_invalidate(u->ccell);
            float dmax = 3;
            for (int i = 0; i < 24; i++)
                if (h_da[i] > dmax)
                    dmax = h_da[i];
            const lv_color_t dc[1] = {AX_CYA};
            bars(&u->hdraw, h_da, 24, dmax * 1.1f, NULL, dc);
            lv_obj_invalidate(u->cdraw);
            float hd[26];
            for (int i = 0; i < 26; i++)
                hd[i] = h_hd[i] < 0 ? 0 : h_hd[i];
            static const float hl[2] = {4.5f, 6.5f};
            const lv_color_t hc[3] = {AX_RED, AX_YEL, AX_GRN};
            bars(&u->hhd, hd, 26, 8, hl, hc);
            lv_obj_invalidate(u->chd);
            {   // 6.9j: LQ as columns, like the video graph (was a line)
                float lq[26];
                for (int i = 0; i < 26; i++)
                    lq[i] = h_lq[HN - 26 + i] < 0 ? 0 : h_lq[HN - 26 + i];
                static const float ll[2] = {50, 70};
                const lv_color_t lc3[3] = {AX_RED, AX_YEL, AX_CYA};
                bars(&u->hrc, lq, 26, 100, ll, lc3);
            }
            lv_obj_invalidate(u->crc);
        }

        // ---- over the video
        ot_set(&u->pop, pop);
        ot_set(&u->pop_s, F3.pop3);
        ot_col(&u->pop, AX_INK);
        ot_col(&u->pop_s, AX_INK);
        bar_col(u->pop_bar, pc);
        ot_opa(&u->pop, popa), ot_opa(&u->pop_s, popa);
        const bool rs_on = !racing && rec_ms && ms - rec_ms < 4200 && !quiet && !bt_on;
        const bool ph = racing || quiet || bt_on || (popa == 0 && pop_w <= 0);
        ot_hide(&u->pop, ph || rs_on || popa == 0), ot_hide(&u->pop_s, ph || rs_on || popa == 0);
        if (u->pop_seen != (uint8_t)F3.pop_seq) {   // same trick twice still arrives again; the words follow the stripe
            u->pop_seen = (uint8_t)F3.pop_seq;
            ot_delay(&u->pop, 60), ot_delay(&u->pop_s, 220);
        }
        ot_hide(&u->rec, true), ot_hide(&u->rec_s, true);
        set_hidden(u->rec_bar, !rs_on);
        {   // STILL I RISE: the stripe sweeps in, letters rise up out of it with a soft spring, hold, then float
            // on upward and fade, left to right, as the stripe pulls away
            const float a = rs_on ? (float)(ms - rec_ms) : -1;
            for (int i = 0; i < u->rise_n; i++) {
                const float ti = a - (120 + i * 55), to = a - (3100 + i * 40);
                float dy = 0, al = 0;
                if (rs_on && ti > 0) {
                    dy = 26 * s * expf(-ti / 130) * cosf(6.2831853f * ti / 520);
                    al = clampf(ti / 140);
                }
                if (rs_on && to > 0) {
                    const float p = clampf(to / 650);
                    dy = -26 * s * p * (2 - p), al = 1 - p * p;
                }
                const lv_opa_t o = (lv_opa_t)(255 * al);
                set_hidden(u->rise[i], o == 0);
                if (o) {
                    if (lv_obj_get_style_text_opa(u->rise[i], 0) != o)
                        lv_obj_set_style_text_opa(u->rise[i], o, 0);
                    set_y(u->rise[i], u->rise_y + (int)lrintf(dy));
                }
            }
            if (rs_on)
                set_w(u->rec_bar, 1 + (int)lrintf((60 * s) * (a < 200 ? ease_out(a / 200.0f) : a < 3300 ? 1 : 1 - ease_io((a - 3300) / 400.0f))));
        }
        set_hidden(u->pop_bar, ph || rs_on || pop_w <= 0.01f);
        set_w(u->pop_bar, 1 + (int)lrintf(31 * s * pop_w));
        subcard_tick(&u->card, racing || quiet || bt_on || fight ? -1 : card_t);
        {   // BAT LOW: stays while the battery is low. Arrives cool (stripe grows, words decode, the timer's
            // digits roll in), then just sits there counting down; the stripe turns red when it's critical
            const bool on = false;   // 5.6: the cell readout replaces BAT LOW
            ot_hide(&u->bat_big, !on);
            set_hidden(u->bat_bar, !on);
            const bool tm_on = false;
            set_hidden(u->bat_t.box, !tm_on || bat_a < 560);
            set_hidden(u->bat_pill, !tm_on);
            if (on) {
                if (u->bat_seen != bat_on_ms) {
                    u->bat_seen = bat_on_ms;
                    ot_delay(&u->bat_big, 120);
                    odo_set(&u->bat_t, "0:00", ms);   // the real time rolls in from zero
                }
                ot_set(&u->bat_big, "BAT LOW");
                set_bg(u->bat_bar, bcol);
                lv_obj_set_height(u->bat_bar, 1 + (int)lrintf((u->bat_h - 1) * (bat_a < 220 ? ease_out(bat_a / 220.0f) : 1)));
                if (bat_tm[0] && bat_a >= 560)
                    odo_set(&u->bat_t, bat_tm, ms);
                else
                    odo_tick(&u->bat_t, ms);
                if (tm_on) {   // the pill wipes open, the digits roll in on it, a light glints across once
                    const int full = u->bat_t.tw + u->bat_t.ovh + (int)(14 * s);
                    const float pw = ease_out((bat_a - 450) / 200.0f);
                    set_w(u->bat_pill, 1 + (int)lrintf((full - 1) * pw));
                    set_bg(u->bat_pill, bcol);
                    const int32_t gl = (int32_t)bat_a - 900;
                    set_hidden(u->bat_shine, gl < 0 || gl > 450);
                    if (gl >= 0 && gl <= 450)
                        lv_obj_set_x(u->bat_shine, -(int)(20 * s) + (int)lrintf((full + 40 * s) * ease_io(gl / 450.0f)));
                }
            }
        }
        alert_tick(&u->al, ms, quiet || bt_on || crash, AX_RED, AX_YEL, AX_INK);
        ot_hide(&u->rc_h, true), ot_hide(&u->rc_t, true), ot_hide(&u->rc_c, true);   // 5.3: the glass report
        set_hidden(u->rc_bar, true);
        if (rc) {
            ot_set(&u->rc_t, rct);
            ot_set(&u->rc_c, F3.rc_combo);
        }
        const bool rc_start = rc && !u->rc_was;
        u->rc_was = rc;
        for (int i = 0; i < 6; i++) {
            const int j = i + 1;
            const bool on = false && j < F3.rc_n;
            ot_hide(&u->rc_l[i], !on), ot_hide(&u->rc_v[i], !on);
            if (on) {
                ot_set(&u->rc_l[i], F3.rc_l[j]);
                ot_set(&u->rc_v[i], F3.rc_v[j]);
                ot_col(&u->rc_v[i], AX_INK);
            }
        }
        const bool rp_vis = rc || (SL.r_off && ms - SL.r_off < 200);
        set_hidden(u->cfg, !rp_vis || fg_n < 2);
        {
            const bool an_v = fg_n >= 1 && fg_vq[0] < 0;   // analog: no video signal lane data
            for (int i = 0; i < u->fg_n; i++) {
                const int lane = i < 4 ? 0 : i < 10 ? 1 : 2;
                const bool vid = i == 4 || i == 5;
                set_hidden(u->fg_l[i], !rc || fg_n < 2 || ms - u->rc_ms0 < RP_GRAPH_T0 + lane * 250u || (vid && an_v));
            }
            const int sh = an_v ? u->fg_vw : 0;
            if (sh != u->fg_shift) {
                for (int i = 6; i < 10; i++)
                    lv_obj_set_x(u->fg_l[i], u->fg_x[i] - sh);
                u->fg_shift = sh;
            }
            if (rc) {
                char t[24];
                snprintf(t, sizeof(t), fg_pk > 1.2f ? "PEAK %.1fG" : "", fg_pk);
                set_txt(u->fg_l[12], t);
                snprintf(t, sizeof(t), "0:00 - %d:%02d", fg_t10 / 600, (fg_t10 / 10) % 60);
                set_txt(u->fg_l[13], t);
            }
        }
        if (rc_start)
            u->rc_ms0 = ms, u->fg_p = -1;
        if (rc && fg_n >= 2) {   // each lane draws in left to right, a beat after the one above
            float pp[3];
            for (int k = 0; k < 3; k++) {
                const float q = clampf((ms - u->rc_ms0 - RP_GRAPH_T0 - k * 250.0f) / 1100.0f);
                pp[k] = 1 - (1 - q) * (1 - q);
            }
            const float sig = pp[0] + pp[1] * 2 + pp[2] * 4;
            if (sig != u->fg_p)
                u->fg_p = sig, fg_draw(u, pp);
        }
        if (rc_start) {   // the report builds up line by line
            ot_delay(&u->rc_h, 0), ot_delay(&u->rc_t, 250);
            for (int i = 0; i < 6; i++)
                ot_delay(&u->rc_l[i], 700 + i * 160), ot_delay(&u->rc_v[i], 760 + i * 160);
            ot_delay(&u->rc_c, 1800);
        }
        // 5.3 slick layer
        frame_tick(u, ms, crash, !armed && !crash, armed);
        island_tick(u, ms, true);    // 5.5: back to the glyph pops, no pill
        capsule_tick(u, ms, true);
        bw_tick(u, ms, true, armed);   // 5.9: nothing on the picture; the state still runs for the heartbeat
        float hb_a = 0, hb_k = 0;
        {   // 5.9 heartbeat: lub-dub on the CELL row, quicker and harder as the cell drops; the number beats red
            float kin = 0;
            if (BW.vis && BW.on)
                kin = expo_out((ms - BW.on) / 260.0f);
            else if (BW.off && ms - BW.off < 260)
                kin = 1 - ease_in3((ms - BW.off) / 240.0f);
            const bool hb = kin > 0.01f && !bt_on && !quiet;
            set_hidden(u->hb_tab, !hb), set_hidden(u->hb_gl, !hb);
            if (hb) {
                const float L = clampf((3.70f - BW.vf) / 0.32f);
                const float per = 1900 - 1100 * L;
                const float ph = fmodf((float)ms, per) / per;
                const float b1 = expf(-(ph - 0.06f) * (ph - 0.06f) / 0.0011f), b2 = 0.75f * expf(-(ph - 0.22f) * (ph - 0.22f) / 0.0011f);
                const float a = clampf(b1 + b2);
                hb_a = a, hb_k = kin;
                const int h = (int)lrintf(u->hb_h * kin);
                set_xywh(u->hb_tab, (int)lrintf(3 * s), u->hb_y + (u->hb_h - h) / 2, (int)lrintf(4 * s), h);
                set_opa_bg(u->hb_tab, 0.45f + 0.55f * a);
                set_xywh(u->hb_gl, (int)lrintf(4 * s), u->hb_y + (u->hb_h - h) / 2, lv_obj_get_width(u->hb_gl), h);
                set_opa_img(u->hb_gl, (0.15f + 0.85f * a) * (0.6f + 0.4f * L) * kin);
                if (a > 0.3f)
                    odo_col(&u->cell, lv_color_mix(AX_RED, ccol, (uint8_t)(255 * clampf((a - 0.3f) / 0.4f))));
            }
        }
        static char spec1[40], model[24];   // 6.0/6.2: the specs both race bars show
        {   // 6.0: 4-2's livery
            {   // "MOBULA 6 / HDZ RACE" -> "MOBULA 6 HDZ": the bar is narrow
                const char *m = fr0g_model(cn, an), *sl2 = strstr(m, " /");
                snprintf(model, sizeof(model), "%.*s%s", sl2 ? (int)(sl2 - m) : (int)strlen(m), m, sl2 && !an ? " HDZ" : "");
            }
            {   // the FC and receiver for the specs line
                const char *fc = "", *rx = "";
                for (int i = 0; i < sn; i++)
                    if (!strcmp(sl[i], "FC"))
                        fc = sv[i];
                    else if (!strcmp(sl[i], "RX"))
                        rx = sv[i];
                snprintf(spec1, sizeof(spec1), "%s  %s", fc, rx);
            }
            liv_in_t li = {.on = liv_on, .armed = armed, .crash = crash, .air = air, .bt_on = bt_on, .rc = rc,
                           .thr = thr_s, .g = g_s, .tim = tim, .cell = cell, .mode = mode, .lq = D.lq, .vlq = an ? -1 : FG.vlq,
                           .temp = core_c, .beat = hb_a, .beat_k = hb_k, .hide_apex = own_bars, .tenths = tenths,
                           .gpk10 = F3.peak_g10, .da10 = (int)lrintf(da_s), .mah = D.mah, .dbm = D.rssi_dbm, .vtx8 = an ? 0 : FG.vtx_temp,
                           .ch = FG.ch, .gbat = FG.gbat, .clock = FG.clock, .model = wheel ? wheel : model, .spec1 = spec1,
                           .st = {fr0g_gimbal_x(0), fr0g_gimbal_y(0), fr0g_gimbal_x(1), fr0g_gimbal_y(1)}, .hg = h_g, .hc = h_cell};
            fr0g_packs(&li.radio, &li.gog);   // 6.4
            li.pbeat = pw_beat(ms);
            bool rpm = false;   // M1..M4 are Betaflight's motor numbers; no RPM telemetry: they follow the throttle
            for (int k = 0; k < 4; k++)
                rpm |= D.mot[k] > 0;
            for (int k = 0; k < 4; k++)
                li.mot[k] = rpm ? clampf(D.mot[k] / (rfull * 0.7f)) : armed ? clampf(thr_s / 100.0f) : 0, li.rpm[k] = D.mot[k];
            liv_tick(f, u, ms, &li);
            set_bg(u->gapf, liv_on ? LV_WHT : AX_BG);
            set_hidden(u->gapl, liv_on), set_hidden(u->edgel, liv_on);
        }
        {   // 6.7: LAND NOW - small, in place of the QUAD label, beating with the cell's heartbeat while critical
            const bool land = armed && (lbat == 2 || bat_lvl == 2);
            set_txt(u->quad_l, land ? "LAND NOW" : "BATTERY");
            // 6.7c: never dims - vivid red, flaring toward hot white on each beat
            set_tc(u->quad_l, land ? lv_color_mix(lv_color_hex(0xFFE0E0), lv_color_hex(0xFF1A2E), (lv_opa_t)(255 * fminf(1, hb_a * hb_k))) : AX_DIM);
            // 6.9l: the centre dot - Orbit (fr0g_reticle.c). Raw per-cell volts (the module qualifies them itself),
            // age from the last FC battery value. No verified pack capacity or sag model yet, so both are -1 (unknown):
            // the dot drains in voltage quarters. Never the only battery warning - LAND NOW and the alarms stay as they are.
            const ret_power_t rp = {.base = {.show = !fr0g_ar_tally() && !fr0g_race_board() && (fr0g_menu_v(MN_CROSS) || fr0g_ar_aiming()) && (armed || fr0g_tlm_frames > 0 || D.name[0]), .armed = armed,
                                             .cell = D.cv >= 250 ? D.cv / 100.0f : 0},
                                    .remaining_pct = -1, .sag_mv = -1, .age_ms = fr0g_batt_age_ms(),
                                    .thr = armed ? (int)lrintf(clampf(thr_in / 100.0f) * 100) : -1};
            ret_tick_power(u->xhair, ms, &rp);
            static float down;   // 0 the middle of the picture, 1 where the shots go: there in a tenth of a second or two
            static uint32_t was;
            const float to = fr0g_ar_aiming() ? 1 : 0, step = (float)(ms - was < 100 ? ms - was : 100) / 140;
            was = ms;
            down = to > down ? fminf(to, down + step) : fmaxf(to, down - step);
            const lv_coord_t y = (lv_coord_t)(u->SH / 2 + (AR_AIM_Y(u->SH) - u->SH / 2) * down) - lv_obj_get_height(u->xhair) / 2;
            if (y != lv_obj_get_y(u->xhair))
                lv_obj_set_y(u->xhair, y);
        }
        {   // 6.7: the pilot
            const pilot_in_t pi = {.thr = (int)lrintf(clampf(thr_s / 100.0f) * 100), .g10 = D.g10, .armed = armed, .crash = crash,
                                   .link_lost = fr0g_tlm_frames > 0 && D.lq <= 0, .hot = core_c >= CPU_HOT_C,
                                   .bat_lvl = bat_lvl > lbat ? bat_lvl : lbat, .recovered = rec_ms, .pop_seq = F3.pop_seq, .pop_kind = F3.pop_kind};
            pilot_headless(f, arc_on);
            pilot_tick(f, ms, &pi);
        }
        {   // 7.0: the cabinet draws its own panels; Apex keeps the overlays, crosshair, boot and report
            cab_show(f, arc_on);
            if (arc_on) {
                cab_in_t ci = {.thr = (int)lrintf(clampf(thr_s / 100.0f) * 100), .thr_pk = (int)lrintf(spr_thr_pk * 100), .punch = thr_punch > 0.5f,
                               .g10 = D.g10, .gpk10 = F3.peak_g10, .cv = fr0g_batt_cv() > 0 ? fr0g_batt_cv() : D.cv / 100.0f, .mah = D.mah,
                               .bat_lvl = bat_lvl > lbat ? bat_lvl : lbat, .beat = hb_a * hb_k, .lq = D.lq, .core = core_c, .tenths = tenths,
                               .rec = FG.rec, .armed = armed, .crash = crash, .angle = (D.flags & 8) != 0, .horizon = (D.flags & 16) != 0, .air = air,
                               .link_lost = fr0g_tlm_frames > 0 && D.lq <= 0, .hot = core_c >= CPU_HOT_C, .recovered = rec_ms,
                               .pop_seq = F3.pop_seq, .pop_kind = F3.pop_kind, .rpm_full = (int)(rfull * 0.7f), .name = cn, .wheel = wheel,
                               .st = {fr0g_gimbal_x(0), fr0g_gimbal_y(0), fr0g_gimbal_x(1), fr0g_gimbal_y(1)}};
                for (int k = 0; k < 4; k++)
                    ci.rpm[k] = D.mot[k];
                fr0g_packs(&ci.radio, &ci.gog);
                const bool lf = fr0g_link_fresh(), rf = fr0g_radio_fresh();
                snprintf(ci.lnk[0][0], sizeof(ci.lnk[0][0]), "%s", lf || rf ? fr0g_rate_name(FL.rate) : "NO LINK INFO");
                if (rf && FL.tlm_denom > 0)
                    snprintf(ci.lnk[0][1], sizeof(ci.lnk[0][1]), FL.tlm_denom > 1 ? "1:%d" : "TLM OFF", FL.tlm_denom);
                if ((lf || rf) && FL.up_mw > 0) {
                    if (rf && FL.max_mw > 0)
                        snprintf(ci.lnk[1][0], sizeof(ci.lnk[1][0]), "%d/%dMW", FL.up_mw, FL.max_mw);
                    else
                        snprintf(ci.lnk[1][0], sizeof(ci.lnk[1][0]), "%dMW", FL.up_mw);
                }
                snprintf(ci.lnk[1][1], sizeof(ci.lnk[1][1]), "%s", rf ? (FL.dyn ? "DYN" : "FIXED") : "");
                if (lf && FL.dn_lq >= 0)
                    snprintf(ci.lnk[2][0], sizeof(ci.lnk[2][0]), "TLM %d%%", FL.dn_lq);
                if (lf && FL.dn_rssi)
                    snprintf(ci.lnk[2][1], sizeof(ci.lnk[2][1]), "%dDBM", FL.dn_rssi);
                ci.old = fr0g_quad_age() >= 3000;
                if (ci.old)
                    snprintf(ci.lnk[2][0], sizeof(ci.lnk[2][0]), "%s", "QUAD DATA"), snprintf(ci.lnk[2][1], sizeof(ci.lnk[2][1]), "%dS OLD", fr0g_quad_age() > 99000 ? 99 : fr0g_quad_age() / 1000);
                if (!an && FG.vtx_temp > 0)
                    snprintf(ci.vtx, sizeof(ci.vtx), "%.4s VTX %d~C", FG.ch, FG.vtx_temp);
                else
                    snprintf(ci.vtx, sizeof(ci.vtx), "%.6s", FG.ch);
                for (char *q = ci.lnk[0][0]; *q; q++)
                    *q = (char)(*q >= 'a' && *q <= 'z' ? *q - 32 : *q);   // the pixel font has capitals only
                cab_tick(f, ms, &ci);
            }
        }
        report_tick(u, ms, rc, cn, lv_obj_get_style_text_font(u->rp_time, 0), lv_obj_get_style_text_font(u->rp_sv[0], 0));
    }
}
