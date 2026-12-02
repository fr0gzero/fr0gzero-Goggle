/*
 * fr0gOS "Pit Wall" HUD theme (Mark 4-2).
 * F1 timing-screen look: black bars, red stripe, heavy italic numerals, segment bars. Battery volts use the shared colour
 * ramp. Attitude is one thick white line in a ring (red dot = pitch); every flip or loop ticks the FLIPS counter.
 * Data, log and warning text come from fr0g_hud.c.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

#define K_WHITE lv_color_hex(0xFFFFFF)
#define K_RED lv_color_hex(0xE10600)
#define K_GREY lv_color_hex(0x8A8E93)
#define K_RING lv_color_hex(0x2A2A2A)
#define K_OFF lv_color_hex(0x222222)
#define K_GREEN lv_color_hex(0x2BD66A)
#define K_YEL lv_color_hex(0xFFD21F)
#define K_BLK lv_color_hex(0x0A0A0A)

LV_FONT_DECLARE(fr0g_pth_56); LV_FONT_DECLARE(fr0g_pth_84);
LV_FONT_DECLARE(fr0g_ptt_46); LV_FONT_DECLARE(fr0g_ptt_69);
LV_FONT_DECLARE(fr0g_ptm_32); LV_FONT_DECLARE(fr0g_ptm_48);
LV_FONT_DECLARE(fr0g_ptb_13); LV_FONT_DECLARE(fr0g_ptb_20);
LV_FONT_DECLARE(fr0g_ptb_18); LV_FONT_DECLARE(fr0g_ptb_27);
LV_FONT_DECLARE(fr0g_ptb_26); LV_FONT_DECLARE(fr0g_ptb_39);
LV_FONT_DECLARE(fr0g_swl_12); LV_FONT_DECLARE(fr0g_swl_18);

#define NSEG 10
typedef struct {
    float s;
    int SW, SH, BAR, IW;
    lv_obj_t *root;
    lv_obj_t *name, *volt, *vseg[NSEG], *amp, *mah, *lqb[5], *lq, *log[4], *logv[4];
    lv_obj_t *tim, *thr, *tseg[NSEG], *rpm[4], *flips, *plus, *mode, *air;
    lv_obj_t *ring;
    lv_obj_t *gbat, *clock, *vtxl, *vtx[8], *ch, *ant[4][5], *vlq[8], *rec;
    lv_color_t *gbuf;
    int gsz;
    lv_obj_t *cur[2];
    int stk_x, stk_y, stk_sz;
    lv_obj_t *wrn, *wrn_t, *wrn_h, *edge[2];
    lv_obj_t *card;
    lv_obj_t *boot, *b_title, *b_craft, *b_l[4], *b_v[4], *b_motto;
} pw_t;

static pw_t P[2];
static bool p_created[2];
static lv_color_t ring_hd[136 * 136], ring_fhd[204 * 204];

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
static lv_obj_t *rtext(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int pw, int x, int y) {
    lv_obj_t *l = text(p, f, c, 0, 0, "");
    lv_obj_align(l, LV_ALIGN_TOP_RIGHT, x - pw, y);
    return l;
}
static lv_obj_t *ctext(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int y, const char *s) {
    lv_obj_t *l = text(p, f, c, 0, 0, s);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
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
static void set_hidden(lv_obj_t *o, bool h) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        if (h)
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}
// row of NSEG segments, each nudged right as it goes up a little: reads as slanted timing-screen blocks
static void segs(lv_obj_t *p, lv_obj_t **out, int y, int iw, int h, float s) {
    const int g = (int)lrintf(3 * s), w = (iw - g * (NSEG - 1)) / NSEG;
    for (int i = 0; i < NSEG; i++)
        out[i] = fill(p, i * (w + g), y, w, h, K_OFF);
}

// ---- ring: tiny software rasteriser into the canvas buffer
static void g_dot(pw_t *u, float x, float y, float r, lv_color_t c) {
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
static void g_line(pw_t *u, float x0, float y0, float x1, float y1, float w, lv_color_t c) {
    const float len = hypotf(x1 - x0, y1 - y0);
    const int steps = (int)(len / (w * 0.5f + 0.5f)) + 1;
    for (int i = 0; i <= steps; i++) {
        const float t = (float)i / steps;
        g_dot(u, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, w, c);
    }
}
static void ring_draw(pw_t *u, float roll, float pitch) {
    const int n = u->gsz;
    for (int i = 0; i < n * n; i++)
        u->gbuf[i] = K_BLK;
    const float c = n / 2.0f, R = n * 0.42f, s = u->s;
    for (int k = 0; k < 360; k++) {   // thick dark ring
        const float a = k * 0.0174533f;
        g_dot(u, c + cosf(a) * R, c + sinf(a) * R, 3.2f * s, K_RING);
    }
    // fold pitch past 90 (Betaflight reports pitch -90..90 and flips roll at the top of a loop)
    float r = roll, p = pitch;
    if (p > 90) {
        p = 180 - p;
        r += 180;
    } else if (p < -90) {
        p = -180 - p;
        r += 180;
    }
    const float a = r * 0.0174533f, dx = cosf(a), dy = -sinf(a);
    g_line(u, c - dx * R * 0.8f, c - dy * R * 0.8f, c + dx * R * 0.8f, c + dy * R * 0.8f, 2.8f * s, K_WHITE);
    const float off = clampf(fabsf(p) / 90.0f) * (p < 0 ? -1 : 1) * R * 0.75f;   // nose up: dot rides up the ring
    g_dot(u, c - sinf(a) * off, c - cosf(a) * off, 4.5f * s, K_RED);
    lv_obj_invalidate(u->ring);
}

void fr0g_pit_create(uint8_t fhd, lv_obj_t *parent) {
    pw_t *u = &P[fhd];
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
    u->s = s;
    u->SW = fhd ? 1920 : 1280;
    u->SH = fhd ? 1080 : 720;
    u->BAR = S(160);
    const int SW = u->SW, SH = u->SH, BAR = u->BAR, xR = SW - BAR;
    const lv_font_t *fh = fhd ? &fr0g_pth_84 : &fr0g_pth_56, *ft = fhd ? &fr0g_ptt_69 : &fr0g_ptt_46,
                    *fm = fhd ? &fr0g_ptm_48 : &fr0g_ptm_32, *fs = fhd ? &fr0g_ptb_20 : &fr0g_ptb_13,
                    *fn = fhd ? &fr0g_ptb_27 : &fr0g_ptb_18, *fw = fhd ? &fr0g_ptb_39 : &fr0g_ptb_26,
                    *fl = fhd ? &fr0g_swl_18 : &fr0g_swl_12;
    // nothing coloured in the last 8 px of the screen (the goggle's burn-in orbit wraps it to the other side)
    const int x0 = S(10), x1 = BAR - S(14), iw = x1 - x0;
    u->IW = iw;

    u->root = box(parent);
    lv_obj_set_size(u->root, SW, SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, BAR, SH, K_BLK), *Rb = fill(R, xR, 0, BAR, SH, K_BLK);
    fill(L, S(8), 0, BAR - S(8), S(5), K_RED);
    fill(Rb, 0, 0, BAR - S(10), S(5), K_RED);
    lv_obj_t *Lc = box(L), *Rc = box(Rb);
    lv_obj_set_pos(Lc, x0, 0);
    lv_obj_set_size(Lc, iw, SH);
    lv_obj_set_pos(Rc, x0, 0);
    lv_obj_set_size(Rc, iw, SH);

    // ---- left: name, battery, amps, mAh, link, log
    u->name = text(Lc, ft, K_WHITE, -S(2), S(10), "");
    text(Lc, fs, K_RED, 0, S(68), "FR0G");
    text(Lc, fl, K_GREY, 0, S(94), "BATT / CELL");
    u->volt = text(Lc, fh, K_WHITE, -S(3), S(104), "");
    segs(Lc, u->vseg, S(176), iw, S(10), s);
    text(Lc, fl, K_GREY, 0, S(200), "AMPS");
    u->amp = text(Lc, fm, K_WHITE, -S(1), S(212), "");
    text(Lc, fl, K_GREY, 0, S(256), "MAH");
    u->mah = text(Lc, fm, K_WHITE, -S(1), S(268), "");
    text(Lc, fl, K_GREY, 0, S(312), "LINK");
    for (int i = 0; i < 5; i++) {
        const int h = S(6 + i * 4);
        u->lqb[i] = fill(Lc, i * S(13), S(350) - h, S(9), h, K_OFF);
    }
    u->lq = rtext(Lc, fm, K_WHITE, iw, iw, S(320));
    fill(Lc, 0, S(366), iw, S(2), K_RED);
    text(Lc, fl, K_GREY, 0, S(372), "LOG");
    for (int i = 0; i < 4; i++) {
        u->log[i] = text(Lc, fs, K_WHITE, 0, S(390 + i * 20), "");
        u->logv[i] = rtext(Lc, fs, K_GREY, iw, iw, S(390 + i * 20));
    }

    // ---- right: lap time, throttle, rpm, attitude ring, flips, mode
    text(Rc, fl, K_GREY, 0, S(12), "LAP");
    u->tim = text(Rc, ft, K_WHITE, -S(2), S(24), "");
    text(Rc, fl, K_GREY, 0, S(86), "THROTTLE");
    u->thr = text(Rc, ft, K_WHITE, -S(2), S(98), "");
    segs(Rc, u->tseg, S(158), iw, S(10), s);
    text(Rc, fl, K_GREY, 0, S(182), "RPM");
    for (int k = 0; k < 4; k++)
        u->rpm[k] = text(Rc, fn, K_WHITE, (k % 2) * (iw / 2), S(198 + (k / 2) * 22), "");
    u->gsz = iw;
    u->gbuf = fhd ? ring_fhd : ring_hd;
    u->ring = lv_canvas_create(Rc);
    lv_canvas_set_buffer(u->ring, u->gbuf, u->gsz, u->gsz, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(u->ring, 0, S(250));
    ring_draw(u, 0, 0);
    text(Rc, fl, K_GREY, 0, S(394), "FLIPS");
    u->flips = text(Rc, ft, K_WHITE, -S(2), S(406), "0");
    u->plus = text(Rc, fw, K_RED, S(64), S(420), "");
    u->mode = rtext(Rc, fn, K_WHITE, iw, iw, S(394));
    u->air = rtext(Rc, fn, K_RED, iw, iw, S(416));

    // ---- goggle status (was the stock HDZero overlay)
    fill(Lc, 0, S(470), iw, S(1), K_OFF);
    text(Lc, fl, K_GREY, 0, S(474), "GOGGLE");
    u->gbat = text(Lc, fn, K_WHITE, 0, S(488), "");
    u->clock = rtext(Lc, fn, K_WHITE, iw, iw, S(488));
    u->vtxl = text(Lc, fl, K_GREY, 0, S(516), "VTX");
    for (int i = 0; i < 8; i++)
        u->vtx[i] = fill(Lc, S(34) + i * S(13), S(519), S(10), S(9), K_OFF);
    fill(Rc, 0, S(470), iw, S(1), K_OFF);
    text(Rc, fl, K_GREY, 0, S(474), "VIDEO");
    u->ch = rtext(Rc, fs, K_WHITE, iw, iw, S(473));
    for (int a = 0; a < 4; a++)
        for (int b = 0; b < 5; b++) {
            const int h = S(4 + b * 3);
            u->ant[a][b] = fill(Rc, a * (iw / 4) + b * S(6), S(510) - h, S(4), h, K_OFF);
        }
    for (int i = 0; i < 8; i++)
        u->vlq[i] = fill(Rc, i * S(10), S(519), S(8), S(9), K_OFF);
    u->rec = rtext(Rc, fs, K_RED, iw, iw, S(515));

    // ---- sticks
    u->stk_sz = S(116);
    u->stk_x = (iw - u->stk_sz) / 2;
    u->stk_y = S(560);
    for (int k = 0; k < 2; k++) {
        lv_obj_t *c = k ? Rc : Lc;
        const int sx = u->stk_x, sy = u->stk_y, z = u->stk_sz;
        fill(c, sx, sy, z, z, K_OFF);
        fill(c, sx + S(2), sy + S(2), z - S(4), z - S(4), K_BLK);
        fill(c, sx + z / 2, sy + S(8), S(1), z - S(16), K_OFF);
        fill(c, sx + S(8), sy + z / 2, z - S(16), S(1), K_OFF);
        u->cur[k] = fill(c, 0, 0, S(12), S(12), K_WHITE);
        lv_obj_set_style_radius(u->cur[k], LV_RADIUS_CIRCLE, 0);
    }

    // ---- over the picture (opaque: semi-transparent pixels key against grey over video)
    for (int k = 0; k < 2; k++) {
        u->edge[k] = fill(R, k == 0 ? BAR : xR - S(5), 0, S(5), SH, K_RED);
        lv_obj_add_flag(u->edge[k], LV_OBJ_FLAG_HIDDEN);
    }
    const int ww = S(440);
    u->wrn = fill(R, (SW - ww) / 2, S(16), ww, S(68), K_BLK);
    fill(u->wrn, 0, 0, ww, S(5), K_RED);
    u->wrn_t = ctext(u->wrn, fw, K_WHITE, S(10), "");
    u->wrn_h = ctext(u->wrn, fs, K_GREY, S(44), "");
    lv_obj_add_flag(u->wrn, LV_OBJ_FLAG_HIDDEN);

    const int cw = S(320);
    u->card = fill(R, (SW - cw) / 2, SH - S(104), cw, S(82), K_BLK);
    fill(u->card, 0, 0, cw, S(5), K_RED);
    text(u->card, fn, K_WHITE, S(14), S(12), "LIKE & SUBSCRIBE");
    text(u->card, fs, K_RED, S(14), S(38), "youtube.com/@fr0gzerofpv");
    text(u->card, fs, K_GREY, S(14), S(58), "github.com/fr0gzero");
    lv_obj_add_flag(u->card, LV_OBJ_FLAG_HIDDEN);

    {
        const int bw = S(420), bh = S(232);
        u->boot = fill(R, (SW - bw) / 2, (SH - bh) / 2, bw, bh, K_BLK);
        fill(u->boot, 0, 0, bw, S(5), K_RED);
        u->b_title = text(u->boot, fw, K_WHITE, S(20), S(14), "");
        u->b_craft = text(u->boot, fs, K_RED, S(20), S(52), "");
        for (int i = 0; i < 4; i++) {
            u->b_l[i] = text(u->boot, fs, K_GREY, S(20), S(86 + i * 24), "");
            u->b_v[i] = rtext(u->boot, fs, K_WHITE, bw, bw - S(20), S(86 + i * 24));
        }
        u->b_motto = text(u->boot, fl, K_GREY, S(20), S(196), "FLY IT. BREAK IT. FIX IT. SEND IT AGAIN.");
        lv_obj_add_flag(u->boot, LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    p_created[fhd] = true;
#undef S
}

// flips/loops: total travel of the gravity direction. A full flip or loop is 360 deg of it; yaw spins don't move it.
static int n_flips;
static uint32_t flip_ms;
static void flip_track(uint32_t ms, float roll, float pitch, bool armed) {
    static bool was_armed = false, have = false;
    static float gx, gy, gz, acc = 0;
    static uint32_t still_ms = 0;
    if (armed && !was_armed)
        n_flips = 0;
    was_armed = armed;
    const float r = roll * 0.0174533f, p = pitch * 0.0174533f;
    const float x = -sinf(p), y = sinf(r) * cosf(p), z = cosf(r) * cosf(p);
    if (!have) {
        gx = x, gy = y, gz = z, have = true;
        return;
    }
    float d = gx * x + gy * y + gz * z;
    d = d > 1 ? 1 : d < -1 ? -1 : d;
    const float step = acosf(d) * 57.2958f;
    gx = x, gy = y, gz = z;
    if (step > 2.0f)   // rotating fast (> ~60 deg/s at 30 Hz)
        still_ms = ms;
    else if (ms - still_ms > 400)
        acc = 0;   // stopped rotating: start over
    acc += step;
    if (acc >= 330.0f && armed) {
        n_flips++;
        flip_ms = ms;
        acc -= 360.0f;
    }
}

void fr0g_pit_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (p_created[f])
            set_hidden(P[f].root, !show);
    if (!show)
        return;

    const bool armed = D.flags & 1, air = D.flags & 32;
    static float thr_s = 0, roll_s = 0, pitch_s = 0, st[4] = {100, 0, 100, 100};
    thr_s += (D.thr - thr_s) * 0.3f;
    roll_s += (D.roll / 10.0f - roll_s) * 0.6f;
    pitch_s += (D.pitch / 10.0f - pitch_s) * 0.6f;
    for (int i = 0; i < 4; i++)
        st[i] += (D.stk[i] - st[i]) * 0.5f;

    static uint32_t r_ms = 0;
    static float l_roll = 999, l_pitch = 999;
    bool r_dirty = false;
    if (ms - r_ms >= 33) {
        flip_track(ms, D.roll / 10.0f, D.pitch / 10.0f, armed);
        if (fabsf(roll_s - l_roll) + fabsf(pitch_s - l_pitch) > 0.4f) {
            r_dirty = true;
            l_roll = roll_s;
            l_pitch = pitch_s;
        }
        r_ms = ms;
    }

    const bool flash = (ms / 250) % 2;
    const char *nm = D.name;
    if (nm[0] == 'M' && nm[1] == 'K')
        nm += nm[2] == '.' ? 3 : 2;
    char nm6[8];
    snprintf(nm6, sizeof(nm6), "%s", nm);
    for (char *c = nm6; *c; c++)   // the big italic face only carries digits, '-', '.', ':'
        if ((*c < '0' || *c > ':') && *c != '-' && *c != '.' && *c != ' ')
            *c = ' ';
    char volt[12], mah[12], amp[12], lq[8], tim[12], thr[8], fl[8], rp[4][8];
    snprintf(volt, sizeof(volt), "%d.%02d", D.cv / 100, D.cv % 100);
    snprintf(mah, sizeof(mah), "%d", D.mah);
    snprintf(amp, sizeof(amp), "%d.%d", D.da / 10, D.da % 10);
    snprintf(lq, sizeof(lq), "%d", D.lq);
    snprintf(tim, sizeof(tim), "%d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
    snprintf(thr, sizeof(thr), "%d", (int)lrintf(thr_s));
    snprintf(fl, sizeof(fl), "%d", n_flips);
    static const int MORD[4] = {3, 1, 2, 0};   // FL FR RL RR -> Betaflight motors 4 2 3 1
    for (int k = 0; k < 4; k++)
        snprintf(rp[k], sizeof(rp[k]), "%dk", (D.mot[MORD[k]] + 500) / 1000);
    const lv_color_t vcol = fr0g_batt_col(K_WHITE, ms);
    const int vlit = (int)lrintf(NSEG * clampf((D.cv - 330) / 90.0f));
    const int tlit = (int)lrintf(NSEG * clampf(thr_s / 100.0f));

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
    const bool cshow = card_t >= 0 && card_t < 8000;
    const bool plus = n_flips > 0 && ms - flip_ms < 900;

    for (int f = 0; f < 2; f++) {
        if (!p_created[f])
            continue;
        pw_t *u = &P[f];
        const float s = u->s;
        set_txt(u->name, nm6);
        set_txt(u->volt, volt);
        set_tc(u->volt, vcol);
        for (int i = 0; i < NSEG; i++)
            set_bg(u->vseg[i], i < vlit ? (fr0g_batt_level() ? vcol : K_GREEN) : K_OFF);
        set_txt(u->amp, amp);
        set_txt(u->mah, mah);
        for (int i = 0; i < 5; i++)
            set_bg(u->lqb[i], D.lq >= 60 + i * 9 ? (D.lq < 70 ? K_YEL : K_WHITE) : K_OFF);
        set_txt(u->lq, lq);
        set_tc(u->lq, D.lq < 70 ? K_YEL : K_WHITE);
        for (int i = 0; i < 4; i++) {
            const bool on = i < n_ev && ms - EV[i].born < 30000;
            set_txt(u->log[i], on ? EV[i].e : "");
            set_txt(u->logv[i], on ? EV[i].v : "");
            set_tc(u->log[i], i == 0 ? K_WHITE : K_GREY);
        }
        set_txt(u->tim, tim);
        set_txt(u->thr, thr);
        for (int i = 0; i < NSEG; i++)
            set_bg(u->tseg[i], i < tlit ? (i >= 8 ? K_RED : K_WHITE) : K_OFF);
        for (int k = 0; k < 4; k++)
            set_txt(u->rpm[k], rp[k]);
        if (r_dirty)
            ring_draw(u, roll_s, pitch_s);
        // goggle status
        set_txt(u->gbat, FG.gbat);
        set_tc(u->gbat, FG.gbat_low ? (flash ? K_RED : K_WHITE) : K_WHITE);
        set_txt(u->clock, FG.clock);
        set_txt(u->vtxl, FG.vrx_hot ? (flash ? "VRX HOT" : "") : "VTX");
        set_tc(u->vtxl, FG.vrx_hot ? K_RED : K_GREY);
        for (int i = 0; i < 8; i++)
            set_bg(u->vtx[i], FG.vrx_hot ? K_BLK : i < FG.vtx_temp ? (i >= 6 ? K_RED : K_WHITE) : K_OFF);
        set_txt(u->ch, FG.ch);
        for (int a = 0; a < 4; a++)
            for (int b = 0; b < 5; b++)
                set_bg(u->ant[a][b], b < FG.ant[a] ? (FG.ant[a] <= 1 ? K_RED : K_WHITE) : K_OFF);
        for (int i = 0; i < 8; i++)
            set_bg(u->vlq[i], i < FG.vlq ? (FG.vlq <= 3 ? K_YEL : K_GREEN) : K_OFF);
        set_txt(u->rec, FG.nosd ? "NO SD" : FG.rec ? (flash ? "REC" : "") : FG.llock ? "LOCK" : "");
        set_tc(u->rec, FG.nosd ? K_YEL : FG.rec ? K_RED : K_GREY);
        set_txt(u->flips, fl);
        set_tc(u->flips, plus ? K_RED : K_WHITE);
        set_txt(u->plus, plus ? "+1" : "");
        set_txt(u->mode, (D.flags & 8) ? "ANGLE" : (D.flags & 16) ? "HORIZON" : "ACRO");
        set_txt(u->air, air ? "AIR" : "");
        const int in = u->stk_sz - (int)(20 * s), d = lv_obj_get_width(u->cur[0]);
        for (int k = 0; k < 2; k++) {
            const int px = u->stk_x + (int)(10 * s) + (int)(st[k * 2] / 199.0f * in);
            const int py = u->stk_y + (int)(10 * s) + (int)((1 - st[k * 2 + 1] / 199.0f) * in);
            lv_obj_set_pos(u->cur[k], px - d / 2, py - d / 2);
        }
        for (int k = 0; k < 2; k++)
            set_hidden(u->edge[k], !(wshow && wcrit && flash));
        set_hidden(u->wrn, !wshow);
        if (wshow) {
            set_txt(u->wrn_t, wt);
            set_txt(u->wrn_h, wh);
            set_bg(u->wrn, wcrit && flash ? K_RED : K_BLK);
            set_tc(u->wrn_t, wcrit ? K_WHITE : wwarn ? K_YEL : K_WHITE);
            set_tc(u->wrn_h, wcrit && flash ? K_WHITE : K_GREY);
        }
        set_hidden(u->card, !cshow);
        set_hidden(u->boot, !BOOT.show);
        if (BOOT.show) {
            set_txt(u->b_title, BOOT.title);
            set_txt(u->b_craft, BOOT.visible >= 0 ? BOOT.craft : "");
            for (int i = 0; i < 4; i++) {
                const bool on = i < BOOT.n && BOOT.visible > i;
                set_txt(u->b_l[i], on ? BOOT.line[i] : "");
                set_txt(u->b_v[i], on ? BOOT.val[i] : "");
                set_tc(u->b_v[i], BOOT.ok[i] ? K_WHITE : K_YEL);
            }
            set_hidden(u->b_motto, BOOT.visible <= BOOT.n);
        }
    }
}
