/*
 * fr0gOS analog-quad HUD themes, fed by ELRS telemetry (fr0g_tlm.c):
 *   AN_GLASS  Glass Cockpit  (Mark 7)   airliner instruments: tapes, value box, attitude ladder
 *   AN_PRINT  Blueprint      (6-1)      engineering drawing: navy sheet, white linework, quad elevations
 *   AN_NV     Night Vision   (6-2 and any quad without fr0gOS)   green phosphor, boxed reticle
 * One shared data/update path; each theme only differs in how it builds its objects and draws its attitude canvas.
 * Analog quads' FC OSD still draws its own warnings on the picture, so nothing here covers the video except the
 * boot box and the like & subscribe card.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

LV_FONT_DECLARE(fr0g_gl_32); LV_FONT_DECLARE(fr0g_gl_48);
LV_FONT_DECLARE(fr0g_swb_13); LV_FONT_DECLARE(fr0g_swb_20);
LV_FONT_DECLARE(fr0g_swb_18); LV_FONT_DECLARE(fr0g_swb_27);
LV_FONT_DECLARE(fr0g_swb_26); LV_FONT_DECLARE(fr0g_swb_39);
LV_FONT_DECLARE(fr0g_swl_12); LV_FONT_DECLARE(fr0g_swl_18);
LV_FONT_DECLARE(fr0g_lm_13); LV_FONT_DECLARE(fr0g_lm_20);
LV_FONT_DECLARE(fr0g_lm_18); LV_FONT_DECLARE(fr0g_lm_27);
LV_FONT_DECLARE(fr0g_lm_30); LV_FONT_DECLARE(fr0g_lm_45);
LV_FONT_DECLARE(fr0g_dv_12); LV_FONT_DECLARE(fr0g_dv_18);
LV_FONT_DECLARE(fr0g_dv_16); LV_FONT_DECLARE(fr0g_dv_24);
LV_FONT_DECLARE(fr0g_dv_30); LV_FONT_DECLARE(fr0g_dv_45);

#define HEX(x) lv_color_hex(x)
#define NSEG 20

typedef struct {
    float s;
    int SW, SH, BAR, IW, theme;
    lv_color_t ink, dim, acc, base, bg, off;
    const char *f_amp, *f_mah, *f_lq, *f_alt, *f_tim, *f_thr;
    lv_obj_t *root, *name, *volt, *amp, *mah, *lq, *log[4], *logv[4], *tim, *thr, *alt, *mode, *air, *arm, *motl;
    lv_obj_t *mot[4], *motv[4];
    int mot_h, mot_vertical;
    lv_obj_t *vfill, *vbox, *vseg[NSEG];
    int vmode, vlen, vy0, nseg;   // vmode 0 width bar, 1 tape (height from bottom), 2 segments
    lv_obj_t *tfill, *tbug, *tbugv;
    int tmode, tlen, ty0;          // 0 width bar, 1 tape with bug
    lv_obj_t *att[2];
    lv_color_t *abuf[2];
    int aw[2], ah[2];
    lv_obj_t *attl[2];
    lv_obj_t *stk_box[2], *cur[2];
    int stk_x[2], stk_y, stk_sz;
    lv_obj_t *gch, *gbar[5], *grec, *gbat, *gclk;
    lv_obj_t *card;
    lv_obj_t *boot, *b_title, *b_craft, *b_l[4], *b_v[4], *b_motto;
} an_t;

enum { AN_GLASS, AN_PRINT, AN_NV, AN_N };
static an_t A[AN_N][2];
static bool a_created[AN_N][2];
static lv_color_t buf_hd[AN_N][2][136 * 136], buf_fhd[AN_N][2][204 * 204];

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
static lv_obj_t *frame(lv_obj_t *p, int x, int y, int w, int h, lv_color_t c, int t) {
    lv_obj_t *o = box(p);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_border_color(o, c, 0);
    lv_obj_set_style_border_width(o, t, 0);
    lv_obj_set_style_border_opa(o, LV_OPA_COVER, 0);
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
static void set_bc(lv_obj_t *o, lv_color_t c) {
    if (o && lv_obj_get_style_border_color(o, 0).full != c.full)
        lv_obj_set_style_border_color(o, c, 0);
}
static void set_hidden(lv_obj_t *o, bool h) {
    if (o && lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        if (h)
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}

// ---- canvas rasteriser
typedef struct {
    lv_color_t *b;
    int w, h;
    float clip_r;   // >0: only inside this circle round the centre
} cv_t;
static void c_clear(cv_t *c, lv_color_t col) {
    for (int i = 0; i < c->w * c->h; i++)
        c->b[i] = col;
}
static void c_dot(cv_t *c, float x, float y, float r, lv_color_t col) {
    const int x0 = (int)floorf(x - r), x1 = (int)ceilf(x + r), y0 = (int)floorf(y - r), y1 = (int)ceilf(y + r);
    const float r2 = r * r, cx = c->w / 2.0f, cy = c->h / 2.0f, cr2 = c->clip_r * c->clip_r;
    for (int yy = y0; yy <= y1; yy++) {
        if (yy < 0 || yy >= c->h)
            continue;
        for (int xx = x0; xx <= x1; xx++) {
            if (xx < 0 || xx >= c->w)
                continue;
            const float dx = xx + 0.5f - x, dy = yy + 0.5f - y;
            if (dx * dx + dy * dy > r2)
                continue;
            if (c->clip_r > 0) {
                const float ex = xx + 0.5f - cx, ey = yy + 0.5f - cy;
                if (ex * ex + ey * ey > cr2)
                    continue;
            }
            c->b[yy * c->w + xx] = col;
        }
    }
}
static void c_line(cv_t *c, float x0, float y0, float x1, float y1, float w, lv_color_t col) {
    const float len = hypotf(x1 - x0, y1 - y0);
    const int steps = (int)(len / (w * 0.5f + 0.4f)) + 1;
    for (int i = 0; i <= steps; i++) {
        const float t = (float)i / steps;
        c_dot(c, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, w, col);
    }
}
// rotate (x, y) by angle a (radians) round (cx, cy), screen y down
static void rot(float cx, float cy, float a, float x, float y, float *ox, float *oy) {
    const float ca = cosf(a), sa = sinf(a);
    *ox = cx + x * ca - y * sa;
    *oy = cy + x * sa + y * ca;
}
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

static void draw_glass(an_t *u, float roll, float pitch) {
    cv_t c = {u->abuf[0], u->aw[0], u->ah[0], 0};
    c_clear(&c, HEX(0x000000));
    const float s = u->s, n = c.w, cx = n / 2, cy = n / 2, R = n * 0.4f;
    float r, p;
    norm_att(roll, pitch, &r, &p);
    const float a = -r * 0.0174533f, k = R / 30.0f;   // 30 deg of pitch from centre to rim
    c.clip_r = R - 1;
    float x0, y0, x1, y1;
    rot(cx, cy, a, -R * 2, p * k, &x0, &y0);
    rot(cx, cy, a, R * 2, p * k, &x1, &y1);
    c_line(&c, x0, y0, x1, y1, 1.0f * s, HEX(0xF4F6F8));
    for (int d = -60; d <= 60; d += 10) {
        if (!d)
            continue;
        const float yy = (p - d) * k, ww = (d % 20) ? R * 0.22f : R * 0.42f;
        rot(cx, cy, a, -ww, yy, &x0, &y0);
        rot(cx, cy, a, ww, yy, &x1, &y1);
        if (d > 0) {
            c_line(&c, x0, y0, x1, y1, 0.8f * s, HEX(0xF4F6F8));
        } else {   // below the horizon: dashed
            for (int q = 0; q < 6; q += 2) {
                const float t0 = q / 6.0f, t1 = (q + 1) / 6.0f;
                c_line(&c, x0 + (x1 - x0) * t0, y0 + (y1 - y0) * t0, x0 + (x1 - x0) * t1, y0 + (y1 - y0) * t1, 0.8f * s, HEX(0xF4F6F8));
            }
        }
    }
    c.clip_r = 0;
    for (int k2 = 0; k2 < 720; k2++) {   // rim
        const float t = k2 * 0.0087266f;
        c_dot(&c, cx + cosf(t) * R, cy + sinf(t) * R, 0.6f * s, HEX(0x7D8893));
    }
    static const int TK[] = {-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60};
    for (unsigned i = 0; i < sizeof(TK) / sizeof(TK[0]); i++) {
        const float t = (TK[i] - 90) * 0.0174533f, l = (TK[i] % 30) ? 4 * s : 8 * s;
        c_line(&c, cx + cosf(t) * R, cy + sinf(t) * R, cx + cosf(t) * (R + l), cy + sinf(t) * (R + l), 0.6f * s, HEX(0x7D8893));
    }
    // roll pointer, turns with the horizon
    const float pa = (-r - 90) * 0.0174533f;
    for (float q = 0; q < 9 * s; q += 1)
        c_dot(&c, cx + cosf(pa) * (R - 2 - q), cy + sinf(pa) * (R - 2 - q), (9 * s - q) * 0.35f, HEX(0x5FF2FF));
    // aircraft symbol
    const lv_color_t Y = HEX(0xFFD21F);
    c_line(&c, cx - R * 0.55f, cy, cx - R * 0.15f, cy, 1.4f * s, Y);
    c_line(&c, cx - R * 0.15f, cy, cx - R * 0.15f, cy + 6 * s, 1.4f * s, Y);
    c_line(&c, cx + R * 0.55f, cy, cx + R * 0.15f, cy, 1.4f * s, Y);
    c_line(&c, cx + R * 0.15f, cy, cx + R * 0.15f, cy + 6 * s, 1.4f * s, Y);
    c_dot(&c, cx, cy, 2.2f * s, Y);
    lv_obj_invalidate(u->att[0]);
}

// side/rear elevation of a cinewhoop: deck, two ducts with props, camera pod
static void quad_elev(cv_t *c, float a, float s, lv_color_t ink) {
    const float cx = c->w / 2.0f, cy = c->h / 2.0f + 4 * s, L = c->w * 0.36f;
    float x0, y0, x1, y1;
#define SEG(ax, ay, bx, by)                       \
    do {                                          \
        rot(cx, cy, a, ax, ay, &x0, &y0);         \
        rot(cx, cy, a, bx, by, &x1, &y1);         \
        c_line(c, x0, y0, x1, y1, 0.8f * s, ink); \
    } while (0)
    SEG(-L, -2 * s, L, -2 * s);
    SEG(-L, 2 * s, L, 2 * s);
    for (int sd = -1; sd <= 1; sd += 2) {
        const float m = sd * L * 0.72f, d = L * 0.28f;
        SEG(m - d, -8 * s, m + d, -8 * s);
        SEG(m - d, 3 * s, m + d, 3 * s);
        SEG(m - d, -8 * s, m - d, 3 * s);
        SEG(m + d, -8 * s, m + d, 3 * s);
        SEG(m - d * 1.1f, -10 * s, m + d * 1.1f, -10 * s);   // prop disc
    }
    SEG(-L * 0.16f, -9 * s, L * 0.16f, -9 * s);
    SEG(-L * 0.16f, -9 * s, -L * 0.16f, -2 * s);
    SEG(L * 0.16f, -9 * s, L * 0.16f, -2 * s);
#undef SEG
}
static void draw_print(an_t *u, float roll, float pitch) {
    const lv_color_t NV = HEX(0x0B3A75), WH = HEX(0xEAF2FF), LN = HEX(0x3A6AA0);
    float r, p;
    norm_att(roll, pitch, &r, &p);
    for (int k = 0; k < 2; k++) {
        cv_t c = {u->abuf[k], u->aw[k], u->ah[k], 0};
        c_clear(&c, NV);
        for (float x = 0; x < c.w; x += 6 * u->s)   // dashed ground line
            c_line(&c, x, c.h / 2.0f + 4 * u->s, x + 2 * u->s, c.h / 2.0f + 4 * u->s, 0.5f * u->s, LN);
        quad_elev(&c, (k == 0 ? -r : -fmodf(pitch, 360.0f)) * 0.0174533f, u->s, WH);
        lv_obj_invalidate(u->att[k]);
    }
}

static void draw_nv(an_t *u, float roll, float pitch) {
    const lv_color_t G = HEX(0x7DFF8A), D = HEX(0x2F6B36);
    cv_t c = {u->abuf[0], u->aw[0], u->ah[0], 0};
    c_clear(&c, HEX(0x020802));
    const float s = u->s, n = c.w, cx = n / 2, cy = n / 2, R = n * 0.48f;
    for (int i = 0; i < (int)n; i++) {   // box
        c.b[i] = D;
        c.b[(c.h - 1) * c.w + i] = D;
        c.b[i * c.w] = D;
        c.b[i * c.w + c.w - 1] = D;
    }
    float r, p;
    norm_att(roll, pitch, &r, &p);
    const float a = -r * 0.0174533f, off = p / 90.0f * R * 0.9f;
    float x0, y0, x1, y1;
    rot(cx, cy, a, -R * 1.3f, off, &x0, &y0);
    rot(cx, cy, a, -R * 0.25f, off, &x1, &y1);
    c_line(&c, x0, y0, x1, y1, 1.3f * s, G);
    rot(cx, cy, a, R * 0.25f, off, &x0, &y0);
    rot(cx, cy, a, R * 1.3f, off, &x1, &y1);
    c_line(&c, x0, y0, x1, y1, 1.3f * s, G);
    for (int d = -20; d <= 20; d += 40) {
        const float yy = off - d / 90.0f * R * 0.9f;
        rot(cx, cy, a, -R * 0.3f, yy, &x0, &y0);
        rot(cx, cy, a, R * 0.3f, yy, &x1, &y1);
        c_line(&c, x0, y0, x1, y1, 0.6f * s, D);
    }
    // chevron: the quad
    c_line(&c, cx - R * 0.18f, cy, cx - R * 0.06f, cy, 1.0f * s, G);
    c_line(&c, cx - R * 0.06f, cy, cx, cy + R * 0.06f, 1.0f * s, G);
    c_line(&c, cx, cy + R * 0.06f, cx + R * 0.06f, cy, 1.0f * s, G);
    c_line(&c, cx + R * 0.06f, cy, cx + R * 0.18f, cy, 1.0f * s, G);
    lv_obj_invalidate(u->att[0]);
}

static lv_obj_t *mk_canvas(an_t *u, int k, lv_obj_t *p, int x, int y, int w, int h, int theme, uint8_t fhd) {
    u->aw[k] = w;
    u->ah[k] = h;
    u->abuf[k] = fhd ? buf_fhd[theme][k] : buf_hd[theme][k];
    lv_obj_t *cv = lv_canvas_create(p);
    lv_canvas_set_buffer(cv, u->abuf[k], w, h, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(cv, x, y);
    u->att[k] = cv;
    return cv;
}

// sticks: two square boxes side by side, a dot each
static void mk_sticks(an_t *u, lv_obj_t *c, int y, int iw, lv_color_t edge, lv_color_t dot, bool round) {
    const float s = u->s;
    const int g = (int)(10 * s), z = (iw - g) / 2;
    u->stk_sz = z;
    u->stk_y = y;
    for (int k = 0; k < 2; k++) {
        u->stk_x[k] = k * (z + g);
        u->stk_box[k] = frame(c, u->stk_x[k], y, z, z, edge, 1);
        u->cur[k] = fill(c, 0, 0, (int)(8 * s), (int)(8 * s), dot);
        if (round)
            lv_obj_set_style_radius(u->cur[k], LV_RADIUS_CIRCLE, 0);
    }
}

// goggle status: channel, 5 signal bars, REC / NO SD, goggle battery, clock
static void mk_gog(an_t *u, lv_obj_t *c, int y, int iw, const lv_font_t *f, lv_color_t ink, lv_color_t off) {
    const float s = u->s;
    u->gch = text(c, f, ink, 0, y, "");
    for (int i = 0; i < 5; i++) {
        const int h = (int)((4 + i * 3) * s);
        u->gbar[i] = fill(c, (int)((30 + i * 6) * s), y + (int)(16 * s) - h, (int)(4 * s), h, off);
    }
    u->grec = rtext(c, f, HEX(0xFF3030), iw, iw, y);
    u->gbat = text(c, f, ink, 0, y + (int)(20 * s), "");
    u->gclk = rtext(c, f, ink, iw, iw, y + (int)(20 * s));
}

static lv_obj_t *mk_root(an_t *u, uint8_t fhd, lv_obj_t *parent, lv_obj_t **L, lv_obj_t **Rb, lv_obj_t **Lc, lv_obj_t **Rc) {
    const float s = u->s;
    u->root = box(parent);
    lv_obj_set_size(u->root, u->SW, u->SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    *L = fill(u->root, 0, 0, u->BAR, u->SH, u->bg);
    *Rb = fill(u->root, u->SW - u->BAR, 0, u->BAR, u->SH, u->bg);
    const int x0 = (int)(10 * s);
    u->IW = u->BAR - (int)(14 * s) - x0;   // stays out of the last 8 px (burn-in orbit)
    *Lc = box(*L);
    *Rc = box(*Rb);
    lv_obj_set_pos(*Lc, x0, 0);
    lv_obj_set_size(*Lc, u->IW, u->SH);
    lv_obj_set_pos(*Rc, x0, 0);
    lv_obj_set_size(*Rc, u->IW, u->SH);
    (void)fhd;
    return u->root;
}

static void mk_overlays(an_t *u, const lv_font_t *ft, const lv_font_t *fs, const lv_font_t *fl, lv_color_t bg, lv_color_t edge) {
    const float s = u->s;
#define S(v) ((int)lrintf((v) * s))
    const int cw = S(320);
    u->card = fill(u->root, (u->SW - cw) / 2, u->SH - S(104), cw, S(80), bg);
    frame(u->card, 0, 0, cw, S(80), edge, S(2));
    text(u->card, ft, u->ink, S(14), S(10), "Like & subscribe");
    text(u->card, fs, u->acc, S(14), S(38), "youtube.com/@fr0gzerofpv");
    text(u->card, fs, u->dim, S(14), S(58), "github.com/fr0gzero");
    lv_obj_add_flag(u->card, LV_OBJ_FLAG_HIDDEN);
    const int bw = S(420), bh = S(232);
    u->boot = fill(u->root, (u->SW - bw) / 2, (u->SH - bh) / 2, bw, bh, bg);
    frame(u->boot, 0, 0, bw, bh, edge, S(2));
    u->b_title = text(u->boot, ft, u->ink, S(20), S(14), "");
    u->b_craft = text(u->boot, fs, u->acc, S(20), S(48), "");
    for (int i = 0; i < 4; i++) {
        u->b_l[i] = text(u->boot, fs, u->dim, S(20), S(84 + i * 24), "");
        u->b_v[i] = rtext(u->boot, fs, u->ink, bw, bw - S(20), S(84 + i * 24));
    }
    u->b_motto = text(u->boot, fl, u->dim, S(20), S(196), "Fly it. Break it. Fix it. Send it again.");
    lv_obj_add_flag(u->boot, LV_OBJ_FLAG_HIDDEN);
#undef S
}

static void create_glass(an_t *u, uint8_t fhd, lv_obj_t *parent) {
    const float s = u->s;
#define S(v) ((int)lrintf((v) * s))
    const lv_font_t *fv = fhd ? &fr0g_gl_48 : &fr0g_gl_32, *fb = fhd ? &fr0g_swb_27 : &fr0g_swb_18,
                    *fs = fhd ? &fr0g_swb_20 : &fr0g_swb_13, *ft = fhd ? &fr0g_swb_39 : &fr0g_swb_26,
                    *fl = fhd ? &fr0g_swl_18 : &fr0g_swl_12;
    u->ink = HEX(0xF4F6F8), u->dim = HEX(0x7D8893), u->acc = HEX(0x5FF2FF), u->base = HEX(0x3DFF8A), u->bg = HEX(0x000000),
    u->off = HEX(0x1D2A30);
    u->f_amp = "%d.%d A", u->f_mah = "%d MAH", u->f_lq = "LQ %d", u->f_alt = "%d m", u->f_tim = "%d:%02d", u->f_thr = "%d%%";
    lv_obj_t *L, *Rb, *Lc, *Rc;
    mk_root(u, fhd, parent, &L, &Rb, &Lc, &Rc);
    const int iw = u->IW;
    u->name = text(Lc, fb, u->acc, 0, S(8), "");
    text(Lc, fl, u->dim, 0, S(32), "BATT");
    // battery tape with a 3.2..4.2 V scale
    u->vmode = 1, u->vy0 = S(50), u->vlen = S(210);
    frame(Lc, 0, u->vy0, S(30), u->vlen, u->dim, 1);
    u->vfill = fill(Lc, S(2), u->vy0 + u->vlen - S(2), S(26), 0, u->base);
    for (int i = 0; i <= 10; i++) {
        const int yy = u->vy0 + u->vlen - u->vlen * i / 10;
        fill(Lc, S(30), yy, S(6), 1, u->dim);
        if (i % 2 == 0) {
            char t[8];
            snprintf(t, sizeof(t), "%d.%d", 3 + (2 + i) / 10, (2 + i) % 10);
            text(Lc, fl, u->dim, S(40), yy - S(7), t);
        }
    }
    u->vbox = frame(Lc, 0, S(272), iw, S(44), u->base, S(2));
    u->volt = text(u->vbox, fv, u->base, 0, 0, "");
    lv_obj_align(u->volt, LV_ALIGN_CENTER, 0, 0);
    text(Lc, fl, u->dim, 0, S(320), "V/CELL");
    u->amp = text(Lc, fb, u->ink, 0, S(342), "");
    u->mah = text(Lc, fb, u->ink, 0, S(366), "");
    u->lq = text(Lc, fs, u->acc, 0, S(392), "");
    text(Lc, fl, u->dim, 0, S(420), "LOG");
    for (int i = 0; i < 4; i++) {
        u->log[i] = text(Lc, fs, u->ink, 0, S(436 + i * 18), "");
        u->logv[i] = rtext(Lc, fs, u->dim, iw, iw, S(436 + i * 18));
    }
    mk_gog(u, Lc, S(520), iw, fs, u->acc, u->off);
    mk_sticks(u, Lc, S(590), iw, u->dim, u->acc, false);
    // right
    u->tim = rtext(Rc, ft, u->ink, iw, iw, S(8));
    text(Rc, fl, u->dim, 0, S(46), "THR");
    u->tmode = 1, u->ty0 = S(64), u->tlen = S(150);
    frame(Rc, 0, u->ty0, S(18), u->tlen, u->dim, 1);
    u->tbug = fill(Rc, S(20), 0, S(8), S(8), HEX(0xFF4FD8));
    u->tbugv = text(Rc, fb, HEX(0xFF4FD8), S(30), 0, "");
    u->mot_vertical = 1, u->mot_h = S(150);
    for (int k = 0; k < 4; k++) {
        fill(Rc, S(76 + k * 15), S(64), S(10), S(150), u->off);
        u->mot[k] = fill(Rc, S(76 + k * 15), S(214), S(10), 0, u->acc);
    }
    u->motl = text(Rc, fl, u->dim, S(72), S(218), "");
    text(Rc, fl, u->dim, 0, S(244), "ALT");
    u->alt = text(Rc, ft, u->ink, 0, S(258), "");
    mk_canvas(u, 0, Rc, 0, S(300), iw, iw, AN_GLASS, fhd);
    u->mode = text(Rc, fb, u->ink, 0, S(446), "");
    u->air = rtext(Rc, fb, HEX(0xFF4FD8), iw, iw, S(446));
    u->arm = text(Rc, fs, u->acc, 0, S(472), "");
    mk_overlays(u, ft, fs, fl, u->bg, u->acc);
#undef S
}

static void create_print(an_t *u, uint8_t fhd, lv_obj_t *parent) {
    const float s = u->s;
#define S(v) ((int)lrintf((v) * s))
    const lv_font_t *fv = fhd ? &fr0g_lm_45 : &fr0g_lm_30, *fb = fhd ? &fr0g_lm_27 : &fr0g_lm_18, *fs = fhd ? &fr0g_lm_20 : &fr0g_lm_13;
    u->ink = HEX(0xEAF2FF), u->dim = HEX(0xA9C3E6), u->acc = HEX(0xFFFFFF), u->base = HEX(0xEAF2FF), u->bg = HEX(0x0B3A75),
    u->off = HEX(0x174A85);
    u->f_amp = "I   %d.%d A", u->f_mah = "Q   %d mAh", u->f_lq = "LQ  %d %%", u->f_alt = "%d m", u->f_tim = "%d:%02d", u->f_thr = "%d %%";
    lv_obj_t *L, *Rb, *Lc, *Rc;
    mk_root(u, fhd, parent, &L, &Rb, &Lc, &Rc);
    const int iw = u->IW;
    for (int k = 0; k < 2; k++) {   // drafting sheet: grid and border
        lv_obj_t *P = k ? Rb : L;
        for (int g = S(16); g < u->BAR - S(8); g += S(16))
            fill(P, g, 0, 1, u->SH, u->off);
        for (int g = S(16); g < u->SH; g += S(16))
            fill(P, 0, g, u->BAR - S(8), 1, u->off);
        frame(P, S(5), S(4), u->BAR - S(13), u->SH - S(8), u->ink, 1);
    }
    frame(Lc, 0, S(10), iw, S(46), u->ink, 1);
    fill(Lc, 0, S(33), iw, 1, u->ink);
    u->name = text(Lc, fs, u->ink, S(6), S(14), "");
    text(Lc, fs, u->ink, S(6), S(37), "REV " FR0G_VERSION "  FR0G");
    text(Lc, fs, u->dim, 0, S(66), "CELL");
    u->volt = text(Lc, fv, u->ink, 0, S(80), "");
    u->vmode = 0, u->vy0 = S(124), u->vlen = iw;
    fill(Lc, 0, u->vy0 - S(5), 1, S(16), u->ink);
    fill(Lc, iw - 1, u->vy0 - S(5), 1, S(16), u->ink);
    for (int x = 0; x < iw; x += S(6))
        fill(Lc, x, u->vy0 + S(2), S(3), 1, u->dim);
    u->vfill = fill(Lc, 0, u->vy0, 0, S(6), u->ink);
    text(Lc, fs, u->dim, 0, S(132), "3.2");
    lv_label_set_text(rtext(Lc, fs, u->dim, iw, iw, S(132)), "4.2");
    u->amp = text(Lc, fb, u->ink, 0, S(156), "");
    u->mah = text(Lc, fb, u->ink, 0, S(180), "");
    u->lq = text(Lc, fb, u->ink, 0, S(204), "");
    u->attl[0] = text(Lc, fs, u->dim, 0, S(234), "");
    mk_canvas(u, 0, Lc, 0, S(252), iw, S(64), AN_PRINT, fhd);
    u->attl[1] = text(Lc, fs, u->dim, 0, S(322), "");
    mk_canvas(u, 1, Lc, 0, S(340), iw, S(64), AN_PRINT, fhd);
    text(Lc, fs, u->dim, 0, S(416), "NOTES");
    for (int i = 0; i < 4; i++) {
        u->log[i] = text(Lc, fs, u->ink, 0, S(434 + i * 18), "");
        u->logv[i] = rtext(Lc, fs, u->dim, iw, iw, S(434 + i * 18));
    }
    mk_gog(u, Lc, S(520), iw, fs, u->ink, u->off);
    // right
    text(Rc, fs, u->dim, 0, S(14), "T+");
    u->tim = text(Rc, fv, u->ink, 0, S(28), "");
    text(Rc, fs, u->dim, 0, S(80), "THR");
    u->tmode = 0, u->ty0 = S(98), u->tlen = iw;
    frame(Rc, 0, u->ty0, iw, S(12), u->ink, 1);
    u->tfill = fill(Rc, 0, u->ty0, 0, S(12), u->ink);
    u->thr = rtext(Rc, fb, u->ink, iw, iw, S(114));
    text(Rc, fs, u->dim, 0, S(146), "ALT");
    u->alt = text(Rc, fv, u->ink, 0, S(160), "");
    u->motl = text(Rc, fs, u->dim, 0, S(210), "MOTORS  rpm");
    {   // X frame, motor circles with RPM inside: FL FR / RL RR
        const int cx[4] = {S(34), iw - S(34), S(34), iw - S(34)}, cy[4] = {S(254), S(254), S(320), S(320)}, rr = S(25);
        for (int t = 0; t < 40; t++) {   // two diagonals as dots
            const float f = t / 39.0f;
            fill(Rc, cx[0] + (int)((cx[3] - cx[0]) * f), cy[0] + (int)((cy[3] - cy[0]) * f), 1, 1, u->ink);
            fill(Rc, cx[1] + (int)((cx[2] - cx[1]) * f), cy[1] + (int)((cy[2] - cy[1]) * f), 1, 1, u->ink);
        }
        for (int k = 0; k < 4; k++) {
            lv_obj_t *o = fill(Rc, cx[k] - rr, cy[k] - rr, rr * 2, rr * 2, u->bg);
            lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_border_color(o, u->ink, 0);
            lv_obj_set_style_border_width(o, 1, 0);
            u->motv[k] = text(o, fs, u->ink, 0, 0, "");
            lv_obj_align(u->motv[k], LV_ALIGN_CENTER, 0, 0);
        }
    }
    u->mode = text(Rc, fb, u->ink, 0, S(362), "");
    u->air = rtext(Rc, fb, u->ink, iw, iw, S(362));
    u->arm = text(Rc, fs, u->dim, 0, S(388), "");
    mk_sticks(u, Rc, S(580), iw, u->ink, u->ink, false);
    mk_overlays(u, fb, fs, fs, u->bg, u->ink);
#undef S
}

static void create_nv(an_t *u, uint8_t fhd, lv_obj_t *parent) {
    const float s = u->s;
#define S(v) ((int)lrintf((v) * s))
    const lv_font_t *fv = fhd ? &fr0g_dv_45 : &fr0g_dv_30, *fm = fhd ? &fr0g_dv_24 : &fr0g_dv_16,
                    *fs = fhd ? &fr0g_dv_18 : &fr0g_dv_12;
    u->ink = HEX(0x7DFF8A), u->dim = HEX(0x2F6B36), u->acc = HEX(0x7DFF8A), u->base = HEX(0x7DFF8A), u->bg = HEX(0x020802),
    u->off = HEX(0x0E2410);
    u->f_amp = "%d.%dA", u->f_mah = "%dmAh", u->f_lq = "%d%%", u->f_alt = "%dm", u->f_tim = "T+ %d:%02d", u->f_thr = "%d%%";
    lv_obj_t *L, *Rb, *Lc, *Rc;
    mk_root(u, fhd, parent, &L, &Rb, &Lc, &Rc);
    const int iw = u->IW;
    frame(L, S(5), S(4), u->BAR - S(13), u->SH - S(8), u->dim, 1);
    frame(Rb, S(5), S(4), u->BAR - S(13), u->SH - S(8), u->dim, 1);
    u->name = text(Lc, fm, u->ink, 0, S(12), "");
    text(Lc, fs, u->dim, 0, S(40), "CELL");
    u->volt = text(Lc, fv, u->ink, 0, S(54), "");
    u->vmode = 2, u->nseg = NSEG, u->vy0 = S(98);
    for (int i = 0; i < NSEG; i++)
        u->vseg[i] = fill(Lc, i * iw / NSEG, u->vy0, iw / NSEG - S(2), S(10), u->off);
    text(Lc, fs, u->dim, 0, S(122), "CURR");
    u->amp = text(Lc, fm, u->ink, 0, S(136), "");
    text(Lc, fs, u->dim, 0, S(164), "USED");
    u->mah = text(Lc, fm, u->ink, 0, S(178), "");
    text(Lc, fs, u->dim, 0, S(206), "LINK");
    u->lq = text(Lc, fm, u->ink, 0, S(220), "");
    text(Lc, fs, u->dim, 0, S(254), "LOG");
    for (int i = 0; i < 4; i++) {
        u->log[i] = text(Lc, fs, u->ink, 0, S(272 + i * 18), "");
        u->logv[i] = rtext(Lc, fs, u->dim, iw, iw, S(272 + i * 18));
    }
    text(Lc, fs, u->dim, 0, S(360), "GOGGLE");
    mk_gog(u, Lc, S(378), iw, fs, u->ink, u->off);
    // right
    u->tim = text(Rc, fm, u->ink, 0, S(12), "");
    text(Rc, fs, u->dim, 0, S(44), "THR");
    u->thr = text(Rc, fm, u->ink, 0, S(58), "");
    text(Rc, fs, u->dim, S(72), S(44), "ALT");
    u->alt = text(Rc, fm, u->ink, S(72), S(58), "");
    text(Rc, fs, u->dim, 0, S(92), "STICKS");
    mk_sticks(u, Rc, S(110), iw, u->dim, u->ink, false);
    mk_canvas(u, 0, Rc, 0, S(196), iw, iw, AN_NV, fhd);
    u->attl[0] = text(Rc, fs, u->dim, 0, S(338), "");
    u->mode = text(Rc, fm, u->ink, 0, S(360), "");
    u->air = rtext(Rc, fm, u->ink, iw, iw, S(360));
    u->arm = text(Rc, fs, u->dim, 0, S(384), "");
    u->motl = text(Rc, fs, u->dim, 0, S(410), "");
    u->mot_vertical = 0;
    for (int k = 0; k < 4; k++) {
        fill(Rc, 0, S(428 + k * 10), iw, S(5), u->off);
        u->mot[k] = fill(Rc, 0, S(428 + k * 10), 0, S(5), u->ink);
    }
    mk_overlays(u, fm, fs, fs, u->bg, u->ink);
#undef S
}

void fr0g_an_create(uint8_t fhd, lv_obj_t *parent) {
    for (int t = 0; t < AN_N; t++) {
        an_t *u = &A[t][fhd];
        u->s = fhd ? 1.5f : 1.0f;
        u->SW = fhd ? 1920 : 1280;
        u->SH = fhd ? 1080 : 720;
        u->BAR = (int)lrintf(160 * u->s);
        u->theme = t;
        if (t == AN_GLASS)
            create_glass(u, fhd, parent);
        else if (t == AN_PRINT)
            create_print(u, fhd, parent);
        else
            create_nv(u, fhd, parent);
        lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
        a_created[t][fhd] = true;
    }
}

void fr0g_an_tick(uint32_t ms, int64_t card_t, int theme) {
    for (int t = 0; t < AN_N; t++)
        for (int f = 0; f < 2; f++)
            if (a_created[t][f])
                set_hidden(A[t][f].root, t != theme);
    if (theme < 0 || theme >= AN_N)
        return;

    const bool armed = D.flags & 1, air = D.flags & 32, fr = D.has_fr0g;
    static float roll_s = 0, pitch_s = 0, thr_s = 0, st[4] = {100, 0, 100, 100}, mfull = 20000;
    roll_s += (D.roll / 10.0f - roll_s) * 0.5f;
    pitch_s += (D.pitch / 10.0f - pitch_s) * 0.5f;
    thr_s += (D.thr - thr_s) * 0.3f;
    for (int i = 0; i < 4; i++) {
        st[i] += (D.stk[i] - st[i]) * 0.5f;
        if (D.mot[i] > mfull)
            mfull = D.mot[i];
    }
    static uint32_t a_ms = 0;
    static float l_roll = 999, l_pitch = 999;
    static int l_theme = -1;
    bool a_dirty = theme != l_theme;
    if (ms - a_ms >= 33 && (fabsf(roll_s - l_roll) + fabsf(pitch_s - l_pitch) > 0.3f)) {
        a_dirty = true;
        a_ms = ms;
        l_roll = roll_s;
        l_pitch = pitch_s;
    }
    l_theme = theme;
    // stock FC (no fr0gOS frame): time the flight on the goggle, from the armed flag in the flight-mode text
    static uint32_t arm_t = 0, last_t = 0;
    static int own_tenths = 0;
    if (!fr) {
        if (armed && last_t && ms - last_t < 500)
            arm_t += ms - last_t;
        own_tenths = arm_t / 100;
    }
    last_t = ms;
    const int tenths = fr ? D.tenths : own_tenths;

    const bool flash = (ms / 250) % 2;
    const char *nm = D.name;
    char name[24];
    static const char *TN[AN_N] = {"MK%s", "DWG  MK%s", "%s // ANALOG"};
    if (nm[0] == 'M' && nm[1] == 'K')
        nm += nm[2] == '.' ? 3 : 2;
    snprintf(name, sizeof(name), TN[theme], nm[0] ? nm : (theme == AN_NV ? "FPV" : "?"));
    if (theme == AN_NV && !nm[0])
        snprintf(name, sizeof(name), "ANALOG %s", FG.ch);
    char volt[12], amp[20], mah[20], lq[24], tim[16], thr[12], alt[12], mode[12], al[2][28], gch[8], gbat[16];
    snprintf(volt, sizeof(volt), theme == AN_GLASS ? "%d.%02d" : "%d.%02d V", D.cv / 100, D.cv % 100);
    if (theme == AN_NV)
        snprintf(volt, sizeof(volt), "%d.%02dV", D.cv / 100, D.cv % 100);
    const lv_color_t vcol = fr0g_batt_col(A[theme][0].base, ms);
    const float vf = clampf((D.cv - 320) / 100.0f);
    const int mode_i = (D.flags & 8) ? 1 : (D.flags & 16) ? 2 : 0;
    static const char *MODES[3] = {"ACRO", "ANGLE", "HORIZON"};
    snprintf(mode, sizeof(mode), "%s", MODES[mode_i]);
    float rn, pn;
    norm_att(roll_s, pitch_s, &rn, &pn);
    const int rd = (int)lrintf(fmodf(rn + 540.0f, 360.0f) - 180.0f);
    snprintf(al[0], sizeof(al[0]), theme == AN_NV ? "R%+4d  P%+3d" : "REAR ELEV.  ROLL %d", rd, (int)lrintf(pn));
    snprintf(al[1], sizeof(al[1]), "SIDE ELEV.  PITCH %d", (int)lrintf(fmodf(pitch_s, 360.0f)));
    snprintf(gch, sizeof(gch), "%s", FG.ch);
    snprintf(gbat, sizeof(gbat), "%s", FG.gbat);
    const int sig = FG.arssi < 0 ? -1 : (FG.arssi + 10) / 20;   // 0..5 bars
    const bool cshow = card_t >= 0 && card_t < 8000;

    for (int f = 0; f < 2; f++) {
        if (!a_created[theme][f])
            continue;
        an_t *u = &A[theme][f];
        const float s = u->s;
        snprintf(amp, sizeof(amp), u->f_amp, D.da / 10, D.da % 10);
        snprintf(mah, sizeof(mah), u->f_mah, D.mah);
        if (theme == AN_NV || theme == AN_GLASS) {
            char t2[16] = "";
            if (D.rssi_dbm)
                snprintf(t2, sizeof(t2), " %ddBm", D.rssi_dbm);
            snprintf(lq, sizeof(lq), u->f_lq, D.lq);
            strncat(lq, t2, sizeof(lq) - strlen(lq) - 1);
        } else
            snprintf(lq, sizeof(lq), u->f_lq, D.lq);
        snprintf(tim, sizeof(tim), u->f_tim, tenths / 600, (tenths / 10) % 60);
        if (fr)
            snprintf(thr, sizeof(thr), u->f_thr, (int)lrintf(thr_s));
        else
            snprintf(thr, sizeof(thr), "--");
        if (D.alt_dm > -999999)
            snprintf(alt, sizeof(alt), u->f_alt, D.alt_dm / 10);
        else
            snprintf(alt, sizeof(alt), "--");
        set_txt(u->name, name);
        set_txt(u->volt, volt);
        set_tc(u->volt, vcol);
        if (u->vbox) {
            set_bc(u->vbox, vcol);
            lv_obj_align(u->volt, LV_ALIGN_CENTER, 0, 0);
        }
        if (u->vmode == 0 && u->vfill) {
            const int w = (int)(u->vlen * vf);
            if (lv_obj_get_width(u->vfill) != w)
                lv_obj_set_width(u->vfill, w);
            set_bg(u->vfill, vcol);
        } else if (u->vmode == 1 && u->vfill) {
            const int h = (int)((u->vlen - 4 * s) * vf);
            if (lv_obj_get_height(u->vfill) != h) {
                lv_obj_set_height(u->vfill, h);
                lv_obj_set_y(u->vfill, u->vy0 + u->vlen - (int)(2 * s) - h);
            }
            set_bg(u->vfill, vcol);
        } else if (u->vmode == 2) {
            const int lit = (int)lrintf(u->nseg * clampf((D.cv - 330) / 90.0f));
            for (int i = 0; i < u->nseg; i++)
                set_bg(u->vseg[i], i < lit ? vcol : u->off);
        }
        set_txt(u->amp, amp);
        set_txt(u->mah, mah);
        set_txt(u->lq, lq);
        set_tc(u->lq, D.lq < 70 ? HEX(0xFFD21F) : (theme == AN_GLASS ? u->acc : u->ink));
        for (int i = 0; i < 4; i++) {
            const bool on = i < n_ev && ms - EV[i].born < 30000;
            char e[24];
            if (theme == AN_PRINT)
                snprintf(e, sizeof(e), "%d. %s", i + 1, EV[i].e);
            else if (theme == AN_NV)
                snprintf(e, sizeof(e), "> %s", EV[i].e);
            else
                snprintf(e, sizeof(e), "%s", EV[i].e);
            set_txt(u->log[i], on ? e : "");
            set_txt(u->logv[i], on ? EV[i].v : "");
            set_tc(u->log[i], i == 0 ? u->ink : u->dim);
        }
        set_txt(u->tim, tim);
        set_txt(u->thr, thr);
        if (u->tmode == 0 && u->tfill) {
            const int w = (int)(u->tlen * clampf(thr_s / 100.0f));
            if (lv_obj_get_width(u->tfill) != w)
                lv_obj_set_width(u->tfill, w);
        } else if (u->tmode == 1 && u->tbug) {
            const int y = u->ty0 + (int)(u->tlen * (1 - clampf(thr_s / 100.0f)));
            lv_obj_set_y(u->tbug, y - (int)(4 * s));
            lv_obj_set_y(u->tbugv, y - (int)(10 * s));
            set_txt(u->tbugv, thr);
        }
        set_txt(u->alt, alt);
        // motors: only from the fr0gOS packet
        int mavg = 0;
        for (int k = 0; k < 4; k++)
            mavg += D.mot[k] / 4;
        static const int MORD[4] = {3, 1, 2, 0};   // FL FR RL RR -> Betaflight motors 4 2 3 1
        char ml[24];
        snprintf(ml, sizeof(ml), theme == AN_GLASS ? "x1000 %d" : theme == AN_NV ? "MOT %d.%dk" : "MOTORS  rpm", mavg / 1000, (mavg % 1000) / 100);
        if (theme != AN_PRINT)
            set_txt(u->motl, fr ? ml : "");
        for (int k = 0; k < 4; k++) {
            const int r = D.mot[MORD[k]];
            const bool lag = armed && mavg > 3000 && r < mavg * 85 / 100;
            if (u->mot[k]) {
                set_hidden(u->mot[k], !fr);
                if (u->mot_vertical) {
                    const int h = (int)(u->mot_h * clampf(r / mfull));
                    if (lv_obj_get_height(u->mot[k]) != h) {
                        lv_obj_set_height(u->mot[k], h);
                        lv_obj_set_y(u->mot[k], (int)(214 * s) - h);
                    }
                } else {
                    const int w = (int)(u->IW * clampf(r / mfull));
                    if (lv_obj_get_width(u->mot[k]) != w)
                        lv_obj_set_width(u->mot[k], w);
                }
                set_bg(u->mot[k], lag ? HEX(0xFF2A2A) : (theme == AN_GLASS ? u->acc : u->ink));
            }
            if (u->motv[k]) {
                char t[8];
                snprintf(t, sizeof(t), "%d.%dk", r / 1000, (r % 1000) / 100);
                set_txt(u->motv[k], fr ? t : "--");
                lv_obj_align(u->motv[k], LV_ALIGN_CENTER, 0, 0);
            }
        }
        if (a_dirty) {
            if (theme == AN_GLASS)
                draw_glass(u, roll_s, pitch_s);
            else if (theme == AN_PRINT)
                draw_print(u, roll_s, pitch_s);
            else
                draw_nv(u, roll_s, pitch_s);
        }
        set_txt(u->attl[0], al[0]);
        set_txt(u->attl[1], al[1]);
        set_txt(u->mode, mode);
        set_txt(u->air, air ? "AIR" : "");
        set_txt(u->arm, armed ? "ARMED" : "SAFE");
        set_tc(u->arm, armed ? u->acc : u->dim);
        // sticks
        for (int k = 0; k < 2; k++) {
            set_hidden(u->cur[k], !fr);
            set_hidden(u->stk_box[k], !fr);
            if (!fr || !u->cur[k])
                continue;
            const int in = u->stk_sz - (int)(12 * s), d = lv_obj_get_width(u->cur[k]);
            const int px = u->stk_x[k] + (int)(6 * s) + (int)(st[k * 2] / 199.0f * in);
            const int py = u->stk_y + (int)(6 * s) + (int)((1 - st[k * 2 + 1] / 199.0f) * in);
            lv_obj_set_pos(u->cur[k], px - d / 2, py - d / 2);
        }
        // goggle status
        set_txt(u->gch, gch);
        for (int i = 0; i < 5; i++)
            set_bg(u->gbar[i], sig < 0 ? u->off : i < sig ? (sig <= 1 ? HEX(0xFF3030) : u->ink) : u->off);
        set_txt(u->grec, FG.nosd ? "NO SD" : FG.rec ? (flash ? "REC" : "") : "");
        set_tc(u->grec, FG.nosd ? HEX(0xFFD21F) : HEX(0xFF3030));
        set_txt(u->gbat, gbat);
        set_tc(u->gbat, FG.gbat_low && flash ? HEX(0xFF3030) : u->ink);
        set_txt(u->gclk, FG.clock);
        set_hidden(u->card, !cshow);
        set_hidden(u->boot, !BOOT.show);
        if (BOOT.show) {
            set_txt(u->b_title, BOOT.title);
            set_txt(u->b_craft, BOOT.visible >= 0 ? BOOT.craft : "");
            for (int i = 0; i < 4; i++) {
                const bool on = i < BOOT.n && BOOT.visible > i;
                set_txt(u->b_l[i], on ? BOOT.line[i] : "");
                set_txt(u->b_v[i], on ? BOOT.val[i] : "");
                set_tc(u->b_v[i], BOOT.ok[i] ? u->ink : HEX(0xFFD21F));
            }
            set_hidden(u->b_motto, BOOT.visible <= BOOT.n);
        }
    }
}
