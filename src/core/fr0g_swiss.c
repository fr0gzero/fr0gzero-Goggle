/*
 * fr0gOS "Swiss Mono" HUD theme (Mark 4-2).
 * Black side bars, white Inter Display numerals, one blue accent. Battery volts change colour as the pack drains
 * (shared ramp in fr0g_hud.c). Attitude is a gyro bar in a ring: it tilts with roll, slides with pitch and leaves a short
 * blue ghost sweep while it is moving fast (flips, rolls). Nothing moves when the quad doesn't.
 * Data, log and warning text come from fr0g_hud.c.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

#define W_WHITE lv_color_hex(0xFFFFFF)
#define W_BLUE lv_color_hex(0x2F80FF)
#define W_GREY lv_color_hex(0x8A8A8A)
#define W_DARK lv_color_hex(0x262626)
#define W_OFF lv_color_hex(0x1C1C1C)
#define W_RED lv_color_hex(0xFF2A2A)
#define W_YEL lv_color_hex(0xFFD21F)
#define W_BLK lv_color_hex(0x000000)

LV_FONT_DECLARE(fr0g_swh_56); LV_FONT_DECLARE(fr0g_swh_84);
LV_FONT_DECLARE(fr0g_swm_40); LV_FONT_DECLARE(fr0g_swm_60);
LV_FONT_DECLARE(fr0g_swb_13); LV_FONT_DECLARE(fr0g_swb_20);
LV_FONT_DECLARE(fr0g_swb_18); LV_FONT_DECLARE(fr0g_swb_27);
LV_FONT_DECLARE(fr0g_swb_26); LV_FONT_DECLARE(fr0g_swb_39);
LV_FONT_DECLARE(fr0g_swl_12); LV_FONT_DECLARE(fr0g_swl_18);

typedef struct {
    float s;
    int SW, SH, BAR, IW;
    lv_obj_t *root;
    lv_obj_t *name, *arm, *volt, *vbar, *mah, *amp, *lq, *log[4], *logv[4];
    lv_obj_t *tim, *thr, *mot[4], *mode, *air, *alt, *altl, *gch, *gbar[5], *grec, *gbat, *gclk;
    lv_obj_t *gyro;
    lv_color_t *gbuf;
    int gsz;
    lv_obj_t *cur[2];
    int stk_x, stk_y, stk_sz;
    lv_obj_t *wrn, *wrn_t, *wrn_h, *edge[2];
    lv_obj_t *card;
    lv_obj_t *boot, *b_title, *b_craft, *b_l[4], *b_v[4], *b_motto;
} sw_t;

static sw_t P[2];
static bool p_created[2];
static lv_color_t gyro_hd[136 * 136], gyro_fhd[204 * 204];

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
static lv_obj_t *text(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y, const char *s) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, s ? s : "");
    lv_obj_set_pos(l, x, y);
    return l;
}
// right-aligned to x (x measured from the parent's left edge)
static lv_obj_t *rtext(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int pw, int x, int y) {
    lv_obj_t *l = text(p, f, c, 0, 0, "");
    lv_obj_align(l, LV_ALIGN_TOP_RIGHT, x - pw, y);
    return l;
}
static lv_obj_t *ctext(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int pw, int y, const char *s) {
    lv_obj_t *l = text(p, f, c, 0, 0, s);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    (void)pw;
    return l;
}
static void set_txt(lv_obj_t *l, const char *s) {
    if (strcmp(lv_label_get_text(l), s) != 0)
        lv_label_set_text(l, s);
}
static void set_tc(lv_obj_t *o, lv_color_t c) {
    if (lv_obj_get_style_text_color(o, 0).full != c.full)
        lv_obj_set_style_text_color(o, c, 0);
}
static void set_bg(lv_obj_t *o, lv_color_t c) {
    if (lv_obj_get_style_bg_color(o, 0).full != c.full)
        lv_obj_set_style_bg_color(o, c, 0);
}
static void set_w(lv_obj_t *o, int w) {
    if (w < 0)
        w = 0;
    if (lv_obj_get_width(o) != w)
        lv_obj_set_width(o, w);
}
static void set_hidden(lv_obj_t *o, bool h) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        if (h)
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}

// ---- gyro: tiny software rasteriser into the canvas buffer
static void g_dot(sw_t *u, float x, float y, float r, lv_color_t c) {
    const int n = u->gsz, x0 = (int)floorf(x - r), x1 = (int)ceilf(x + r), y0 = (int)floorf(y - r), y1 = (int)ceilf(y + r);
    const float r2 = r * r;
    for (int yy = y0; yy <= y1; yy++) {
        if (yy < 0 || yy >= n)
            continue;
        for (int xx = x0; xx <= x1; xx++) {
            if (xx < 0 || xx >= n)
                continue;
            const float dx = xx + 0.5f - x, dy = yy + 0.5f - y;
            if (dx * dx + dy * dy <= r2)
                u->gbuf[yy * n + xx] = c;
        }
    }
}
static void g_line(sw_t *u, float x0, float y0, float x1, float y1, float w, lv_color_t c) {
    const float len = hypotf(x1 - x0, y1 - y0);
    const int steps = (int)(len / (w * 0.5f + 0.5f)) + 1;
    for (int i = 0; i <= steps; i++) {
        const float t = (float)i / steps;
        g_dot(u, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, w, c);
    }
}
// attitude -> bar: roll and pitch folded so a loop flips the bar instead of running off the ring. pitch nose-up positive.
static void norm_att(float roll, float pitch, float *r, float *p) {
    float pp = fmodf(pitch + 540.0f, 360.0f) - 180.0f, rr = roll;
    if (pp > 90) {
        pp = 180 - pp;
        rr += 180;
    } else if (pp < -90) {
        pp = -180 - pp;
        rr += 180;
    }
    *r = rr;
    *p = pp;
}
static void g_bar(sw_t *u, float roll, float pitch, float w, lv_color_t c, bool gap) {
    float r, p;
    norm_att(roll, pitch, &r, &p);
    const float n = u->gsz, R = n * 0.46f, cx = n / 2.0f, cy = n / 2.0f;
    const float a = r * 0.0174533f, dx = cosf(a), dy = -sinf(a);   // screen y is down: roll right tips the bar's right end up
    const float off = clampf(fabsf(p) / 90.0f) * (p < 0 ? -1 : 1) * R * 0.6f;
    const float mx = cx + sinf(a) * off, my = cy + cosf(a) * off;   // nose up: horizon slides down
    const float half = sqrtf(fmaxf(R * R - off * off, 0)) * 0.9f, g = gap ? R * 0.22f : 0;
    g_line(u, mx - dx * half, my - dy * half, mx - dx * g, my - dy * g, w, c);
    g_line(u, mx + dx * g, my + dy * g, mx + dx * half, my + dy * half, w, c);
}
#define NTR 10
static float tr_r[NTR], tr_p[NTR];
static uint32_t tr_ms[NTR];
static int tr_n;
static void gyro_draw(sw_t *u, float roll, float pitch, uint32_t ms) {
    const int n = u->gsz;
    for (int i = 0; i < n * n; i++)
        u->gbuf[i] = W_BLK;
    const float R = n * 0.46f, c = n / 2.0f;
    for (int k = 0; k < 720; k++) {   // ring
        const float a = k * 0.0087266f;
        const int x = (int)(c + cosf(a) * R), y = (int)(c + sinf(a) * R);
        if (x >= 0 && x < n && y >= 0 && y < n)
            u->gbuf[y * n + x] = W_DARK;
    }
    for (int k = 0; k < 4; k++) {   // level marks at 9 and 3 o'clock, 45 deg ticks
        const float a = k * 1.5708f;
        g_line(u, c + cosf(a) * (R - 5 * u->s), c + sinf(a) * (R - 5 * u->s), c + cosf(a) * R, c + sinf(a) * R, 1.0f * u->s, W_GREY);
    }
    const float w = 3.2f * u->s;
    for (int i = 0; i < tr_n; i++) {   // ghost sweep: older = fainter
        const uint32_t age = ms - tr_ms[i];
        if (age > 350)
            continue;
        const uint8_t mix = (uint8_t)(110 * (1.0f - age / 350.0f));
        g_bar(u, tr_r[i], tr_p[i], w, lv_color_mix(W_BLUE, W_BLK, mix), false);
    }
    g_bar(u, roll, pitch, w, W_WHITE, true);
    g_dot(u, c, c, 3.0f * u->s, W_BLUE);   // the quad
    lv_obj_invalidate(u->gyro);
}

void fr0g_swiss_create(uint8_t fhd, lv_obj_t *parent) {
    sw_t *u = &P[fhd];
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
    u->s = s;
    u->SW = fhd ? 1920 : 1280;
    u->SH = fhd ? 1080 : 720;
    u->BAR = S(160);
    const int SW = u->SW, SH = u->SH, BAR = u->BAR, xR = SW - BAR;
    const lv_font_t *fh = fhd ? &fr0g_swh_84 : &fr0g_swh_56, *fm = fhd ? &fr0g_swm_60 : &fr0g_swm_40,
                    *fs = fhd ? &fr0g_swb_20 : &fr0g_swb_13, *fn = fhd ? &fr0g_swb_27 : &fr0g_swb_18,
                    *fw = fhd ? &fr0g_swb_39 : &fr0g_swb_26, *fl = fhd ? &fr0g_swl_18 : &fr0g_swl_12;
    // content stays out of the last 8 px of the screen (the goggle's burn-in orbit wraps it to the other side)
    const int x0 = S(10), x1 = BAR - S(14), iw = x1 - x0;
    u->IW = iw;

    u->root = box(parent);
    lv_obj_set_size(u->root, SW, SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, BAR, SH, W_BLK);
    lv_obj_t *Rb = fill(R, xR, 0, BAR, SH, W_BLK);
    lv_obj_t *Lc = box(L), *Rc = box(Rb);   // inner columns
    lv_obj_set_pos(Lc, x0, 0);
    lv_obj_set_size(Lc, iw, SH);
    lv_obj_set_pos(Rc, x0, 0);
    lv_obj_set_size(Rc, iw, SH);

    // ---- left: name, volts, mAh, amps, link, log
    fill(Lc, 0, S(8), iw, S(3), W_WHITE);
    u->name = text(Lc, fn, W_WHITE, 0, S(16), "");
    u->arm = rtext(Lc, fs, W_GREY, iw, iw, S(19));
    u->volt = text(Lc, fh, W_WHITE, -S(2), S(36), "");
    text(Lc, fl, W_GREY, 0, S(104), "volts per cell");
    fill(Lc, 0, S(124), iw, S(6), W_OFF);
    u->vbar = fill(Lc, 0, S(124), iw, S(6), W_WHITE);
    u->mah = text(Lc, fm, W_WHITE, -S(1), S(140), "");
    text(Lc, fl, W_GREY, 0, S(188), "mAh used");
    u->amp = text(Lc, fm, W_WHITE, -S(1), S(208), "");
    text(Lc, fl, W_GREY, 0, S(256), "amps");
    u->lq = text(Lc, fm, W_BLUE, -S(1), S(276), "");
    text(Lc, fl, W_GREY, 0, S(324), "link %");
    fill(Lc, 0, S(352), iw, S(1), W_DARK);
    text(Lc, fl, W_GREY, 0, S(358), "log");
    for (int i = 0; i < 4; i++) {
        u->log[i] = text(Lc, fs, W_WHITE, 0, S(378 + i * 22), "");
        u->logv[i] = rtext(Lc, fs, W_GREY, iw, iw, S(378 + i * 22));
    }

    // ---- right: time, throttle, motors, gyro, mode
    fill(Rc, 0, S(8), iw, S(3), W_WHITE);
    u->tim = text(Rc, fh, W_WHITE, -S(2), S(14), "");
    text(Rc, fl, W_GREY, 0, S(82), "flight time");
    u->thr = text(Rc, fm, W_BLUE, -S(1), S(102), "");
    text(Rc, fl, W_GREY, 0, S(150), "throttle %");
    for (int k = 0; k < 4; k++) {
        fill(Rc, 0, S(174 + k * 12), iw, S(6), W_OFF);
        u->mot[k] = fill(Rc, 0, S(174 + k * 12), 0, S(6), W_WHITE);
    }
    text(Rc, fl, W_GREY, 0, S(222), "motors");
    u->gsz = iw;   // 136 / 204
    u->gbuf = fhd ? gyro_fhd : gyro_hd;
    u->gyro = lv_canvas_create(Rc);
    lv_canvas_set_buffer(u->gyro, u->gbuf, u->gsz, u->gsz, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(u->gyro, 0, S(246));
    gyro_draw(u, 0, 0, 0);
    u->mode = text(Rc, fn, W_WHITE, 0, S(392), "");
    u->air = rtext(Rc, fn, W_BLUE, iw, iw, S(392));
    u->alt = text(Rc, fm, W_WHITE, -S(1), S(424), "");
    u->altl = text(Rc, fl, W_GREY, 0, S(472), "");
    // goggle status (analog quads)
    fill(Lc, 0, S(470), iw, S(1), W_DARK);
    u->gch = text(Lc, fs, W_WHITE, 0, S(478), "");
    for (int i = 0; i < 5; i++) {
        const int h = S(4 + i * 3);
        u->gbar[i] = fill(Lc, S(30 + i * 6), S(494) - h, S(4), h, W_OFF);
    }
    u->grec = rtext(Lc, fs, W_RED, iw, iw, S(478));
    u->gbat = text(Lc, fs, W_GREY, 0, S(500), "");
    u->gclk = rtext(Lc, fs, W_GREY, iw, iw, S(500));

    // ---- sticks, one per bar: thin square, white dot
    u->stk_sz = S(116);
    u->stk_x = (iw - u->stk_sz) / 2;
    u->stk_y = S(560);
    for (int k = 0; k < 2; k++) {
        lv_obj_t *c = k ? Rc : Lc;
        const int sx = u->stk_x, sy = u->stk_y, z = u->stk_sz;
        fill(c, sx, sy, z, S(1), W_DARK);
        fill(c, sx, sy + z - S(1), z, S(1), W_DARK);
        fill(c, sx, sy, S(1), z, W_DARK);
        fill(c, sx + z - S(1), sy, S(1), z, W_DARK);
        fill(c, sx + z / 2, sy + S(6), S(1), z - S(12), W_OFF);
        fill(c, sx + S(6), sy + z / 2, z - S(12), S(1), W_OFF);
        u->cur[k] = fill(c, 0, 0, S(12), S(12), W_WHITE);
        lv_obj_set_style_radius(u->cur[k], LV_RADIUS_CIRCLE, 0);
    }
    u->stk_x += 0;

    // ---- over the picture: warning, card, boot. All opaque (semi-transparent pixels key against grey over video).
    for (int k = 0; k < 2; k++) {
        u->edge[k] = fill(R, k == 0 ? BAR : xR - S(5), 0, S(5), SH, W_RED);
        lv_obj_add_flag(u->edge[k], LV_OBJ_FLAG_HIDDEN);
    }
    const int ww = S(440);
    u->wrn = fill(R, (SW - ww) / 2, S(16), ww, S(66), W_BLK);
    fill(u->wrn, 0, 0, ww, S(3), W_WHITE);
    u->wrn_t = ctext(u->wrn, fw, W_WHITE, ww, S(8), "");
    u->wrn_h = ctext(u->wrn, fs, W_GREY, ww, S(42), "");
    lv_obj_add_flag(u->wrn, LV_OBJ_FLAG_HIDDEN);

    const int cw = S(320);
    u->card = fill(R, (SW - cw) / 2, SH - S(104), cw, S(80), W_BLK);
    fill(u->card, 0, 0, cw, S(3), W_WHITE);
    text(u->card, fn, W_WHITE, S(14), S(10), "Like & subscribe");
    text(u->card, fs, W_BLUE, S(14), S(36), "youtube.com/@fr0gzerofpv");
    text(u->card, fs, W_GREY, S(14), S(56), "github.com/fr0gzero");
    lv_obj_add_flag(u->card, LV_OBJ_FLAG_HIDDEN);

    {
        const int bw = S(420), bh = S(230);
        u->boot = fill(R, (SW - bw) / 2, (SH - bh) / 2, bw, bh, W_BLK);
        fill(u->boot, 0, 0, bw, S(3), W_WHITE);
        u->b_title = text(u->boot, fw, W_WHITE, S(20), S(12), "");
        u->b_craft = text(u->boot, fs, W_BLUE, S(20), S(50), "");
        for (int i = 0; i < 4; i++) {
            u->b_l[i] = text(u->boot, fs, W_GREY, S(20), S(84 + i * 24), "");
            u->b_v[i] = rtext(u->boot, fs, W_WHITE, bw, bw - S(20), S(84 + i * 24));
        }
        u->b_motto = text(u->boot, fl, W_GREY, S(20), S(194), "Fly it. Break it. Fix it. Send it again.");
        lv_obj_add_flag(u->boot, LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    p_created[fhd] = true;
#undef S
}

void fr0g_swiss_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (p_created[f])
            set_hidden(P[f].root, !show);
    if (!show)
        return;

    const bool armed = D.flags & 1, air = D.flags & 32;
    static float thr_s = 0, roll_s = 0, pitch_s = 0, st[4] = {100, 0, 100, 100}, mfull = 30000;
    thr_s += (D.thr - thr_s) * 0.3f;
    roll_s += (D.roll / 10.0f - roll_s) * 0.6f;
    pitch_s += (D.pitch / 10.0f - pitch_s) * 0.6f;
    for (int i = 0; i < 4; i++) {
        st[i] += (D.stk[i] - st[i]) * 0.5f;
        if (D.mot[i] > mfull)
            mfull = D.mot[i];
    }

    // gyro: 30 Hz while moving; trail keeps samples from the last 350 ms when the bar moves fast
    static uint32_t g_ms = 0;
    static float l_roll = 999, l_pitch = 999;
    bool g_dirty = false;
    if (ms - g_ms >= 33) {
        const float mv = fabsf(roll_s - l_roll) + fabsf(pitch_s - l_pitch);
        bool trail_live = false;
        for (int i = 0; i < tr_n; i++)
            if (ms - tr_ms[i] < 350)
                trail_live = true;
        if (mv > 0.4f || trail_live) {
            if (mv > 6.0f) {   // fast: add a ghost
                memmove(tr_r + 1, tr_r, sizeof(float) * (NTR - 1));
                memmove(tr_p + 1, tr_p, sizeof(float) * (NTR - 1));
                memmove(tr_ms + 1, tr_ms, sizeof(uint32_t) * (NTR - 1));
                tr_r[0] = l_roll;
                tr_p[0] = l_pitch;
                tr_ms[0] = ms;
                if (tr_n < NTR)
                    tr_n++;
            }
            g_dirty = true;
            g_ms = ms;
            l_roll = roll_s;
            l_pitch = pitch_s;
        }
    }

    int mavg = 0;
    for (int i = 0; i < 4; i++)
        mavg += D.mot[i] / 4;
    static const int MORD[4] = {3, 1, 2, 0};   // FL FR RL RR -> Betaflight motors 4 2 3 1
    const bool flash = (ms / 250) % 2;

    const char *nm = D.name;
    if (nm[0] == 'M' && nm[1] == 'K')
        nm += nm[2] == '.' ? 3 : 2;
    char volt[12], mah[12], amp[12], lq[8], tim[12], thr[8], mode[12];
    snprintf(volt, sizeof(volt), "%d.%02d", D.cv / 100, D.cv % 100);
    snprintf(mah, sizeof(mah), "%d", D.mah);
    snprintf(amp, sizeof(amp), "%d.%d", D.da / 10, D.da % 10);
    snprintf(lq, sizeof(lq), "%d", D.lq);
    snprintf(tim, sizeof(tim), "%d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
    snprintf(thr, sizeof(thr), "%d", (int)lrintf(thr_s));
    snprintf(mode, sizeof(mode), "%s", (D.flags & 8) ? "Angle" : (D.flags & 16) ? "Horizon" : "Acro");
    const lv_color_t vcol = fr0g_batt_col(W_WHITE, ms);

    // warnings
    static char shown[16] = "";
    static uint32_t gone = 0;
    const int ct = core_temp(D.wtxt);
    const bool has = D.wtxt[0] != '\0' && (ct < 0 || ct >= CPU_HOT_C) && !wrn_ignored(D.wtxt);
    if (has) {
        strcpy(shown, D.wtxt);
        gone = 0;
    } else if (!gone)
        gone = ms;
    const bool wshow = shown[0] && (has || ms - gone < 250);
    const bool wcrit = D.wsev >= 3 || core_temp(shown) >= 0, wwarn = D.wsev == 2;
    char wt[24], wh[40];
    wrn_map(shown, wt, sizeof(wt), wh, sizeof(wh));

    const float ct_s = card_t / 1000.0f;
    const bool cshow = card_t >= 0 && ct_s < 8.0f;

    for (int f = 0; f < 2; f++) {
        if (!p_created[f])
            continue;
        sw_t *u = &P[f];
        const float s = u->s;
        set_txt(u->name, nm);
        set_txt(u->arm, armed ? "ARMED" : "safe");
        set_tc(u->arm, armed ? W_BLUE : W_GREY);
        set_txt(u->volt, volt);
        set_tc(u->volt, vcol);
        set_bg(u->vbar, vcol);
        set_w(u->vbar, (int)lrintf(u->IW * clampf((D.cv - 320) / 100.0f)));
        set_txt(u->mah, mah);
        set_txt(u->amp, amp);
        set_txt(u->lq, lq);
        set_tc(u->lq, D.lq < 70 ? W_YEL : W_BLUE);
        for (int i = 0; i < 4; i++) {
            const bool on = i < n_ev && ms - EV[i].born < 30000;
            set_txt(u->log[i], on ? EV[i].e : "");
            set_txt(u->logv[i], on ? EV[i].v : "");
            set_tc(u->log[i], i == 0 ? W_WHITE : W_GREY);
        }
        set_txt(u->tim, tim);
        set_txt(u->thr, thr);
        for (int k = 0; k < 4; k++) {
            const int r = D.mot[MORD[k]];
            const bool lag = armed && mavg > 3000 && r < mavg * 85 / 100;
            set_w(u->mot[k], (int)lrintf(u->IW * clampf(r / mfull)));
            set_bg(u->mot[k], lag ? W_RED : W_WHITE);
        }
        if (g_dirty)
            gyro_draw(u, roll_s, pitch_s, ms);
        set_txt(u->mode, mode);
        set_txt(u->air, air ? "Air" : "");
        {
            char a[12];
            if (D.alt_dm > -999999)
                snprintf(a, sizeof(a), "%d", D.alt_dm / 10);
            else
                a[0] = '\0';
            set_txt(u->alt, a);
            set_txt(u->altl, a[0] ? "altitude m" : "");
            const int sig = FG.arssi < 0 ? -1 : (FG.arssi + 10) / 20;
            set_txt(u->gch, FG.ch);
            for (int i = 0; i < 5; i++)
                set_bg(u->gbar[i], sig < 0 ? W_OFF : i < sig ? (sig <= 1 ? W_RED : W_WHITE) : W_OFF);
            set_txt(u->grec, FG.nosd ? "No SD" : FG.rec ? (flash ? "Rec" : "") : "");
            set_txt(u->gbat, FG.gbat);
            set_tc(u->gbat, FG.gbat_low && flash ? W_RED : W_GREY);
            set_txt(u->gclk, FG.clock);
        }
        // sticks
        const int in = u->stk_sz - (int)(20 * s), d = lv_obj_get_width(u->cur[0]);
        for (int k = 0; k < 2; k++) {
            const int px = u->stk_x + (int)(10 * s) + (int)(st[k * 2] / 199.0f * in);
            const int py = u->stk_y + (int)(10 * s) + (int)((1 - st[k * 2 + 1] / 199.0f) * in);
            lv_obj_set_pos(u->cur[k], px - d / 2, py - d / 2);
            set_hidden(u->cur[k], D.analog && !D.has_fr0g);
        }
        // warning
        for (int k = 0; k < 2; k++)
            set_hidden(u->edge[k], !(wshow && wcrit && flash));
        set_hidden(u->wrn, !wshow);
        if (wshow) {
            set_txt(u->wrn_t, wt);
            set_txt(u->wrn_h, wh);
            set_bg(u->wrn, wcrit && flash ? W_RED : W_BLK);
            set_tc(u->wrn_t, wcrit ? W_WHITE : wwarn ? W_YEL : W_WHITE);
            set_tc(u->wrn_h, wcrit && flash ? W_WHITE : W_GREY);
        }
        set_hidden(u->card, !cshow);
        // boot
        set_hidden(u->boot, !BOOT.show);
        if (BOOT.show) {
            set_txt(u->b_title, BOOT.title);
            set_txt(u->b_craft, BOOT.visible >= 0 ? BOOT.craft : "");
            for (int i = 0; i < 4; i++) {
                const bool on = i < BOOT.n && BOOT.visible > i;
                set_txt(u->b_l[i], on ? BOOT.line[i] : "");
                set_txt(u->b_v[i], on ? BOOT.val[i] : "");
                set_tc(u->b_v[i], BOOT.ok[i] ? W_WHITE : W_YEL);
            }
            set_hidden(u->b_motto, BOOT.visible <= BOOT.n);
        }
    }
}
