/*
 * fr0gOS 3.1 "Old Navy" theme (Mark 4-2, HDZero).
 * Navy panels, brass rules, stencil headings, typewriter numbers. Throttle is a ship's engine order telegraph
 * (STOP / SLOW / HALF / FULL / FLANK), roll and pitch a clinometer (heel / trim), the sticks two plotting boards
 * ("HELM"), the battery is FUEL and the combat log the ship's log. Everything over the video is plain outlined
 * text: trick pops, like & subscribe, the after-action report.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

LV_FONT_DECLARE(fr0g_nst_13); LV_FONT_DECLARE(fr0g_nst_20); LV_FONT_DECLARE(fr0g_nst_30);
LV_FONT_DECLARE(fr0g_nst_38); LV_FONT_DECLARE(fr0g_nst_48); LV_FONT_DECLARE(fr0g_nst_57);
LV_FONT_DECLARE(fr0g_nst_72);
LV_FONT_DECLARE(fr0g_ncp_9); LV_FONT_DECLARE(fr0g_ncp_11); LV_FONT_DECLARE(fr0g_ncp_13); LV_FONT_DECLARE(fr0g_ncp_16);
LV_FONT_DECLARE(fr0g_ncp_17); LV_FONT_DECLARE(fr0g_ncp_20); LV_FONT_DECLARE(fr0g_ncp_26);
LV_FONT_DECLARE(fr0g_ncp_30); LV_FONT_DECLARE(fr0g_ncp_40); LV_FONT_DECLARE(fr0g_ncp_60);

#define NV_BG lv_color_hex(0x0D1B2E)
#define NV_PLOT lv_color_hex(0x0A1626)
#define NV_LINE lv_color_hex(0x24395A)
#define NV_BRASS lv_color_hex(0xC9A961)
#define NV_CREAM lv_color_hex(0xECE3CF)
#define NV_STEEL lv_color_hex(0x8FB3D9)
#define NV_DIM lv_color_hex(0x5D7699)
#define NV_RED lv_color_hex(0xE0503F)
#define NV_YEL lv_color_hex(0xF2C14E)

typedef struct {
    float s;
    int SW, SH, BAR, IW;
    lv_obj_t *root, *name, *model, *volt, *seg[8], *low, *row_v[4], *edge;
    lv_obj_t *tgl[5], *thr, *heel, *trim;
    lv_obj_t *gch, *grec, *gbat, *gclk;
    lv_obj_t *tim, *mode, *air, *logt[4], *loge[4], *tricks, *spec_l[8], *spec_v[8];
    lv_obj_t *ctel, *ccli, *chelm[2], *ctr;
    f3cv_t tel, cli, helm[2], tr;
    gimbal_t gm[2];
    lv_obj_t *gv[2];
    alert_t al;
    otxt_t pop, pop_s, card[2], rc_h, rc_t, rc_l[6], rc_v[6], rc_c, b_t, b_c, b_l[4], b_v[4], b_m;
} nv_t;
static nv_t N[2];
static bool n_made[2];
static lv_color_t b_tel[2][204 * 117], b_cli[2][204 * 66], b_helm[2][2][96 * 96], b_helm_bg[2][96 * 96], b_tr[2][204 * 114];
static bool helm_bg_ok[2];
static lv_color_t b_gm[2][2][204 * 204], b_gm_bg[2][2][204 * 204];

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
static void set_hidden(lv_obj_t *o, bool h) {
    if (o && lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        if (h)
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}
static lv_obj_t *canvas(lv_obj_t *p, f3cv_t *c, lv_color_t *buf, int x, int y, int w, int h, lv_color_t bg) {
    c->b = buf, c->w = w, c->h = h;
    lv_obj_t *cv = lv_canvas_create(p);
    lv_canvas_set_buffer(cv, buf, w, h, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(cv, x, y);
    f3_clear(c, bg);
    return cv;
}
static lv_obj_t *rule(lv_obj_t *p, int y, int w, int h, lv_color_t c) { return fill(p, 0, y, w, h, c); }

void fr0g_navy_create(uint8_t fhd, lv_obj_t *parent) {
    nv_t *u = &N[fhd];
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
    u->s = s;
    u->SW = fhd ? 1920 : 1280, u->SH = fhd ? 1080 : 720, u->BAR = S(160);
    const lv_font_t *st = fhd ? &fr0g_nst_20 : &fr0g_nst_13, *sm = fhd ? &fr0g_nst_30 : &fr0g_nst_20,
                    *sb = fhd ? &fr0g_nst_57 : &fr0g_nst_38, *sx = fhd ? &fr0g_nst_72 : &fr0g_nst_48,
                    *cs = fhd ? &fr0g_ncp_16 : &fr0g_ncp_11, *cr = fhd ? &fr0g_ncp_20 : &fr0g_ncp_13,
                    *cp = fhd ? &fr0g_ncp_26 : &fr0g_ncp_17, *cl = fhd ? &fr0g_ncp_30 : &fr0g_ncp_20,
                    *cb = fhd ? &fr0g_ncp_60 : &fr0g_ncp_40;
    const int x0 = S(12), iw = u->BAR - 2 * x0, xR = u->SW - u->BAR;
    u->IW = iw;
    u->root = box(parent);
    lv_obj_set_size(u->root, u->SW, u->SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, u->BAR, u->SH, NV_BG), *Rb = fill(R, xR, 0, u->BAR, u->SH, NV_BG);
    fill(R, u->BAR - 1, 0, 1, u->SH, NV_LINE), fill(R, xR, 0, 1, u->SH, NV_LINE);
    lv_obj_t *Lc = box(L), *Rc = box(Rb);
    lv_obj_set_pos(Lc, x0, 0), lv_obj_set_size(Lc, iw, u->SH);
    lv_obj_set_pos(Rc, x0, 0), lv_obj_set_size(Rc, iw, u->SH);

    // ---- left: hull number, fuel, measurements, engine order telegraph, clinometer, goggle
    u->name = txt(Lc, sb, NV_CREAM, 0, S(10), "");
    u->model = txt(Lc, cs, NV_BRASS, 0, S(52), "");
    rule(Lc, S(68), iw, S(2), NV_BRASS);
    txt(Lc, st, NV_STEEL, 0, S(76), "FUEL");
    rtxt(Lc, cs, NV_STEEL, S(78));
    lv_label_set_text(lv_obj_get_child(Lc, lv_obj_get_child_cnt(Lc) - 1), "V/CELL");
    u->volt = txt(Lc, cb, NV_CREAM, 0, S(90), "");
    const int sgw = (iw - 7 * S(2)) / 8;
    for (int i = 0; i < 8; i++)
        u->seg[i] = fill(Lc, i * (sgw + S(2)), S(136), sgw, S(9), NV_LINE);
    u->low = txt(Lc, sm, NV_RED, 0, S(150), "");
    static const char *ROWL[4] = {"AMPS", "USED", "LINK", "PEAK G"};
    for (int i = 0; i < 4; i++) {
        txt(Lc, cr, NV_STEEL, 0, S(158 + i * 18), ROWL[i]);
        u->row_v[i] = rtxt(Lc, cr, NV_CREAM, S(158 + i * 18));
    }
    rule(Lc, S(250), iw, 1, NV_LINE);
    txt(Lc, st, NV_STEEL, 0, S(256), "ENGINE ORDER");
    u->ctel = canvas(Lc, &u->tel, b_tel[fhd], 0, S(272), iw, S(78), NV_BG);
    static const char *TG[5] = {"STOP", "SLOW", "HALF", "FULL", "FLANK"};
    static const int TX[5] = {0, 28, 56, 84, 109};
    const lv_font_t *ct = fhd ? &fr0g_ncp_13 : &fr0g_ncp_9;
    for (int i = 0; i < 5; i++)
        u->tgl[i] = txt(Lc, ct, NV_STEEL, S(TX[i]), S(351), TG[i]);
    u->thr = txt(Lc, cr, NV_CREAM, 0, S(366), "");
    rule(Lc, S(388), iw, 1, NV_LINE);
    txt(Lc, st, NV_STEEL, 0, S(394), "HEEL / TRIM");
    u->ccli = canvas(Lc, &u->cli, b_cli[fhd], 0, S(410), iw, S(44), NV_BG);
    u->heel = txt(Lc, cs, NV_CREAM, 0, S(458), "");
    u->trim = rtxt(Lc, cs, NV_CREAM, S(458));
    // big left gimbal: plotting board, one stick per side
    const gimbal_style_t GS = {NV_BG, NV_PLOT, NV_LINE, NV_BRASS, NV_CREAM, NV_BRASS, NV_STEEL, NV_STEEL, true};
    rule(Lc, S(478), iw, 1, NV_LINE);
    txt(Lc, st, NV_STEEL, 0, S(484), "HELM  THR / YAW");
    gimbal_make(&u->gm[0], Lc, b_gm[fhd][0], b_gm_bg[fhd][0], 0, S(502), iw, 0, &GS, s);
    u->gv[0] = txt(Lc, cs, NV_CREAM, 0, S(502) + iw + S(3), "");
    rule(Lc, S(674), iw, 1, NV_LINE);
    u->gch = txt(Lc, cs, NV_STEEL, 0, S(680), "");
    u->grec = rtxt(Lc, cs, NV_RED, S(680));
    u->gbat = txt(Lc, cs, NV_STEEL, 0, S(696), "");
    u->gclk = rtxt(Lc, cs, NV_STEEL, S(696));
    u->edge = fill(R, u->BAR - S(3), 0, S(3), u->SH, NV_RED);
    lv_obj_add_flag(u->edge, LV_OBJ_FLAG_HIDDEN);

    // ---- right: watch, helm (sticks), traces, ship's log, specs
    txt(Rc, st, NV_STEEL, 0, S(10), "WATCH");
    u->tim = txt(Rc, cb, NV_CREAM, 0, S(24), "");
    u->mode = txt(Rc, st, NV_CREAM, 0, S(70), "");
    u->air = rtxt(Rc, cs, NV_BRASS, S(71));
    rule(Rc, S(88), iw, S(2), NV_BRASS);
    txt(Rc, st, NV_STEEL, 0, S(96), "HELM  ROLL / PITCH");
    gimbal_make(&u->gm[1], Rc, b_gm[fhd][1], b_gm_bg[fhd][1], 0, S(114), iw, 1, &GS, s);
    u->gv[1] = txt(Rc, cs, NV_CREAM, 0, S(114) + iw + S(3), "");
    const int dy = S(286) - S(186);   // everything below moves down under the big gimbal
    static const char *TRL[4] = {"THR", "ROLL", "PTCH", "YAW"};
    const lv_color_t TRC[4] = {NV_CREAM, NV_BRASS, NV_STEEL, NV_RED};
    for (int k = 0; k < 4; k++)
        txt(Rc, cs, TRC[k], 0, S(186 + k * 19) + dy, TRL[k]);
    u->ctr = canvas(Rc, &u->tr, b_tr[fhd], S(36), S(186) + dy, iw - S(36), S(76), NV_BG);
    rule(Rc, S(270) + dy, iw, 1, NV_LINE);
    txt(Rc, st, NV_STEEL, 0, S(276) + dy, "SHIP'S LOG");
    for (int i = 0; i < 4; i++) {
        u->logt[i] = txt(Rc, cs, NV_DIM, 0, S(294 + i * 16) + dy, "");
        u->loge[i] = txt(Rc, cs, NV_CREAM, S(40), S(294 + i * 16) + dy, "");
    }
    u->tricks = txt(Rc, cs, NV_STEEL, 0, S(362) + dy, "");
    rule(Rc, S(574), iw, 1, NV_LINE);
    txt(Rc, st, NV_STEEL, 0, S(580), "SPECS");
    for (int i = 0; i < 6; i++) {
        u->spec_l[i] = txt(Rc, cs, NV_STEEL, 0, S(598 + i * 16), "");
        u->spec_v[i] = rtxt(Rc, cs, NV_CREAM, S(598 + i * 16));
    }
    u->spec_l[6] = u->spec_l[7] = u->spec_v[6] = u->spec_v[7] = NULL;

    // ---- over the picture, text only
    const int vx = u->BAR + S(36);
    ot_make(&u->pop, R, sb, NV_CREAM, vx, S(30), S(2));
    ot_make(&u->pop_s, R, cp, NV_BRASS, vx, S(30) + lv_font_get_line_height(sb) + S(2), S(1));
    ot_make(&u->card[0], R, sm, NV_CREAM, vx, u->SH - S(84), S(2));
    ot_make(&u->card[1], R, cr, NV_BRASS, vx, u->SH - S(58), S(1));
    ot_set(&u->card[0], "LIKE & SUBSCRIBE"), ot_set(&u->card[1], "youtube.com/@fr0gzerofpv");
    alert_make(&u->al, R, sb, cr, vx, u->SH, s);
    ot_hide(&u->card[0], true), ot_hide(&u->card[1], true);
    const int rx = u->BAR + S(40);
    ot_make(&u->rc_h, R, sm, NV_BRASS, rx, S(96), S(1));
    ot_set(&u->rc_h, "AFTER-ACTION REPORT");
    ot_make(&u->rc_t, R, sx, NV_CREAM, rx, S(122), S(2));
    for (int i = 0; i < 6; i++) {
        const int cx = rx + (i % 3) * S(280), cy = S(210) + (i / 3) * S(86);
        ot_make(&u->rc_l[i], R, cr, NV_BRASS, cx, cy, S(1));
        ot_make(&u->rc_v[i], R, cb, NV_CREAM, cx, cy + S(16), S(2));
    }
    ot_make(&u->rc_c, R, cl, NV_CREAM, rx, S(400), S(1));
    ot_make(&u->b_t, R, sb, NV_CREAM, rx, S(150), S(2));
    ot_make(&u->b_c, R, cl, NV_BRASS, rx, S(200), S(1));
    for (int i = 0; i < 4; i++) {
        ot_make(&u->b_l[i], R, cl, NV_CREAM, rx, S(246 + i * 32), S(1));
        ot_make(&u->b_v[i], R, cl, NV_CREAM, rx + S(260), S(246 + i * 32), S(1));
    }
    ot_make(&u->b_m, R, cr, NV_STEEL, rx, S(390), S(1));
    ot_set(&u->b_m, "Fly it. Break it. Fix it. Send it again.");
    for (int i = 0; i < 6; i++)
        ot_hide(&u->rc_l[i], true), ot_hide(&u->rc_v[i], true);
    ot_hide(&u->rc_h, true), ot_hide(&u->rc_t, true), ot_hide(&u->rc_c, true);

    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    n_made[fhd] = true;
#undef S
}

// arc helper: polyline around (cx, cy) radius r from angle a0 to a1 (degrees, 0 = right, 90 = up)
static void arc(f3cv_t *c, float cx, float cy, float r, float a0, float a1, float w, lv_color_t col) {
    const int n = 24;
    float px = 0, py = 0;
    for (int i = 0; i <= n; i++) {
        const float a = (a0 + (a1 - a0) * i / n) * 0.0174533f, x = cx + cosf(a) * r, y = cy - sinf(a) * r;
        if (i)
            f3_line(c, px, py, x, y, w, col);
        px = x, py = y;
    }
}
// engine order telegraph: semicircle, sectors, the lit sweep to the throttle and the handle
static void draw_tel(nv_t *u, float thr) {
    f3cv_t *c = &u->tel;
    const float s = u->s, cx = c->w / 2.0f, cy = c->h - 8 * s, r = c->w * 0.44f;
    f3_clear(c, NV_BG);
    arc(c, cx, cy, r, 180, 0, 8 * s, NV_LINE);
    const float a = 180 - 180 * clampf(thr / 100.0f);
    if (thr > 0.5f)
        arc(c, cx, cy, r, 180, a, 8 * s, lv_color_mix(NV_BRASS, NV_BG, 110));
    arc(c, cx, cy, r + 5 * s, 180, 0, 0.8f * s, NV_BRASS);
    for (int i = 1; i < 5; i++) {   // sector lines
        const float t = (180 - 180 * (i == 1 ? 0.05f : i == 2 ? 0.25f : i == 3 ? 0.5f : 0.8f)) * 0.0174533f;
        f3_line(c, cx + cosf(t) * (r - 6 * s), cy - sinf(t) * (r - 6 * s), cx + cosf(t) * (r + 5 * s), cy - sinf(t) * (r + 5 * s), 0.8f * s, NV_BRASS);
    }
    const float ar = a * 0.0174533f;
    f3_line(c, cx, cy, cx + cosf(ar) * (r + 2 * s), cy - sinf(ar) * (r + 2 * s), 2.2f * s, NV_CREAM);
    f3_dot(c, cx, cy, 4.5f * s, NV_BRASS);
    lv_obj_invalidate(u->ctel);
}
// clinometer: an arc of marks hanging from the top, a pendulum needle at the roll angle
static void draw_cli(nv_t *u, float roll) {
    f3cv_t *c = &u->cli;
    const float s = u->s, cx = c->w / 2.0f, cy = -40 * s, r = 80 * s;
    f3_clear(c, NV_BG);
    arc(c, cx, cy, r, 228, 312, 0.8f * s, NV_BRASS);
    for (int d = -40; d <= 40; d += 10) {
        const float t = (270 + d) * 0.0174533f, k = d == 0 ? 8 : 4;
        f3_line(c, cx + cosf(t) * r, cy - sinf(t) * r, cx + cosf(t) * (r - k * s), cy - sinf(t) * (r - k * s), 0.8f * s, NV_BRASS);
    }
    float rr = roll;
    if (rr > 45) rr = 45;
    if (rr < -45) rr = -45;
    const float t = (270 - rr) * 0.0174533f;
    f3_line(c, cx, cy, cx + cosf(t) * (r + 2 * s), cy - sinf(t) * (r + 2 * s), 1.8f * s, NV_CREAM);
    lv_obj_invalidate(u->ccli);
}
// plotting board: range rings, cross, the stick as a dot with a short wake
__attribute__((unused)) static void draw_helm(nv_t *u, int k) {
    f3cv_t *c = &u->helm[k];
    const float s = u->s;
    const int fi = s > 1.2f;
    if (!helm_bg_ok[fi]) {   // the board itself is drawn once and copied in each frame
        f3cv_t g = {b_helm_bg[fi], c->w, c->h};
        const float cx = c->w / 2.0f, cy = c->h / 2.0f, R = c->w / 2.0f - 1;
        f3_clear(&g, NV_BG);
        for (int y = 0; y < g.h; y++)
            for (int x = 0; x < g.w; x++)
                if ((x - cx + 0.5f) * (x - cx + 0.5f) + (y - cy + 0.5f) * (y - cy + 0.5f) < R * R)
                    g.b[y * g.w + x] = NV_PLOT;
        arc(&g, cx, cy, R, 0, 360, 0.9f * s, NV_BRASS);
        arc(&g, cx, cy, R * 0.66f, 0, 360, 0.7f * s, NV_LINE);
        arc(&g, cx, cy, R * 0.33f, 0, 360, 0.7f * s, NV_LINE);
        f3_line(&g, cx - R, cy, cx + R, cy, 0.7f * s, NV_LINE);
        f3_line(&g, cx, cy - R, cx, cy + R, 0.7f * s, NV_LINE);
        helm_bg_ok[fi] = true;
    }
    memcpy(c->b, b_helm_bg[fi], sizeof(lv_color_t) * c->w * c->h);
    if (F3.sticks)
        f3_xy(c, k, NV_CREAM, NV_PLOT, 3.2f * s, 20);
    lv_obj_invalidate(u->chelm[k]);
}
static void draw_tr(nv_t *u) {
    f3cv_t *c = &u->tr;
    f3_clear(c, NV_BG);
    const int lane = c->h / 4, ch[4] = {1, 2, 3, 0};
    const lv_color_t col[4] = {NV_CREAM, NV_BRASS, NV_STEEL, NV_RED};
    for (int k = 0; k < 4; k++) {
        for (int x = 0; x < c->w; x += 3)
            c->b[(k * lane + lane / 2) * c->w + x] = NV_LINE;
        if (F3.sticks)
            f3_trace(c, ch[k], 0, k * lane + (int)(2 * u->s), c->w, lane - (int)(4 * u->s), col[k], 0.9f * u->s);
    }
    lv_obj_invalidate(u->ctr);
}

void fr0g_navy_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (n_made[f])
            set_hidden(N[f].root, !show);
    if (!show)
        return;
    const bool armed = D.flags & 1, air = D.flags & 32, flash = (ms / 250) % 2;
    static float thr_s = 0, roll_s = 0, pitch_s = 0;
    thr_s += (D.thr - thr_s) * 0.3f;
    roll_s += (D.roll / 10.0f - roll_s) * 0.4f;
    pitch_s += (D.pitch / 10.0f - pitch_s) * 0.4f;
    static uint32_t draw_ms = 0;
    const bool redraw = ms - draw_ms >= 33;
    if (redraw)
        draw_ms = ms;

    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;
    char nm[16], volt[12], rows[4][20], thr[28], heel[16], trim[16], tim[12], mode[12], tricks[20], gch[16];
    snprintf(nm, sizeof(nm), "MK %s", cn[0] ? cn : "?");
    snprintf(volt, sizeof(volt), "%d.%02d", D.cv / 100, D.cv % 100);
    snprintf(rows[0], 20, "%d.%d", D.da / 10, D.da % 10);
    snprintf(rows[1], 20, "%d mAh", D.mah);
    snprintf(rows[2], 20, "LQ %d", D.lq);
    snprintf(rows[3], 20, "%d.%d", F3.peak_g10 / 10, F3.peak_g10 % 10);
    int mavg = 0;
    for (int k = 0; k < 4; k++)
        mavg += D.mot[k] / 4;
    snprintf(thr, sizeof(thr), "THR %d%%  %d.%dk", (int)lrintf(thr_s), mavg / 1000, (mavg % 1000) / 100);
    const int hr = (int)lrintf(roll_s), tp = (int)lrintf(pitch_s);
    snprintf(heel, sizeof(heel), "HEEL %d%s", hr < 0 ? -hr : hr, hr > 1 ? " S" : hr < -1 ? " P" : "");
    snprintf(trim, sizeof(trim), "TRIM %d%s", tp < 0 ? -tp : tp, tp > 1 ? " UP" : tp < -1 ? " DN" : "");
    snprintf(tim, sizeof(tim), "%02d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
    snprintf(mode, sizeof(mode), "%s", (D.flags & 8) ? "ANGLE" : (D.flags & 16) ? "HORIZON" : "ACRO");
    snprintf(tricks, sizeof(tricks), "TRICKS %d", F3.tricks);
    snprintf(gch, sizeof(gch), "%s HDZ", FG.ch);
    const int band = thr_s < 5 ? 0 : thr_s < 25 ? 1 : thr_s < 50 ? 2 : thr_s < 80 ? 3 : 4;
    const int lb = fr0g_low_batt();
    const bool blink = fr0g_low_blink(ms);
    const lv_color_t vcol = lb ? NV_RED : fr0g_batt_col(NV_CREAM, ms);
    const int segs = (int)lrintf(8 * clampf((D.cv - 330) / 85.0f));
    const lv_opa_t eopa = (lv_opa_t)(lb == 2 ? (blink ? 255 : 60) : 60 + 195 * (0.5f + 0.5f * sinf(ms * 0.0126f)));
    const char *sl[8], *sv[8];
    const int sn = fr0g_specs(cn, sl, sv, 6);


    const uint32_t pa = ms - F3.pop_ms;
    const lv_opa_t popa = F3.pop_seq == 0 ? 0 : pa < 2500 ? 255 : pa < 3000 ? (lv_opa_t)(255 * (3000 - pa) / 500) : 0;
    char pop[40];
    snprintf(pop, sizeof(pop), "%s%s%s", F3.pop1, F3.pop2[0] ? " " : "", F3.pop2);
    const bool cshow = card_t >= 0 && card_t < 8000 && !F3.recap;
    const bool rc = F3.recap, bt = BOOT.show && !rc;
    char rct[40];
    snprintf(rct, sizeof(rct), "%s UNDER WAY", F3.rc_n > 0 ? F3.rc_v[0] : "--");
    char *sp = strstr(rct, " PB");
    if (sp)
        memmove(sp, sp + 3, strlen(sp + 3) + 1);

    for (int f = 0; f < 2; f++) {
        if (!n_made[f])
            continue;
        nv_t *u = &N[f];
        set_txt(u->name, nm);
        set_txt(u->model, strstr(cn, "4-2") ? "HDZERO  MOBULA 6" : "HDZERO");
        set_txt(u->volt, volt);
        set_tc(u->volt, vcol);
        set_opa(u->volt, 255);
        for (int i = 0; i < 8; i++)
            set_bg(u->seg[i], i < segs ? (lb ? NV_RED : NV_BRASS) : NV_LINE);
        set_txt(u->low, "");
        set_hidden(u->edge, !lb);
        if (lb)
            lv_obj_set_style_bg_opa(u->edge, eopa, 0);
        for (int i = 0; i < 4; i++)
            set_txt(u->row_v[i], rows[i]);
        set_tc(u->row_v[2], D.lq < 70 ? NV_YEL : NV_CREAM);
        set_tc(u->row_v[3], NV_BRASS);
        for (int i = 0; i < 5; i++)
            set_tc(u->tgl[i], i == band ? NV_CREAM : NV_DIM);
        set_txt(u->thr, thr);
        set_txt(u->heel, heel), set_txt(u->trim, trim);
        set_txt(u->gch, gch);
        set_txt(u->grec, FG.nosd ? "NO SD" : FG.rec ? "REC" : "");
        set_tc(u->grec, FG.nosd ? NV_YEL : NV_RED);
        set_txt(u->gbat, FG.gbat);
        set_tc(u->gbat, FG.gbat_low && flash ? NV_RED : NV_STEEL);
        set_txt(u->gclk, FG.clock);

        set_txt(u->tim, tim);
        set_txt(u->mode, armed ? mode : "MOORED");
        set_tc(u->mode, armed ? NV_CREAM : NV_STEEL);
        set_txt(u->air, air ? "AIR ON" : "AIR OFF");
        set_tc(u->air, air ? NV_BRASS : NV_DIM);
        for (int i = 0; i < 4; i++) {
            const bool on = i < n_ev && ms - EV[i].born < 60000;
            char t[12];
            snprintf(t, sizeof(t), "%d:%02d", EV[i].tenths / 600, (EV[i].tenths / 10) % 60);
            set_txt(u->logt[i], on ? t : "");
            set_txt(u->loge[i], on ? EV[i].e : "");
            set_tc(u->loge[i], i == 0 ? NV_CREAM : NV_STEEL);
        }
        set_txt(u->tricks, tricks);
        for (int i = 0; i < 6; i++) {
            set_txt(u->spec_l[i], i < sn ? sl[i] : "");
            set_txt(u->spec_v[i], i < sn ? sv[i] : "");
        }
        gimbal_draw(&u->gm[0]), gimbal_draw(&u->gm[1]);
        {
            char t[32];
            snprintf(t, sizeof(t), "THR %3d   YAW %+4d", (int)lrintf((fr0g_gimbal_y(0) + 1) * 50), (int)lrintf(fr0g_gimbal_x(0) * 100));
            set_txt(u->gv[0], t);
            snprintf(t, sizeof(t), "ROL %+4d  PIT %+4d", (int)lrintf(fr0g_gimbal_x(1) * 100), (int)lrintf(fr0g_gimbal_y(1) * 100));
            set_txt(u->gv[1], t);
        }
        if (redraw) {
            draw_tel(u, thr_s);
            draw_cli(u, roll_s);
            draw_tr(u);
        }

        ot_set(&u->pop, pop);
        ot_set(&u->pop_s, F3.pop3);
        ot_col(&u->pop, F3.pop_kind == F3_POP_PB ? (flash ? NV_BRASS : NV_CREAM) : NV_CREAM);
        ot_opa(&u->pop, popa), ot_opa(&u->pop_s, popa);
        ot_hide(&u->pop, rc || bt || popa == 0), ot_hide(&u->pop_s, rc || bt || popa == 0);
        ot_hide(&u->card[0], !cshow || bt), ot_hide(&u->card[1], !cshow || bt);
        ot_hide(&u->rc_h, !rc), ot_hide(&u->rc_t, !rc), ot_hide(&u->rc_c, !rc);
        alert_tick(&u->al, ms, rc || bt, NV_RED, NV_YEL, NV_CREAM);
        if (rc) {
            ot_set(&u->rc_t, rct);
            ot_set(&u->rc_c, F3.rc_combo);
        }
        for (int i = 0; i < 6; i++) {   // recap rows after TIME (which is the title)
            const int j = i + 1;
            const bool on = rc && j < F3.rc_n;
            ot_hide(&u->rc_l[i], !on), ot_hide(&u->rc_v[i], !on);
            if (on) {
                ot_set(&u->rc_l[i], F3.rc_l[j]);
                ot_set(&u->rc_v[i], F3.rc_v[j]);
                ot_col(&u->rc_v[i], strstr(F3.rc_v[j], "PB") ? (flash ? NV_BRASS : NV_CREAM) : NV_CREAM);
            }
        }
        ot_hide(&u->b_t, !bt), ot_hide(&u->b_c, !bt), ot_hide(&u->b_m, !bt || BOOT.visible <= BOOT.n);
        for (int i = 0; i < 4; i++) {
            const bool on = bt && i < BOOT.n && BOOT.visible > i;
            ot_hide(&u->b_l[i], !on), ot_hide(&u->b_v[i], !on);
            if (on) {
                ot_set(&u->b_l[i], BOOT.line[i]);
                ot_set(&u->b_v[i], BOOT.val[i]);
                ot_col(&u->b_v[i], BOOT.ok[i] ? NV_BRASS : NV_YEL);
            }
        }
        if (bt) {
            ot_set(&u->b_t, BOOT.title);
            ot_set(&u->b_c, BOOT.visible >= 0 ? BOOT.craft : "");
        }
    }
}
