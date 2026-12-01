/*
 * fr0gOS "16-bit arcade" HUD theme (Mark 4-2).
 * Mega Drive blue and gold bevelled pixel boxes, Unifont pixel text, battery as hearts ("LIFE"), mAh as COINS, motors as
 * ENGINES meters, throttle as BOOST, a pixel horizon ("LEVEL"), QUEST LOG, and an arcade boot screen ("PRESS ARM TO START").
 * Data, log and warning text come from fr0g_hud.c.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

#define P_BLUE lv_color_hex(0x3457FF)
#define P_NAVY lv_color_hex(0x000074)
#define P_DEEP lv_color_hex(0x00003C)
#define P_SKY lv_color_hex(0x74ACFF)
#define P_GOLD lv_color_hex(0xFFCE00)
#define P_RED lv_color_hex(0xCE0000)
#define P_PINKRED lv_color_hex(0xFF5A5A)
#define P_GREEN lv_color_hex(0x00AC34)
#define P_WHITE lv_color_hex(0xFFFFFF)
#define P_OFF lv_color_hex(0x141446)
#define P_HEARTOFF lv_color_hex(0x3C1428)
#define P_BLK lv_color_hex(0x000000)

LV_FONT_DECLARE(fr0g_uni_16); LV_FONT_DECLARE(fr0g_uni_24);
LV_FONT_DECLARE(fr0g_uni_32); LV_FONT_DECLARE(fr0g_uni_48);

typedef struct {
    lv_obj_t *outer, *fill, *hl[2], *sh[2];
} pbox_t;

typedef struct {
    float s;
    int SW, SH, BAR;
    lv_obj_t *root;
    lv_obj_t *name, *model;
    lv_obj_t *hearts;
    lv_color_t *hearts_buf;
    int hearts_w, hearts_h, hearts_lit;
    lv_obj_t *volt, *coins, *power, *lbar[5], *log[4];
    lv_obj_t *tim, *air, *mode, *arm_txt;
    pbox_t armbox;
    lv_obj_t *eng[4][8];
    lv_obj_t *boost, *bblk[10];
    lv_obj_t *lvl;
    lv_color_t *lvl_buf;
    int lvl_w, lvl_h;
    lv_obj_t *cur[2];
    int stk_x[2], stk_y, stk_sz;
    pbox_t wbox;
    lv_obj_t *wrn, *wrn_t, *wrn_h, *edge[2];
    lv_obj_t *card, *c_heart;
    lv_color_t *c_heart_buf;
    lv_obj_t *boot, *b_title, *b_p1, *b_l[4], *b_start, *b_motto;
} ar_t;

static ar_t P[2];
static bool p_created[2];
static lv_color_t hearts_hd[140 * 18], hearts_fhd[210 * 27];
static lv_color_t lvl_hd[132 * 76], lvl_fhd[198 * 114];
static lv_color_t cheart_hd[32 * 24], cheart_fhd[48 * 36];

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
// bevelled pixel box: black outline, fill, light top/left edge, dark bottom/right edge; returns the box for children
static lv_obj_t *pbox(lv_obj_t *p, pbox_t *b, int x0, int y0, int x1, int y1, lv_color_t fc, lv_color_t edge, float s) {
    const int e = (int)lrintf(3 * s), w = x1 - x0, h = y1 - y0;
    pbox_t t;
    if (!b)
        b = &t;
    b->outer = fill(p, x0, y0, w, h, P_BLK);
    b->fill = fill(b->outer, e, e, w - 2 * e, h - 2 * e, fc);
    b->hl[0] = fill(b->outer, e, e, w - 2 * e, e, edge);
    b->hl[1] = fill(b->outer, e, e, e, h - 2 * e, edge);
    b->sh[0] = fill(b->outer, e, h - 2 * e, w - 2 * e, e, P_DEEP);
    b->sh[1] = fill(b->outer, w - 2 * e, e, e, h - 2 * e, P_DEEP);
    return b->outer;
}
static void pbox_color(pbox_t *b, lv_color_t fc, lv_color_t edge) {
    if (lv_obj_get_style_bg_color(b->fill, 0).full == fc.full)
        return;
    lv_obj_set_style_bg_color(b->fill, fc, 0);
    lv_obj_set_style_bg_color(b->hl[0], edge, 0);
    lv_obj_set_style_bg_color(b->hl[1], edge, 0);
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
static lv_obj_t *ctext(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int pw, int cx, int y, const char *s) {
    lv_obj_t *l = text(p, f, c, 0, 0, s);
    lv_obj_align(l, LV_ALIGN_TOP_MID, cx - pw / 2, y);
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

// 8x6 pixel heart
static const char *HEART[6] = {"01100110", "11111111", "11111111", "01111110", "00111100", "00011000"};
static void heart_px(lv_color_t *b, int bw, int bh, int x0, int y0, int ps, lv_color_t c) {
    for (int r = 0; r < 6; r++)
        for (int q = 0; q < 8; q++)
            if (HEART[r][q] == '1')
                for (int yy = 0; yy < ps; yy++)
                    for (int xx = 0; xx < ps; xx++) {
                        const int x = x0 + q * ps + xx, y = y0 + r * ps + yy;
                        if (x >= 0 && x < bw && y >= 0 && y < bh)
                            b[y * bw + x] = c;
                    }
}
static void hearts_draw(ar_t *u, int lit) {
    for (int i = 0; i < u->hearts_w * u->hearts_h; i++)
        u->hearts_buf[i] = P_NAVY;
    const int ps = (int)lrintf(3 * u->s), step = (int)lrintf(25 * u->s);
    for (int k = 0; k < 5; k++)
        heart_px(u->hearts_buf, u->hearts_w, u->hearts_h, k * step, 0, ps, k < lit ? P_RED : P_HEARTOFF);
    lv_obj_invalidate(u->hearts);
    u->hearts_lit = lit;
}
// "Mode 7" horizon: banded 16-bit sky over a checkerboard floor that rolls with the quad and scrolls with the throttle,
// all in chunky 4 px blocks. pitch: nose up positive.
static void lvl_draw(ar_t *u, float roll, float pitch, float zoff) {
    const int w = u->lvl_w, h = u->lvl_h, b4 = (int)lrintf(4 * u->s);
    const float cx = w / 2.0f, cy = h / 2.0f, sn = sinf(roll * 0.01745f), cn = cosf(roll * 0.01745f), hz = pitch * 1.2f * u->s,
                focal = 0.8f * w;
    static const uint32_t SKY[4] = {0x000074, 0x0000AC, 0x3457FF, 0x74ACFF};   // dark at the top, light at the horizon
    for (int by = 0; by < h; by += b4)
        for (int bx = 0; bx < w; bx += b4) {
            const float dx = bx + b4 / 2.0f - cx, dy = by + b4 / 2.0f - cy;
            const float v = dx * sn + dy * cn, uu = dx * cn - dy * sn, below = v - hz;
            lv_color_t col;
            if (below < 0) {
                int band = 3 - (int)(-below / (6 * u->s));
                if (band < 0)
                    band = 0;
                col = lv_color_hex(SKY[band]);
            } else {
                const float depth = focal / (below + 1.0f * u->s);
                const float gx = uu * depth / focal * 0.9f, gz = depth * 0.2f + zoff;
                const bool chk = ((int)floorf(gx) + (int)floorf(gz)) & 1;
                col = depth > 14 ? lv_color_hex(0x00742A) : chk ? lv_color_hex(0x00AC34) : lv_color_hex(0x007422);
            }
            for (int yy = 0; yy < b4; yy++)
                for (int xx = 0; xx < b4; xx++) {
                    const int x = bx + xx, y = by + yy;
                    if (x < w && y < h)
                        u->lvl_buf[y * w + x] = col;
                }
        }
    lv_obj_invalidate(u->lvl);
}

void fr0g_arcade_create(uint8_t fhd, lv_obj_t *parent) {
    ar_t *u = &P[fhd];
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
    u->s = s;
    u->SW = fhd ? 1920 : 1280;
    u->SH = fhd ? 1080 : 720;
    u->BAR = S(160);
    const int SW = u->SW, SH = u->SH, BAR = u->BAR, xR = SW - BAR;
    const lv_font_t *f = fhd ? &fr0g_uni_24 : &fr0g_uni_16, *fb = fhd ? &fr0g_uni_48 : &fr0g_uni_32;
    lv_obj_t *b;

    u->root = box(parent);
    lv_obj_set_size(u->root, SW, SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, BAR, SH, P_BLK);
    lv_obj_t *Rb = fill(R, xR, 0, BAR, SH, P_BLK);
    // boxes stay out of the last 8 px of the screen (the goggle's burn-in orbit wraps them)
    const int x0 = S(6), x1 = BAR - S(10), bw = x1 - x0;

    // ---- left
    b = pbox(L, NULL, x0, S(6), x1, S(58), P_NAVY, P_SKY, s);
    u->name = ctext(b, fb, P_GOLD, bw, bw / 2, S(2), "");
    u->model = ctext(b, f, P_SKY, bw, bw / 2, S(32), "");
    b = pbox(L, NULL, x0, S(66), x1, S(170), P_NAVY, P_SKY, s);
    text(b, f, P_GOLD, S(10), S(8), "LIFE");
    u->hearts_w = S(140);
    u->hearts_h = S(18);
    u->hearts_buf = fhd ? hearts_fhd : hearts_hd;
    u->hearts = lv_canvas_create(b);
    lv_canvas_set_buffer(u->hearts, u->hearts_buf, u->hearts_w, u->hearts_h, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(u->hearts, S(10), S(32));
    hearts_draw(u, 5);
    u->volt = text(b, fb, P_WHITE, S(10), S(56), "");
    b = pbox(L, NULL, x0, S(176), x1, S(250), P_NAVY, P_SKY, s);
    text(b, f, P_GOLD, S(10), S(8), "COINS");
    u->coins = rtext(b, f, P_WHITE, bw, bw - S(10), S(8));
    text(b, f, P_GOLD, S(10), S(28), "POWER");
    u->power = rtext(b, f, P_WHITE, bw, bw - S(10), S(28));
    text(b, f, P_GOLD, S(10), S(48), "LINK");
    for (int k = 0; k < 5; k++) {
        const int hh = S(4 + k * 3);
        u->lbar[k] = fill(b, S(80 + k * 11), S(64) - hh, S(8), hh, P_GREEN);
    }
    b = pbox(L, NULL, x0, S(256), x1, S(400), P_NAVY, P_SKY, s);
    text(b, f, P_GOLD, S(10), S(8), "QUEST LOG");
    for (int i = 0; i < 4; i++)
        u->log[i] = text(b, f, P_WHITE, S(10), S(30 + i * 22), "");

    // ---- right
    b = pbox(Rb, NULL, x0, S(6), x1, S(58), P_NAVY, P_SKY, s);
    text(b, f, P_GOLD, S(10), S(6), "TIME");
    u->tim = rtext(b, fb, P_WHITE, bw, bw - S(10), S(14));
    b = pbox(Rb, &u->armbox, x0, S(66), x1, S(118), P_RED, P_PINKRED, s);
    u->arm_txt = ctext(b, fb, P_WHITE, bw, bw / 2, S(10), "");
    u->air = text(Rb, f, P_GREEN, S(12), S(124), "");
    u->mode = rtext(Rb, f, P_SKY, BAR, x1 - S(2), S(124));
    b = pbox(Rb, NULL, x0, S(148), x1, S(300), P_NAVY, P_SKY, s);
    text(b, f, P_GOLD, S(10), S(8), "ENGINES");
    static const char *MN[4] = {"FL", "FR", "RL", "RR"};
    for (int k = 0; k < 4; k++) {
        text(b, f, P_SKY, S(10), S(32 + k * 28), MN[k]);
        for (int q = 0; q < 8; q++)
            u->eng[k][q] = fill(b, S(36 + q * 12), S(36 + k * 28), S(9), S(12), P_OFF);
    }
    b = pbox(Rb, NULL, x0, S(306), x1, S(400), P_NAVY, P_SKY, s);
    text(b, f, P_GOLD, S(10), S(8), "BOOST");
    u->boost = rtext(b, f, P_WHITE, bw, bw - S(10), S(8));
    for (int q = 0; q < 10; q++)
        u->bblk[q] = fill(b, S(10 + q * 13), S(36), S(9), S(46), P_OFF);
    b = pbox(Rb, NULL, x0, S(406), x1, S(520), P_NAVY, P_SKY, s);
    text(b, f, P_GOLD, S(10), S(6), "LEVEL");
    u->lvl_w = bw - S(12);
    u->lvl_h = S(76);
    u->lvl_buf = fhd ? lvl_fhd : lvl_hd;
    u->lvl = lv_canvas_create(b);
    lv_canvas_set_buffer(u->lvl, u->lvl_buf, u->lvl_w, u->lvl_h, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(u->lvl, S(6), S(30));
    lvl_draw(u, 0, 0, 0);
    fill(b, bw / 2 - S(14), S(30) + u->lvl_h / 2, S(9), S(4), P_GOLD);
    fill(b, bw / 2 + S(5), S(30) + u->lvl_h / 2, S(9), S(4), P_GOLD);

    // ---- sticks
    u->stk_sz = S(116);
    u->stk_y = S(566);
    for (int k = 0; k < 2; k++) {
        lv_obj_t *Pb = k ? Rb : L;
        b = pbox(Pb, NULL, x0, S(534), x1, S(690), P_NAVY, P_SKY, s);
        text(b, f, P_GOLD, S(10), S(6), k ? "R STICK" : "L STICK");
        const int sx = (bw - u->stk_sz) / 2;
        u->stk_x[k] = sx;
        fill(b, sx + u->stk_sz / 2 - S(1), S(32) + S(4), S(3), u->stk_sz - S(8), lv_color_hex(0x1E2878));
        fill(b, sx + S(4), S(32) + u->stk_sz / 2 - S(1), u->stk_sz - S(8), S(3), lv_color_hex(0x1E2878));
        lv_obj_t *c = fill(b, 0, 0, S(13), S(13), P_GOLD);
        fill(c, 0, 0, S(13), S(3), P_WHITE);
        u->cur[k] = c;
    }
    u->stk_y = S(32);   // relative to the stick box

    // ---- over the picture
    for (int k = 0; k < 2; k++) {
        u->edge[k] = fill(R, k == 0 ? BAR : xR - S(5), 0, S(5), SH, P_RED);
        lv_obj_add_flag(u->edge[k], LV_OBJ_FLAG_HIDDEN);
    }
    u->wrn = pbox(R, &u->wbox, (SW - S(420)) / 2, S(14), (SW + S(420)) / 2, S(76), P_NAVY, P_GOLD, s);
    u->wrn_t = ctext(u->wrn, f, P_GOLD, S(420), S(210), S(10), "");
    u->wrn_h = ctext(u->wrn, f, P_WHITE, S(420), S(210), S(34), "");
    lv_obj_add_flag(u->wrn, LV_OBJ_FLAG_HIDDEN);

    u->card = pbox(R, NULL, (SW - S(330)) / 2, SH - S(100), (SW + S(330)) / 2, SH - S(24), P_NAVY, P_SKY, s);
    text(u->card, f, P_GOLD, S(14), S(8), "LIKE & SUBSCRIBE");
    u->c_heart_buf = fhd ? cheart_fhd : cheart_hd;
    u->c_heart = lv_canvas_create(u->card);
    lv_canvas_set_buffer(u->c_heart, u->c_heart_buf, S(32), S(24), LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(u->c_heart, S(286), S(10));
    text(u->card, f, P_WHITE, S(14), S(28), "youtube.com/@fr0gzerofpv");
    text(u->card, f, P_SKY, S(14), S(48), "github.com/fr0gzero");
    lv_obj_add_flag(u->card, LV_OBJ_FLAG_HIDDEN);

    {   // boot: arcade attract screen
        const int bw2 = S(440), bh = S(250);
        u->boot = pbox(R, NULL, (SW - bw2) / 2, (SH - bh) / 2, (SW + bw2) / 2, (SH + bh) / 2, P_NAVY, P_SKY, s);
        u->b_title = ctext(u->boot, fb, P_GOLD, bw2, bw2 / 2, S(12), "");
        u->b_p1 = ctext(u->boot, f, P_SKY, bw2, bw2 / 2, S(52), "");
        for (int i = 0; i < 4; i++)
            u->b_l[i] = text(u->boot, f, P_WHITE, S(40), S(84 + i * 22), "");
        u->b_start = ctext(u->boot, f, P_GOLD, bw2, bw2 / 2, S(184), "PRESS ARM TO START");
        u->b_motto = ctext(u->boot, f, P_SKY, bw2, bw2 / 2, S(212), "FLY IT. BREAK IT. FIX IT. SEND IT AGAIN.");
        lv_obj_add_flag(u->boot, LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    p_created[fhd] = true;
#undef S
}

void fr0g_arcade_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (p_created[f])
            set_hidden(P[f].root, !show);
    if (!show)
        return;

    const bool armed = D.flags & 1, air = D.flags & 32, bwarn = D.flags & 2, bcrit = D.flags & 4;
    static float thr_s = 0, roll_s = 0, pitch_s = 0, st[4] = {100, 0, 100, 100}, mfull = 30000;
    static uint32_t lvl_ms = 0;
    static float l_roll = 999, l_pitch = 999;
    thr_s += (D.thr - thr_s) * 0.3f;
    roll_s += (D.roll / 10.0f - roll_s) * 0.6f;
    pitch_s += (D.pitch / 10.0f - pitch_s) * 0.6f;
    for (int i = 0; i < 4; i++) {
        st[i] += (D.stk[i] - st[i]) * 0.5f;
        if (D.mot[i] > mfull)
            mfull = D.mot[i];
    }
    bool lvl_dirty = false;
    static float zoff = 0;
    static uint32_t z_ms = 0;
    zoff += (ms - z_ms < 200 ? (ms - z_ms) : 0) / 1000.0f * (0.3f + thr_s / 100.0f * 4.0f) * (armed ? 1.0f : 0.0f);
    z_ms = ms;
    if (ms - lvl_ms >= 33 && (fabsf(roll_s - l_roll) > 0.5f || fabsf(pitch_s - l_pitch) > 0.5f || armed)) {
        lvl_ms = ms;
        l_roll = roll_s;
        l_pitch = pitch_s;
        lvl_dirty = true;
    }
    const float pct = clampf((D.cv - 340) / 75.0f);
    const int hp = (int)ceilf(pct * 5 - 0.01f);
    int mavg = 0;
    for (int i = 0; i < 4; i++)
        mavg += D.mot[i] / 4;
    static const int MORD[4] = {3, 1, 2, 0};   // FL FR RL RR -> Betaflight motors 4 2 3 1
    const bool flash = (ms / 250) % 2;

    const char *nm = D.name;
    if (nm[0] == 'M' && nm[1] == 'K')
        nm += nm[2] == '.' ? 3 : 2;
    char volt[12], coins[12], power[12], lg[4][24], tim[12], boost[8], modes[12];
    snprintf(volt, sizeof(volt), "%d.%02dV", D.cv / 100, D.cv % 100);
    snprintf(coins, sizeof(coins), "%d", D.mah);
    snprintf(power, sizeof(power), "%d.%dA", D.da / 10, D.da % 10);
    for (int i = 0; i < 4; i++) {
        if (i < n_ev && ms - EV[i].born < 30000)
            snprintf(lg[i], sizeof(lg[i]), "%s %s", EV[i].e, EV[i].v);
        else
            lg[i][0] = '\0';
    }
    snprintf(tim, sizeof(tim), "%02d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
    snprintf(boost, sizeof(boost), "%d%%", (int)lrintf(thr_s));
    snprintf(modes, sizeof(modes), "%s", (D.flags & 8) ? "ANGLE" : (D.flags & 16) ? "HORIZ" : "ACRO");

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
    char wt[24], wh[40], wtt[32];
    wrn_map(shown, wt, sizeof(wt), wh, sizeof(wh));
    snprintf(wtt, sizeof(wtt), "! %s !", wt);

    const float ct_s = card_t / 1000.0f;
    const bool cshow = card_t >= 0 && ct_s < 8.0f;

    for (int f = 0; f < 2; f++) {
        if (!p_created[f])
            continue;
        ar_t *u = &P[f];
        const float s = u->s;
        set_txt(u->name, nm);
        set_txt(u->model, !strcmp(nm, "4-2") ? "MOBULA 6" : "");
        const int want = (bcrit && flash) ? 0 : hp;   // critical battery: hearts blink
        if (want != u->hearts_lit)
            hearts_draw(u, want);
        set_txt(u->volt, volt);
        set_tc(u->volt, bcrit ? P_RED : bwarn ? P_GOLD : P_WHITE);
        set_txt(u->coins, coins);
        set_txt(u->power, power);
        for (int k = 0; k < 5; k++)
            set_bg(u->lbar[k], k < (D.lq + 19) / 20 ? (D.lq < 70 ? P_GOLD : P_GREEN) : P_OFF);
        for (int i = 0; i < 4; i++) {
            set_txt(u->log[i], lg[i]);
            set_tc(u->log[i], lv_color_mix(i == 0 ? P_GOLD : P_WHITE, P_NAVY, (uint8_t)(255 - i * 55)));
        }
        set_txt(u->tim, tim);
        pbox_color(&u->armbox, armed ? P_RED : P_NAVY, armed ? P_PINKRED : P_SKY);
        set_txt(u->arm_txt, armed ? "ARMED" : "SAFE");
        set_tc(u->arm_txt, armed ? P_WHITE : P_SKY);
        set_txt(u->air, air ? "AIR" : "---");
        set_tc(u->air, air ? P_GREEN : P_OFF);
        set_txt(u->mode, modes);
        for (int k = 0; k < 4; k++) {
            const int r = D.mot[MORD[k]];
            const bool lag = armed && mavg > 3000 && r < mavg * 85 / 100;
            const int lit = (int)lrintf(8 * clampf(r / mfull));
            for (int q = 0; q < 8; q++)
                set_bg(u->eng[k][q], q < lit ? (lag ? P_RED : P_GREEN) : P_OFF);
        }
        set_txt(u->boost, boost);
        const int bl = (int)lrintf(10 * clampf(thr_s / 100.0f));
        for (int q = 0; q < 10; q++)
            set_bg(u->bblk[q], q < bl ? P_GOLD : P_OFF);
        if (lvl_dirty)
            lvl_draw(u, roll_s, pitch_s, zoff);
        // stick cursors snap to a 4 px grid
        const int in = u->stk_sz - (int)(16 * s), g = (int)lrintf(4 * s);
        for (int k = 0; k < 2; k++) {
            const int px = (u->stk_x[k] + (int)(8 * s) + (int)(st[k * 2] / 199.0f * in)) / g * g;
            const int py = (u->stk_y + (int)(8 * s) + (int)((1 - st[k * 2 + 1] / 199.0f) * in)) / g * g;
            const int d = lv_obj_get_width(u->cur[k]);
            lv_obj_set_pos(u->cur[k], px - d / 2, py - d / 2);
        }
        // warning
        for (int k = 0; k < 2; k++)
            set_hidden(u->edge[k], !(wshow && wcrit && flash));
        set_hidden(u->wrn, !wshow);
        if (wshow) {
            set_txt(u->wrn_t, wtt);
            set_txt(u->wrn_h, wh);
            if (wcrit)
                pbox_color(&u->wbox, flash ? P_RED : P_NAVY, P_PINKRED);
            else
                pbox_color(&u->wbox, P_NAVY, wwarn ? P_GOLD : P_SKY);
            set_tc(u->wrn_t, wcrit ? P_WHITE : wwarn ? P_GOLD : P_SKY);
        }
        // card with a beating pixel heart
        set_hidden(u->card, !cshow);
        if (cshow) {
            const bool beat = ((int)(ct_s * 2.4f)) % 2 == 0;
            const int cw = (int)lrintf(32 * s), ch = (int)lrintf(24 * s);
            for (int i = 0; i < cw * ch; i++)
                u->c_heart_buf[i] = P_NAVY;
            const int ps = (int)lrintf((beat ? 4 : 3) * s);
            heart_px(u->c_heart_buf, cw, ch, (cw - 8 * ps) / 2, (ch - 6 * ps) / 2, ps, P_RED);
            lv_obj_invalidate(u->c_heart);
        }
        // boot
        set_hidden(u->boot, !BOOT.show);
        if (BOOT.show) {
            char p1[40];
            snprintf(p1, sizeof(p1), "PLAYER 1: %s", BOOT.craft);
            set_txt(u->b_title, BOOT.title);
            set_txt(u->b_p1, BOOT.visible >= 0 ? p1 : "");
            for (int i = 0; i < 4; i++) {
                char l[40];
                if (i < BOOT.n && BOOT.visible > i) {
                    int nd = 13 - (int)strlen(BOOT.line[i]);
                    char dots[16];
                    if (nd < 2)
                        nd = 2;
                    memset(dots, '.', (size_t)nd);
                    dots[nd] = '\0';
                    snprintf(l, sizeof(l), "%s %s %s", BOOT.line[i], dots, BOOT.val[i]);
                } else
                    l[0] = '\0';
                set_txt(u->b_l[i], l);
                set_tc(u->b_l[i], BOOT.ok[i] ? P_WHITE : P_GOLD);
            }
            set_hidden(u->b_start, !(BOOT.visible > BOOT.n && flash));
            set_hidden(u->b_motto, BOOT.visible <= BOOT.n);
        }
    }
}
