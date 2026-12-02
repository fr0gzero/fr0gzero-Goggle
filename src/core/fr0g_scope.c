/*
 * fr0gOS 3.0 "Scope" theme (Mark 4-1, analog, ELRS telemetry).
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
    lv_obj_t *root, *name, *run, *run_t, *volt, *vbar_f, *pace, *row_v[5], *pop[3], *score, *log[4], *logv[4];
    lv_obj_t *gch, *gbar[5], *grec, *gbat, *gclk, *leg[2];
    lv_obj_t *tim, *mode, *air, *thr, *mot[4], *motl, *tricks;
    lv_obj_t *tr, *att, *xy[2];
    f3cv_t ctr, catt, cxy[2];
    lv_obj_t *card, *boot, *b_t, *b_c, *b_l[4], *b_v[4], *b_m;
    lv_obj_t *rc, *rc_l[8], *rc_v[8], *rc_c;
} sc_t;
static sc_t P[2];
static bool p_made[2];
static lv_color_t b_tr[2][204 * 240], b_att[2][204 * 165], b_xy[2][2][174 * 174];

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
                    *fm = fhd ? &fr0g_dvb_27 : &fr0g_dvb_18, *fb = fhd ? &fr0g_dvb_48 : &fr0g_dvb_32;
    const int x0 = S(10), iw = u->BAR - S(14) - x0, xR = u->SW - u->BAR;
    u->IW = iw;
    u->root = box(parent);
    lv_obj_set_size(u->root, u->SW, u->SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, u->BAR, u->SH, SC_BG), *Rb = fill(R, xR, 0, u->BAR, u->SH, SC_BG);
    lv_obj_t *Lc = box(L), *Rc = box(Rb);
    lv_obj_set_pos(Lc, x0, 0), lv_obj_set_size(Lc, iw, u->SH);
    lv_obj_set_pos(Rc, x0, 0), lv_obj_set_size(Rc, iw, u->SH);

    // ---- left: name + RUN/STOP, battery, measurements, trigger (tricks), score, log, goggle, X-Y stick
    u->name = txt(Lc, fm, SC_INK, 0, S(8), "");
    u->run = fill(Lc, iw - S(46), S(10), S(46), S(20), SC_RED);
    u->run_t = txt(u->run, fs, SC_BG, 0, 0, "STOP");
    lv_obj_center(u->run_t);
    txt(Lc, fl, SC_DIM, 0, S(40), "BATT  V/CELL");
    u->volt = txt(Lc, fb, SC_INK, 0, S(52), "");
    lv_obj_t *vb = fill(Lc, 0, S(94), iw, S(8), SC_GRID);
    u->vbar_f = fill(vb, 0, 0, 0, S(8), SC_INK);
    u->pace = txt(Lc, fs, SC_CH1, 0, S(108), "");
    static const char *ROWL[5] = {"AMPS", "USED", "LINK", "RSSI", "ALT"};
    for (int i = 0; i < 5; i++) {
        txt(Lc, fl, SC_DIM, 0, S(134 + i * 18), ROWL[i]);
        u->row_v[i] = rtxt(Lc, fs, SC_INK, S(132 + i * 18));
    }
    fill(Lc, 0, S(228), iw, 1, SC_GRID2);
    txt(Lc, fl, SC_DIM, 0, S(234), "TRIGGER");
    u->pop[0] = txt(Lc, fb, SC_CH2, 0, S(248), "");
    u->pop[1] = txt(Lc, fb, SC_CH2, 0, S(286), "");
    u->pop[2] = txt(Lc, fm, SC_INK, 0, S(326), "");
    txt(Lc, fl, SC_DIM, 0, S(358), "PEAK G");
    u->score = rtxt(Lc, fm, SC_CH1, S(354));
    fill(Lc, 0, S(380), iw, 1, SC_GRID2);
    txt(Lc, fl, SC_DIM, 0, S(386), "LOG");
    for (int i = 0; i < 4; i++) {
        u->log[i] = txt(Lc, fs, SC_INK, 0, S(402 + i * 17), "");
        u->logv[i] = rtxt(Lc, fs, SC_DIM, S(402 + i * 17));
    }
    u->gch = txt(Lc, fs, SC_DIM, 0, S(484), "");
    for (int i = 0; i < 5; i++) {
        const int h = S(3 + i * 3);
        u->gbar[i] = fill(Lc, S(30 + i * 7), S(498) - h, S(5), h, SC_GRID);
    }
    u->grec = rtxt(Lc, fs, SC_RED, S(484));
    u->gbat = txt(Lc, fs, SC_DIM, 0, S(504), "");
    u->gclk = rtxt(Lc, fs, SC_DIM, S(504));
    u->leg[0] = txt(Lc, fs, SC_CH1, 0, S(534), "");
    const int sk = S(116), sx = (iw - sk) / 2, sy = S(558);
    u->xy[0] = canvas(Lc, &u->cxy[0], b_xy[fhd][0], sx, sy, sk, sk);

    // ---- right: time, 4-channel trace, attitude, mode, throttle, motors, tricks, X-Y stick
    txt(Rc, fl, SC_DIM, 0, S(8), "TIME");
    u->tim = txt(Rc, fb, SC_INK, 0, S(20), "");
    u->tr = canvas(Rc, &u->ctr, b_tr[fhd], 0, S(68), iw, S(160));
    static const char *CHL[4] = {"1 THR", "2 ROLL", "3 PITCH", "4 YAW"};
    const lv_color_t CHC[4] = {SC_CH1, SC_CH2, SC_CH3, SC_CH4};
    for (int k = 0; k < 4; k++)
        txt(Rc, fl, CHC[k], S(2), S(69 + k * 40), CHL[k]);
    txt(Rc, fl, SC_DIM, 0, S(232), "5 s / screen");
    u->att = canvas(Rc, &u->catt, b_att[fhd], 0, S(252), iw, S(110));
    u->mode = txt(Rc, fm, SC_INK, 0, S(370), "");
    u->air = rtxt(Rc, fm, SC_CH1, S(370));
    u->thr = txt(Rc, fs, SC_CH1, 0, S(396), "");
    u->motl = txt(Rc, fl, SC_DIM, 0, S(416), "");
    for (int k = 0; k < 4; k++) {
        fill(Rc, 0, S(432 + k * 8), iw, S(4), SC_GRID);
        u->mot[k] = fill(Rc, 0, S(432 + k * 8), 0, S(4), SC_CH4);
    }
    u->tricks = txt(Rc, fs, SC_DIM, 0, S(470), "");
    u->leg[1] = txt(Rc, fs, SC_CH2, 0, S(534), "");
    u->xy[1] = canvas(Rc, &u->cxy[1], b_xy[fhd][1], sx, sy, sk, sk);

    // ---- over the picture: recap ("measurements"), card, boot
    const int rw = S(400), rh = S(290);
    u->rc = fill(R, (u->SW - rw) / 2, (u->SH - rh) / 2, rw, rh, SC_BG);
    lv_obj_set_style_border_color(u->rc, SC_CH2, 0);
    lv_obj_set_style_border_width(u->rc, S(2), 0);
    txt(u->rc, fm, SC_CH2, S(18), S(14), "FLIGHT RECAP");
    txt(u->rc, fl, SC_DIM, S(18), S(40), "MEASUREMENTS");
    for (int i = 0; i < 7; i++) {
        u->rc_l[i] = txt(u->rc, fs, SC_DIM, S(18), S(66 + i * 26), "");
        u->rc_v[i] = txt(u->rc, fm, SC_INK, S(200), S(62 + i * 26), "");
    }
    u->rc_c = txt(u->rc, fs, SC_CH1, S(18), S(256), "");
    lv_obj_add_flag(u->rc, LV_OBJ_FLAG_HIDDEN);
    const int cw = S(330);
    u->card = fill(R, (u->SW - cw) / 2, u->SH - S(100), cw, S(78), SC_BG);
    lv_obj_set_style_border_color(u->card, SC_CH1, 0);
    lv_obj_set_style_border_width(u->card, S(2), 0);
    txt(u->card, fm, SC_INK, S(14), S(8), "Like & subscribe");
    txt(u->card, fs, SC_CH1, S(14), S(36), "youtube.com/@fr0gzerofpv");
    txt(u->card, fs, SC_DIM, S(14), S(54), "github.com/fr0gzero");
    lv_obj_add_flag(u->card, LV_OBJ_FLAG_HIDDEN);
    const int bw = S(420), bh = S(236);
    u->boot = fill(R, (u->SW - bw) / 2, (u->SH - bh) / 2, bw, bh, SC_BG);
    lv_obj_set_style_border_color(u->boot, SC_CH2, 0);
    lv_obj_set_style_border_width(u->boot, S(2), 0);
    u->b_t = txt(u->boot, fm, SC_INK, S(18), S(14), "");
    u->b_c = txt(u->boot, fs, SC_CH2, S(18), S(44), "");
    for (int i = 0; i < 4; i++) {
        u->b_l[i] = txt(u->boot, fs, SC_DIM, S(18), S(80 + i * 24), "");
        u->b_v[i] = txt(u->boot, fs, SC_INK, S(250), S(80 + i * 24), "");
    }
    u->b_m = txt(u->boot, fl, SC_DIM, S(18), S(200), "Fly it. Break it. Fix it. Send it again.");
    lv_obj_add_flag(u->boot, LV_OBJ_FLAG_HIDDEN);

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
static void draw_att(sc_t *u, float roll, float pitch, float wake, const float *gr, const float *gp, int gn) {
    f3cv_t *c = &u->catt;
    graticule(c, 8, 6);
    const float s = u->s, cx = c->w / 2.0f, cy = c->h / 2.0f, R = c->w * 0.47f;
    for (int i = 0; i <= gn; i++) {
        float r = i < gn ? gr[i] : roll, p = i < gn ? gp[i] : pitch;
        float pp = fmodf(p + 540.0f, 360.0f) - 180.0f;
        if (pp > 90) pp = 180 - pp, r += 180;
        else if (pp < -90) pp = -180 - pp, r += 180;
        const float a = -r * 0.0174533f, off = pp / 90.0f * c->h * 0.45f;
        const float x0 = cx - cosf(a) * R + sinf(a) * off, y0 = cy - sinf(a) * R + cosf(a) * off;
        const float x1 = cx + cosf(a) * R + sinf(a) * off, y1 = cy + sinf(a) * R + cosf(a) * off;
        if (i < gn)   // persistence
            f3_line(c, x0, y0, x1, y1, 0.9f * s, lv_color_mix(SC_CH4, SC_BG, (uint8_t)(110 * wake * (i + 1) / gn)));
        else {
            f3_line(c, x0, y0, x1, y1, (2.2f + 1.6f * wake) * s, lv_color_mix(SC_CH4, SC_BG, (uint8_t)(70 + 80 * wake)));   // glow
            f3_line(c, x0, y0, x1, y1, 1.0f * s, lv_color_mix(lv_color_hex(0xEFFFEA), SC_CH4, (uint8_t)(255 * wake)));
        }
    }
    f3_line(c, cx - 12 * s, cy, cx - 4 * s, cy, 0.8f * s, SC_INK);
    f3_line(c, cx + 4 * s, cy, cx + 12 * s, cy, 0.8f * s, SC_INK);
    f3_dot(c, cx, cy, 1.6f * s, SC_INK);
    lv_obj_invalidate(u->att);
}
static void draw_xy(sc_t *u, int k) {
    f3cv_t *c = &u->cxy[k];
    graticule(c, 6, 6);
    const lv_color_t col = k ? SC_CH2 : SC_CH1;
    if (F3.sticks) {
        f3_xy(c, k, lv_color_mix(col, SC_BG, 90), SC_BG, 6.0f * u->s, 45);   // glow
        f3_xy(c, k, col, SC_BG, 3.2f * u->s, 45);
    }
    lv_obj_invalidate(u->xy[k]);
}

void fr0g_scope_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (p_made[f])
            set_hidden(P[f].root, !show);
    if (!show)
        return;
    const bool armed = D.flags & 1, air = D.flags & 32, flash = (ms / 250) % 2, fr = D.has_fr0g;
    static float thr_s = 0, roll_s = 0, pitch_s = 0, mfull = 20000;
    thr_s += (D.thr - thr_s) * 0.3f;
    roll_s += (D.roll / 10.0f - roll_s) * 0.5f;
    pitch_s += (D.pitch / 10.0f - pitch_s) * 0.5f;
    for (int i = 0; i < 4; i++)
        if (D.mot[i] > mfull)
            mfull = D.mot[i];
    const float wake = clampf((F3.rot - 120) / 400);
    static float gr[8], gp[8];
    static int gn = 0;
    static uint32_t draw_ms = 0;
    const bool redraw = ms - draw_ms >= 33;
    if (redraw) {
        draw_ms = ms;
        if (wake > 0.05f) {
            memmove(gr, gr + 1, sizeof(float) * 7), memmove(gp, gp + 1, sizeof(float) * 7);
            gr[7] = roll_s, gp[7] = pitch_s;
            if (gn < 8)
                gn++;
        } else
            gn = 0;
    }
    static int seen_seq = -1;
    const uint32_t pa = ms - F3.pop_ms;
    const bool pop_new = F3.pop_seq != seen_seq;
    seen_seq = F3.pop_seq;
    const lv_color_t pcol = F3.pop_kind == F3_POP_PB ? (flash ? SC_INK : SC_CH1)
                                                                                         : (pa < 180 ? SC_INK : SC_CH2);
    const lv_opa_t popa = F3.pop_seq == 0 ? 0 : pa < 2500 ? 255 : pa < 3000 ? (lv_opa_t)(255 * (3000 - pa) / 500) : 0;

    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;
    char nm[16], volt[12], rows[5][20], pace[20], score[16], tim[12], mode[12], thr[16], ml[20], tricks[20];
    snprintf(nm, sizeof(nm), "MK%s", cn[0] ? cn : "?");
    snprintf(volt, sizeof(volt), "%d.%02d", D.cv / 100, D.cv % 100);
    snprintf(rows[0], 20, "%d.%d A", D.da / 10, D.da % 10);
    snprintf(rows[1], 20, "%d mAh", D.mah);
    snprintf(rows[2], 20, "%d %%", D.lq);
    if (D.rssi_dbm)
        snprintf(rows[3], 20, "%d dBm", D.rssi_dbm);
    else
        snprintf(rows[3], 20, "--");
    if (D.alt_dm > -999999)
        snprintf(rows[4], 20, "%d m", D.alt_dm / 10);
    else
        snprintf(rows[4], 20, "--");
    if (F3.pace_s >= 0)
        snprintf(pace, sizeof(pace), "~%d:%02d left", F3.pace_s / 60, F3.pace_s % 60);
    else
        pace[0] = '\0';
    snprintf(score, sizeof(score), "%d.%d", F3.peak_g10 / 10, F3.peak_g10 % 10);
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
    snprintf(ml, sizeof(ml), "MOT %d.%dk rpm", mavg / 1000, (mavg % 1000) / 100);
    snprintf(tricks, sizeof(tricks), "TRICKS %d", F3.tricks);
    const lv_color_t vcol = fr0g_batt_col(SC_INK, ms);
    static const int MORD[4] = {3, 1, 2, 0};
    const bool cshow = card_t >= 0 && card_t < 8000 && !F3.recap;
    const int sig = FG.arssi < 0 ? -1 : (FG.arssi + 10) / 20;

    for (int f = 0; f < 2; f++) {
        if (!p_made[f])
            continue;
        sc_t *u = &P[f];
        set_txt(u->name, nm);
        set_bg(u->run, armed ? SC_CH4 : SC_RED);
        set_txt(u->run_t, armed ? "RUN" : "STOP");
        lv_obj_center(u->run_t);
        set_txt(u->volt, volt);
        set_tc(u->volt, vcol);
        set_w(u->vbar_f, (int)(u->IW * clampf((D.cv - 320) / 100.0f)));
        set_bg(u->vbar_f, vcol);
        set_txt(u->pace, pace);
        for (int i = 0; i < 5; i++)
            set_txt(u->row_v[i], rows[i]);
        set_tc(u->row_v[2], D.lq < 70 ? SC_YEL : SC_INK);
        if (pop_new) {
            char a[16], b[16];
            snprintf(a, sizeof(a), "%s", F3.pop1), snprintf(b, sizeof(b), "%s", F3.pop2);
            set_txt(u->pop[0], a), set_txt(u->pop[1], b), set_txt(u->pop[2], F3.pop3);
        }
        for (int i = 0; i < 3; i++) {
            set_tc(u->pop[i], i == 2 ? SC_CH1 : pcol);
            set_opa(u->pop[i], popa);
        }
        set_txt(u->score, score);
        for (int i = 0; i < 4; i++) {
            const bool on = i < n_ev && ms - EV[i].born < 30000;
            set_txt(u->log[i], on ? EV[i].e : "");
            set_txt(u->logv[i], on ? EV[i].v : "");
            set_tc(u->log[i], i == 0 ? SC_INK : SC_DIM);
        }
        set_txt(u->gch, FG.ch);
        for (int i = 0; i < 5; i++)
            set_bg(u->gbar[i], sig < 0 ? SC_GRID : i < sig ? (sig <= 1 ? SC_RED : SC_CH4) : SC_GRID);
        set_txt(u->grec, FG.nosd ? "NO SD" : FG.rec ? (flash ? "REC" : "") : "");
        set_tc(u->grec, FG.nosd ? SC_YEL : SC_RED);
        set_txt(u->gbat, FG.gbat);
        set_tc(u->gbat, FG.gbat_low && flash ? SC_RED : SC_DIM);
        set_txt(u->gclk, FG.clock);
        set_txt(u->leg[0], F3.legend ? (fr ? "X-Y: YAW / THR" : "") : "");
        set_txt(u->leg[1], F3.legend ? (fr ? "X-Y: ROLL / PITCH" : "") : "");

        set_txt(u->tim, tim);
        set_txt(u->mode, mode);
        set_txt(u->air, air ? "AIR" : "");
        set_txt(u->thr, thr);
        set_txt(u->motl, fr ? ml : "");
        for (int k = 0; k < 4; k++) {
            const int r = D.mot[MORD[k]];
            const bool lag = armed && mavg > 3000 && r < mavg * 85 / 100;
            set_hidden(u->mot[k], !fr);
            set_w(u->mot[k], (int)(u->IW * clampf(r / mfull)));
            set_bg(u->mot[k], lag ? SC_RED : SC_CH4);
        }
        set_txt(u->tricks, tricks);
        if (redraw) {
            draw_trace(u);
            draw_att(u, roll_s, pitch_s, wake, gr, gp, gn);
            draw_xy(u, 0), draw_xy(u, 1);
        }
        set_hidden(u->rc, !F3.recap);
        if (F3.recap) {
            for (int i = 0; i < 7; i++) {
                set_txt(u->rc_l[i], i < F3.rc_n ? F3.rc_l[i] : "");
                set_txt(u->rc_v[i], i < F3.rc_n ? F3.rc_v[i] : "");
                set_tc(u->rc_v[i], i < F3.rc_n && strstr(F3.rc_v[i], "PB") ? (flash ? SC_CH1 : SC_INK) : SC_INK);
            }
            set_txt(u->rc_c, F3.rc_combo);
        }
        set_hidden(u->card, !cshow);
        set_hidden(u->boot, !BOOT.show);
        if (BOOT.show) {
            set_txt(u->b_t, BOOT.title);
            set_txt(u->b_c, BOOT.visible >= 0 ? BOOT.craft : "");
            for (int i = 0; i < 4; i++) {
                const bool on = i < BOOT.n && BOOT.visible > i;
                set_txt(u->b_l[i], on ? BOOT.line[i] : "");
                set_txt(u->b_v[i], on ? BOOT.val[i] : "");
                set_tc(u->b_v[i], BOOT.ok[i] ? SC_INK : SC_YEL);
            }
            set_hidden(u->b_m, BOOT.visible <= BOOT.n);
        }
    }
}
