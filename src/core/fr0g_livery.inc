// fr0gOS 6.0 "Livery" - 4-2's side bars from Tom's race-livery mock-up: white bars, royal-blue panels, orange
// flashes and a squared racing italic drawn glyph by glyph from the mock-up (misc/fr0g/livfont.py).
// Included by fr0g_apex.c: Apex still does the data, pops, boot console, session report, card and states; the
// livery covers the two bars (its artwork is opaque, so Apex's own bar content is skipped, not drawn under it).
//
// Everything moves only when it means something:
//   throttle   the orange arrow climbs the blue panel's top edge; the chevrons light at 35 and 70 %
//   G          the readout, and the three slashes after its rule fill (blue, orange past 4 G)
//   motors     each orange slot fills from the bottom with its motor's speed
//   timer      the orange tally is solid while armed, an outline while safe; a white glint crosses the blue on arm
//   cell       the readout climbs with the mock-up's tilt; low cell beats in the orange slashes (heartbeat)
//   links      LQ / VID / FC rules fill with the value; FC goes red past 80 C
//   mode       AIR / ACRO / ANGLE / HORZ / SAFE / CRASH glyph in, the slashes sweep once
//   intro      the bars light up and the readouts cascade in when the HUD appears

LV_FONT_DECLARE(fr0g_lv_xl_s) LV_FONT_DECLARE(fr0g_lv_xl_l) LV_FONT_DECLARE(fr0g_lv_tm_s) LV_FONT_DECLARE(fr0g_lv_tm_l) LV_FONT_DECLARE(fr0g_lv_pc_s) LV_FONT_DECLARE(fr0g_lv_pc_l)
LV_FONT_DECLARE(fr0g_lv_rot_s) LV_FONT_DECLARE(fr0g_lv_rot_l) LV_FONT_DECLARE(fr0g_lv_rv_s) LV_FONT_DECLARE(fr0g_lv_rv_l)
LV_FONT_DECLARE(fr0g_lv_rcl_s) LV_FONT_DECLARE(fr0g_lv_rcl_l) LV_FONT_DECLARE(fr0g_lv_lg_s) LV_FONT_DECLARE(fr0g_lv_lg_l)
LV_FONT_DECLARE(fr0g_lv_md_s) LV_FONT_DECLARE(fr0g_lv_md_l) LV_FONT_DECLARE(fr0g_lv_lab_s) LV_FONT_DECLARE(fr0g_lv_lab_l)
LV_FONT_DECLARE(fr0g_lv_logo_s) LV_FONT_DECLARE(fr0g_lv_logo_l) LV_FONT_DECLARE(fr0g_lv_mode_s) LV_FONT_DECLARE(fr0g_lv_mode_l)
LV_FONT_DECLARE(fr0g_lv_wm_s) LV_FONT_DECLARE(fr0g_lv_wm_l) LV_FONT_DECLARE(fr0g_lv_fpv_s) LV_FONT_DECLARE(fr0g_lv_fpv_l)

#define LV_BLUE lv_color_hex(0x0B0DC4)
#define LV_ORG lv_color_hex(0xFE4401)
#define LV_INK lv_color_hex(0x0D0D10)
#define LV_WHT lv_color_hex(0xFFFFFF)
#define LV_PALE lv_color_hex(0xDADDE8)
#define LV_RED lv_color_hex(0xE4102A)
#define LV_GRN lv_color_hex(0x13A86B)
#define LV_AMB lv_color_hex(0xF2B200)
#define LV_ROT 14.0f   // the CELL readout's climb, degrees

static void lv_opa(lv_obj_t *o, float a) {
    const lv_opa_t v = (lv_opa_t)lrintf(255 * clampf(a));
    if (o && lv_obj_get_style_opa(o, 0) != v)
        lv_obj_set_style_opa(o, v, 0);
}
static void lv_setx(lv_obj_t *o, int x) {
    if (o && lv_obj_get_x(o) != x)
        lv_obj_set_x(o, x);
}
typedef struct {
    bool made;
    float s;
    int bw, sh;
    lv_obj_t *lc, *rc;   // Apex's bar content, hidden under the livery
    lv_img_dsc_t dbg[2];
    lv_color_t *bbuf[2];
    lv_obj_t *bg[2], *glint[2];
    // left
    lv_obj_t *arrow, *chev[2], *thr, *pct, *thr_l, *gv, *gsl[3], *mclip[4], *mfill[4], *logo[4], *mlab[4], *wm;
    // right
    lv_obj_t *tim, *sq, *cl[4], *cv, *cell_l[4], *sl[2], *val[3], *bar[3], *rowl[3], *msl[3], *wm2;
    otxt_t mode;
    // state
    uint32_t t_show, t_arm, t_mode;
    char mode_s[8];
    int pct_x;
    int in_n;
    lv_obj_t *in_o[40];
    int in_dx[40], in_x[40], in_y[40];
} liv_t;
static liv_t LV[2];

// ---- a tiny polygon rasteriser: scanline coverage, 4 sub-rows, exact horizontal coverage
typedef struct {
    lv_color_t *b;
    int w, h;
} lvc_t;
enum { LVP_OVER, LVP_ALPHA };
static void lv_poly(lvc_t *c, const float *pu, int n, float s, float ox, float oy, lv_color_t col, float alpha, int mode) {
    float px[40], py[40], y0 = 1e9f, y1 = -1e9f, x0 = 1e9f, x1 = -1e9f;
    if (n > 40)
        n = 40;
    for (int i = 0; i < n; i++) {
        px[i] = ox + pu[2 * i] * s, py[i] = oy + pu[2 * i + 1] * s;
        y0 = fminf(y0, py[i]), y1 = fmaxf(y1, py[i]), x0 = fminf(x0, px[i]), x1 = fmaxf(x1, px[i]);
    }
    static float cov[512];
    const int ya = y0 < 0 ? 0 : (int)y0, yb = y1 > c->h - 1 ? c->h - 1 : (int)y1;
    const int xa0 = x0 < 0 ? 0 : (int)x0, xb0 = x1 > c->w - 1 ? c->w - 1 : (int)x1;
    if (xb0 < xa0 || c->w > 512)
        return;
    for (int y = ya; y <= yb; y++) {
        for (int x = xa0; x <= xb0; x++)
            cov[x] = 0;
        for (int sub = 0; sub < 4; sub++) {
            const float sy = y + (sub + 0.5f) / 4;
            float xs[40];
            int k = 0;
            for (int i = 0, j = n - 1; i < n; j = i++)
                if ((py[i] <= sy && py[j] > sy) || (py[j] <= sy && py[i] > sy))
                    xs[k++] = px[i] + (sy - py[i]) * (px[j] - px[i]) / (py[j] - py[i]);
            for (int i = 1; i < k; i++)
                for (int j = i; j > 0 && xs[j - 1] > xs[j]; j--) {
                    const float t = xs[j];
                    xs[j] = xs[j - 1], xs[j - 1] = t;
                }
            for (int q = 0; q + 1 < k; q += 2) {
                const float xa = fmaxf((float)xa0, xs[q]), xb = fminf((float)xb0 + 1, xs[q + 1]);
                if (xb <= xa)
                    continue;
                const int ia = (int)xa, ib = (int)xb > xb0 ? xb0 : (int)xb;
                for (int x = ia; x <= ib; x++) {
                    const float o = fminf(xb, x + 1.0f) - fmaxf(xa, (float)x);
                    if (o > 0)
                        cov[x] += o * 0.25f;
                }
            }
        }
        for (int x = xa0; x <= xb0; x++) {
            float a = cov[x] * alpha;
            if (a <= 0.002f)
                continue;
            if (a > 1)
                a = 1;
            lv_color_t *d = &c->b[y * c->w + x];
            if (mode == LVP_OVER) {
                *d = lv_color_mix(col, *d, (uint8_t)(a * 255));
            } else {
                const uint8_t na = (uint8_t)(a * 255), oa = d->ch.alpha;
                *d = col;
                d->ch.alpha = na > oa ? na : oa;
            }
        }
    }
}
static void lv_rect(lvc_t *c, float x0, float y0, float x1, float y1, float s, lv_color_t col, int mode) {
    const float p[8] = {x0, y0, x1, y0, x1, y1, x0, y1};
    lv_poly(c, p, 4, s, 0, 0, col, 1, mode);
}
static void lv_para(lvc_t *c, float x0, float y0, float w, float h, float sl, float s, lv_color_t col, int mode) {
    const float p[8] = {x0 + sl, y0, x0 + sl + w, y0, x0 + w, y0 + h, x0, y0 + h};   // leans right going up
    lv_poly(c, p, 4, s, 0, 0, col, 1, mode);
}
static void lv_disc(lvc_t *c, float cx, float cy, float r, float s, lv_color_t col, int mode) {
    float p[48];
    for (int i = 0; i < 24; i++)
        p[2 * i] = cx + r * cosf(i * 6.2831853f / 24), p[2 * i + 1] = cy + r * sinf(i * 6.2831853f / 24);
    lv_poly(c, p, 24, s, 0, 0, col, 1, mode);
}

// ---- sprites (white with alpha; recoloured per use)
enum { SP_ARROW, SP_CHEV, SP_GSL, SP_MOT, SP_SL1, SP_MSL, SP_GLINT, SP_N };
static lv_color_t *sp_buf[2][SP_N];
static lv_img_dsc_t sp_dsc[2][SP_N];
static void sp_make(int fhd, int k, int w720, int h720, void (*draw)(lvc_t *, float)) {
    const float s = fhd ? 1.5f : 1.0f;
    const int w = (int)ceilf(w720 * s), h = (int)ceilf(h720 * s);
    sp_buf[fhd][k] = malloc((size_t)w * h * sizeof(lv_color_t));
    lvc_t c = {sp_buf[fhd][k], w, h};
    for (int i = 0; i < w * h; i++)
        c.b[i] = lv_color_white(), c.b[i].ch.alpha = 0;
    draw(&c, s);
    dsc_init(&sp_dsc[fhd][k], c.b, w, h);
}
static void d_arrow(lvc_t *c, float s) {   // a nav arrow pointing up the slope
    const float p[] = {33, 1, 2, 17, 15, 19, 20, 34};
    lv_poly(c, p, 4, s, 0, 0, lv_color_white(), 1, LVP_ALPHA);
}
static void d_chev(lvc_t *c, float s) {
    const float p[] = {0, 0, 9, 0, 20, 15, 9, 30, 0, 30, 11, 15};
    lv_poly(c, p, 6, s, 0, 0, lv_color_white(), 1, LVP_ALPHA);
}
static void d_gsl(lvc_t *c, float s) { lv_para(c, 0, 0, 5, 15, 6, s, lv_color_white(), LVP_ALPHA); }
static void d_mot(lvc_t *c, float s) { lv_para(c, 0, 0, 27, 23, 9, s, lv_color_white(), LVP_ALPHA); }
static void d_sl1(lvc_t *c, float s) {   // one of the orange flashes beside the cell readout
    const float p[] = {12, 28, 62, 6, 62, 20, 0, 46};
    lv_poly(c, p, 4, s, 0, 0, lv_color_white(), 1, LVP_ALPHA);
}
static void d_msl(lvc_t *c, float s) { lv_para(c, 0, 0, 8, 26, 10, s, lv_color_white(), LVP_ALPHA); }
static void d_glint(lvc_t *c, float s) {   // a soft diagonal sheen band
    for (int i = 0; i < 12; i++) {
        const float a = 0.05f + 0.05f * (1 - fabsf(i - 5.5f) / 6);
        const float p[] = {0, 40 + i * 4.0f, 160, i * 4.0f, 160, 4 + i * 4.0f, 0, 44 + i * 4.0f};
        lv_poly(c, p, 4, s, 0, 0, lv_color_white(), a * 4, LVP_ALPHA);
    }
}

// ---- the bar artwork (720p units, scaled; laid out from the mock-up at x 0.59, y 0.77 of its pixels)
#define LV_PANEL_L 360.0f   // throttle panel top edge: y at the left, y at the right
#define LV_PANEL_R 244.0f
static void liv_paint_left(lvc_t *c, float s) {
    for (int i = 0; i < c->w * c->h; i++)
        c->b[i] = LV_WHT;
    for (int i = 0; i < 3; i++)   // /// and the twin rules under the logo
        lv_para(c, 7 + i * 9, 185, 5, 15, 7, s, LV_BLUE, LVP_OVER);
    lv_rect(c, 40, 189, 160, 192, s, LV_BLUE, LVP_OVER);
    lv_rect(c, 30, 198, 160, 200, s, LV_BLUE, LVP_OVER);
    for (int r = 0; r < 2; r++)   // the orange chequer
        for (int k = 0; k < 6; k++)
            if ((k + r) % 2 == 0)
                lv_para(c, 8 + k * 11 + (1 - r) * 5.5f, 218 + r * 14, 11, 14, 5.5f, s, LV_ORG, LVP_OVER);
    lv_rect(c, 84, 224, 156, 227, s, LV_BLUE, LVP_OVER);
    lv_rect(c, 78, 236, 152, 239, s, LV_BLUE, LVP_OVER);
    {   // the throttle panel
        const float p[] = {0, LV_PANEL_L, 160, LV_PANEL_R, 160, 460, 138, 498, 0, 515};
        lv_poly(c, p, 5, s, 0, 0, LV_BLUE, 1, LVP_OVER);
    }
    // G rule with its lead-in slash
    lv_para(c, 6, 564, 3.5f, 13, 5, s, LV_BLUE, LVP_OVER);
    lv_rect(c, 15, 568, 121, 571, s, LV_BLUE, LVP_OVER);
    for (int k = 0; k < 4; k++)   // empty motor slots
        lv_para(c, 6 + k * 36, 609, 27, 23, 9, s, LV_PALE, LVP_OVER);
    lv_rect(c, 6, 649, 154, 651, s, LV_BLUE, LVP_OVER);
    for (int i = 0; i < 3; i++)
        lv_para(c, 86 + i * 6, 674, 3, 13, 5, s, LV_BLUE, LVP_OVER);
    // play and code marks
    lv_disc(c, 120, 680, 10, s, lv_color_hex(0xE3242B), LVP_OVER);
    {
        const float p[] = {116.5f, 674.5f, 116.5f, 685.5f, 125.5f, 680};
        lv_poly(c, p, 3, s, 0, 0, LV_WHT, 1, LVP_OVER);
    }
    lv_disc(c, 145, 680, 10, s, LV_INK, LVP_OVER);
    {
        const float a[] = {143, 675, 144.6f, 676.2f, 140.4f, 680, 144.6f, 683.8f, 143, 685, 137.6f, 680};
        const float b[] = {147, 675, 152.4f, 680, 147, 685, 145.4f, 683.8f, 149.6f, 680, 145.4f, 676.2f};
        lv_poly(c, a, 6, s, 0, 0, LV_WHT, 1, LVP_OVER), lv_poly(c, b, 6, s, 0, 0, LV_WHT, 1, LVP_OVER);
    }
    lv_rect(c, 6, 704, 154, 706, s, LV_BLUE, LVP_OVER);
}
static void liv_paint_right(lvc_t *c, float s) {
    for (int i = 0; i < c->w * c->h; i++)
        c->b[i] = LV_WHT;
    for (int i = 0; i < 3; i++)
        lv_para(c, 12 + i * 11, 12, 6, 18, 8, s, LV_BLUE, LVP_OVER);
    {
        const float a[] = {18, 37, 160, 37, 160, 118, 0, 168, 0, 58};          // the timer panel
        const float b[] = {0, 186, 100, 150, 74, 184, 0, 210};                  // the blade under it
        const float w[] = {0, 330, 96, 296, 62, 334, 0, 354};                   // the band under the readout
        const float z[] = {0, 366, 40, 356, 20, 440, 36, 436, 22, 552, 158, 540, 158, 556, 0, 662};   // the bolt
        lv_poly(c, a, 5, s, 0, 0, LV_BLUE, 1, LVP_OVER), lv_poly(c, b, 4, s, 0, 0, LV_BLUE, 1, LVP_OVER);
        lv_poly(c, w, 4, s, 0, 0, LV_BLUE, 1, LVP_OVER), lv_poly(c, z, 8, s, 0, 0, LV_BLUE, 1, LVP_OVER);
    }
    for (int i = 0; i < 3; i++) {   // the three rows' tracks and lead-in slashes
        const float y = 405 + i * 62;
        lv_rect(c, 68, y, 150, y + 2.5f, s, LV_PALE, LVP_OVER);
        lv_para(c, 54, y + 3, 4, 14, 6, s, LV_BLUE, LVP_OVER);
    }
}

// labels with room round them for the italic's overhang: LVGL clips glyphs to the label's content box, so the
// box is made wide (text stays left-aligned; right-aligned readouts are placed by their measured width)
static lv_obj_t *lv_lab(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int base, const char *t, int pad) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_obj_set_style_pad_all(l, pad, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_label_set_text(l, t);
    lv_obj_set_width(l, 2 * pad + 380);
    lv_obj_set_pos(l, x - pad, by(f, base) - pad);
    return l;
}
// a word laid along the CELL readout's climb, one glyph per label
static float lv_rot_str(lv_obj_t **ls, int n, const lv_font_t *f, float x0, float y0, const char *str, int pad, lv_color_t c, float opa) {
    const float a = LV_ROT * 0.0174533f, ca = cosf(a), sa = sinf(a);
    float pen = 0;
    for (int i = 0; i < n; i++) {
        const char ch = *str ? *str++ : 0;
        char t[2] = {ch, 0};
        set_txt(ls[i], t);
        set_pos(ls[i], (int)lrintf(x0 + pen * ca) - pad, by(f, (int)lrintf(y0 - pen * sa)) - pad);
        set_tc(ls[i], c);
        lv_opa(ls[i], opa);
        if (ch)
            pen += lv_font_get_glyph_width(f, (uint8_t)ch, 0) + lv_obj_get_style_text_letter_space(ls[i], 0);
    }
    return pen;
}
static void liv_in(liv_t *v, lv_obj_t *o, int dx) {   // register for the intro cascade
    if (v->in_n >= 40)
        return;
    v->in_o[v->in_n] = o, v->in_dx[v->in_n] = dx;
    v->in_x[v->in_n] = lv_obj_get_style_x(o, 0), v->in_y[v->in_n] = lv_obj_get_style_y(o, 0);
    v->in_n++;
}

static void liv_make(int fhd, ax_t *u, lv_obj_t *L, lv_obj_t *Rb, lv_obj_t *lc, lv_obj_t *rc) {
    liv_t *v = &LV[fhd];
    const float s = u->s;
    v->s = s, v->bw = u->BAR, v->sh = u->SH, v->lc = lc, v->rc = rc;
    const bool F = fhd;
#define S(x) ((int)lrintf((x) * s))
#define LF(n) (F ? &fr0g_lv_##n##_l : &fr0g_lv_##n##_s)
    for (int side = 0; side < 2; side++) {   // the artwork
        v->bbuf[side] = malloc((size_t)u->BAR * u->SH * sizeof(lv_color_t));
        lvc_t c = {v->bbuf[side], u->BAR, u->SH};
        if (side == 0)
            liv_paint_left(&c, s);
        else
            liv_paint_right(&c, s);
        lv_img_dsc_t *d = &v->dbg[side];
        memset(d, 0, sizeof(*d));
        d->header.cf = LV_IMG_CF_TRUE_COLOR, d->header.w = u->BAR, d->header.h = u->SH;
        d->data_size = (uint32_t)u->BAR * u->SH * sizeof(lv_color_t), d->data = (const uint8_t *)v->bbuf[side];
        v->bg[side] = mkimg(side ? Rb : L, d, 0, 0, u->BAR, u->SH);
    }
    static bool sp_done[2];
    if (!sp_done[fhd]) {
        sp_make(fhd, SP_ARROW, 35, 36, d_arrow), sp_make(fhd, SP_CHEV, 21, 31, d_chev), sp_make(fhd, SP_GSL, 12, 15, d_gsl);
        sp_make(fhd, SP_MOT, 37, 23, d_mot), sp_make(fhd, SP_SL1, 63, 47, d_sl1), sp_make(fhd, SP_MSL, 19, 26, d_msl);
        sp_make(fhd, SP_GLINT, 160, 90, d_glint);
        sp_done[fhd] = true;
    }
    const int P = S(10), PR = S(28);
    for (int side = 0; side < 2; side++) {
        v->glint[side] = mkimg(side ? Rb : L, &sp_dsc[fhd][SP_GLINT], 0, -S(90), S(160), S(90));
        set_hidden(v->glint[side], true);
    }
    // ---- left
    v->logo[0] = lv_lab(L, LF(logo), LV_BLUE, S(12), S(56), "FROG", P);
    v->logo[1] = lv_lab(L, LF(logo), LV_BLUE, S(6), S(110), "ZER", P);
    v->logo[2] = lv_lab(L, LF(logo), LV_ORG, S(6) + tw(LF(logo), "ZER"), S(110), "O", P);
    v->logo[3] = lv_lab(L, LF(fpv), LV_ORG, S(2), S(170), "FPV", P);
    for (int i = 0; i < 4; i++)
        liv_in(v, v->logo[i], -S(18));
    v->arrow = mkimg(L, &sp_dsc[fhd][SP_ARROW], 0, 0, S(35), S(36));
    lv_obj_set_style_img_recolor_opa(v->arrow, 255, 0), lv_obj_set_style_img_recolor(v->arrow, LV_ORG, 0);
    for (int i = 0; i < 2; i++)
        v->chev[i] = mkimg(L, &sp_dsc[fhd][SP_CHEV], S(92 + i * 22), S(322), S(21), S(31));
    v->thr = lv_lab(L, LF(xl), LV_WHT, S(6), S(460), "", P);
    v->pct = lv_lab(L, LF(pc), LV_WHT, S(110), S(434), "%", P);
    v->thr_l = lv_lab(L, LF(lab), LV_WHT, S(14), S(490), "THROTTLE", P);
    liv_in(v, v->thr, -S(20)), liv_in(v, v->pct, -S(20)), liv_in(v, v->thr_l, -S(20));
    v->gv = lv_lab(L, LF(lg), LV_INK, S(26), S(551), "1.0 G", P);
    liv_in(v, v->gv, -S(16));
    for (int i = 0; i < 3; i++) {
        v->gsl[i] = mkimg(L, &sp_dsc[fhd][SP_GSL], S(126 + i * 10), S(558), S(12), S(15));
        lv_obj_set_style_img_recolor_opa(v->gsl[i], 255, 0), lv_obj_set_style_img_recolor(v->gsl[i], LV_PALE, 0);
    }
    for (int k = 0; k < 4; k++) {
        char t[4] = {'M', (char)('1' + k), 0, 0};
        v->mlab[k] = lv_lab(L, LF(lab), LV_INK, S(16 + k * 36), S(600), t, P);
        liv_in(v, v->mlab[k], -S(10));
        v->mclip[k] = box(L);
        lv_obj_set_pos(v->mclip[k], S(6 + k * 36), S(609)), lv_obj_set_size(v->mclip[k], S(37), S(23));
        v->mfill[k] = mkimg(v->mclip[k], &sp_dsc[fhd][SP_MOT], 0, 0, S(37), S(23));
        lv_obj_clear_flag(v->mfill[k], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_img_recolor_opa(v->mfill[k], 255, 0), lv_obj_set_style_img_recolor(v->mfill[k], LV_ORG, 0);
    }
    v->wm = lv_lab(L, LF(wm), LV_BLUE, S(7), S(688), "fr0g", P);
    v->wm2 = lv_lab(L, LF(wm), LV_ORG, S(7) + tw(LF(wm), "fr0g"), S(688), "OS", P);
    liv_in(v, v->wm, -S(10)), liv_in(v, v->wm2, -S(10));
    // ---- right
    v->sq = mkrect(Rb, S(132), S(10), S(18), S(18), LV_ORG, 0);
    lv_obj_set_style_border_color(v->sq, LV_ORG, 0), lv_obj_set_style_border_width(v->sq, S(2.5f) < 2 ? 2 : S(2.5f), 0);
    v->tim = lv_lab(Rb, LF(tm), LV_WHT, S(14), S(107), "0:00", P);
    liv_in(v, v->tim, S(20));
    for (int i = 0; i < 4; i++)
        v->cell_l[i] = lv_lab(Rb, LF(rcl), LV_INK, 0, 0, "", PR);
    lv_rot_str(v->cell_l, 4, LF(rcl), S(26), S(228), "CELL", PR, LV_INK, 0);
    for (int i = 0; i < 4; i++)
        v->cl[i] = lv_lab(Rb, LF(rot), LV_INK, 0, 0, "", PR);
    v->cv = lv_lab(Rb, LF(rv), LV_INK, 0, 0, "V", PR);
    v->sl[0] = mkimg(Rb, &sp_dsc[fhd][SP_SL1], S(101), S(270), S(63), S(47));
    v->sl[1] = mkimg(Rb, &sp_dsc[fhd][SP_SL1], S(89), S(292), S(63), S(47));
    for (int i = 0; i < 2; i++)
        lv_obj_set_style_img_recolor_opa(v->sl[i], 255, 0), lv_obj_set_style_img_recolor(v->sl[i], LV_ORG, 0), liv_in(v, v->sl[i], S(24));
    static const char *RL[3] = {"LQ", "VID", "FC"};
    for (int i = 0; i < 3; i++) {
        v->rowl[i] = lv_lab(Rb, LF(lab), LV_INK, S(i == 0 ? 62 : i == 1 ? 46 : 42), S(393 + i * 62), RL[i], P);
        v->val[i] = lv_lab(Rb, LF(md), LV_INK, S(100), S(395 + i * 62), "--", P);
        v->bar[i] = fill(Rb, S(68), S(405 + i * 62), 1, S(2.5f) < 2 ? 2 : S(2.5f), LV_BLUE);
        liv_in(v, v->rowl[i], S(12));
    }
    ot_make(&v->mode, Rb, LF(mode), LV_INK, S(16) - P, by(LF(mode), S(699)) - P, 0);
    lv_obj_set_style_pad_all(v->mode.l, P, 0);
    ot_mode(&v->mode, OT_DECODE, LV_INK);
    for (int i = 0; i < 3; i++) {
        v->msl[i] = mkimg(Rb, &sp_dsc[fhd][SP_MSL], S(104 + i * 16), S(673), S(19), S(26));
        lv_obj_set_style_img_recolor_opa(v->msl[i], 255, 0), lv_obj_set_style_img_recolor(v->msl[i], LV_ORG, 0);
    }
    v->made = true;
#undef LF
#undef S
}

typedef struct {
    bool on, armed, crash, air, bt_on, rc;
    float thr, g, mot[4];
    const char *tim, *cell, *mode;
    int lq, vlq, temp;
    float beat, beat_k;   // low-cell heartbeat: pulse 0..1, presence 0..1
    bool hide_apex;       // another skin owns the bars (5-1's Arcade)
} liv_in_t;

static void liv_tick(int fhd, ax_t *u, uint32_t ms, const liv_in_t *in) {
    liv_t *v = &LV[fhd];
    if (!v->made)
        return;
    const float s = v->s;
    const bool on = in->on;
    set_hidden(v->bg[0], !on), set_hidden(v->bg[1], !on);
    set_hidden(v->lc, on || in->hide_apex), set_hidden(v->rc, on || in->hide_apex);
    set_hidden(u->cg, on || in->hide_apex);
    lv_obj_t *own[] = {v->arrow, v->chev[0], v->chev[1], v->thr, v->pct, v->thr_l, v->gv, v->gsl[0], v->gsl[1], v->gsl[2], v->wm, v->wm2,
                       v->tim, v->sq, v->cell_l[0], v->cell_l[1], v->cell_l[2], v->cell_l[3], v->cl[0], v->cl[1], v->cl[2], v->cl[3], v->cv, v->sl[0], v->sl[1], v->msl[0], v->msl[1],
                       v->msl[2], v->logo[0], v->logo[1], v->logo[2], v->logo[3]};
    for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); i++)
        set_hidden(own[i], !on);
    for (int i = 0; i < 4; i++)
        set_hidden(v->mclip[i], !on), set_hidden(v->mlab[i], !on);
    for (int i = 0; i < 3; i++)
        set_hidden(v->val[i], !on), set_hidden(v->bar[i], !on), set_hidden(v->rowl[i], !on);
    if (!on) {
        ot_hide(&v->mode, true), set_hidden(v->glint[0], true), set_hidden(v->glint[1], true);
        v->t_show = 0;
        return;
    }
    if (!v->t_show)
        v->t_show = ms | 1;
    const float ti = (float)(ms - v->t_show);
    // intro: the bars light up, then the readouts cascade in from their edges
    {
        const float kb = expo_out(ti / 320.0f);
        set_opa_img(v->bg[0], kb), set_opa_img(v->bg[1], kb);
        for (int i = 0; i < v->in_n; i++) {
            const float k = expo_out((ti - 140 - i * 22) / 260.0f);
            lv_obj_t *o = v->in_o[i];
            lv_opa(o, k);
            const int hx = o == v->pct && v->pct_x ? v->pct_x : v->in_x[i];
            const int x = hx + (int)lrintf(v->in_dx[i] * (1 - k));
            if (lv_obj_get_x(o) != x)
                lv_obj_set_x(o, x);
        }
    }
    const float kin = expo_out((ti - 260) / 300.0f);   // dynamic marks follow the cascade
    const int P = (int)lrintf(8 * s);
    char b[16];

    // ---- throttle: the arrow climbs the panel's top edge, chevrons light at 35 and 70 %
    {
        const float t = clampf(in->thr / 100.0f);
        const float ax = 4 + t * 118, ay = LV_PANEL_L - (ax + 12) * ((LV_PANEL_L - LV_PANEL_R) / 160) + 2;
        set_pos(v->arrow, (int)lrintf(ax * s), (int)lrintf(ay * s));
        set_opa_img(v->arrow, kin);
        for (int i = 0; i < 2; i++) {
            const float th = i ? 70 : 35;
            set_opa_img(v->chev[i], kin * (in->thr >= th ? 1 : 0.28f));
        }
        const int tv = (int)lrintf(in->thr < 0 ? 0 : in->thr > 100 ? 100 : in->thr);
        snprintf(b, sizeof(b), "%d", tv);
        if (set_txt(v->thr, b)) {
            lv_obj_update_layout(v->thr);
            set_hidden(v->pct, tv >= 100);
            const int ls = tv >= 100 ? -(int)lrintf(7 * s) : 0;
            if (lv_obj_get_style_text_letter_space(v->thr, 0) != ls)
                lv_obj_set_style_text_letter_space(v->thr, ls, 0);
            const lv_font_t *fx = fhd ? &fr0g_lv_xl_l : &fr0g_lv_xl_s;
            v->pct_x = (int)lrintf(6 * s) + tw(fx, b) + ls * ((int)strlen(b) - 1) + (int)lrintf(13 * s) - P;
        }
    }
    // ---- G
    {
        const int g10 = (int)lrintf(in->g * 10);
        snprintf(b, sizeof(b), "%d.%d G", g10 / 10, g10 % 10);
        set_txt(v->gv, b);
        const int lit = in->g < 1.5f ? 0 : in->g < 2.5f ? 1 : in->g < 3.5f ? 2 : 3;
        for (int i = 0; i < 3; i++) {
            const lv_color_t c = i < lit ? (in->g >= 4 ? LV_ORG : LV_BLUE) : LV_PALE;
            if (lv_obj_get_style_img_recolor(v->gsl[i], 0).full != c.full)
                lv_obj_set_style_img_recolor(v->gsl[i], c, 0);
            set_opa_img(v->gsl[i], kin);
        }
    }
    // ---- motors: each slot fills from the bottom
    for (int k = 0; k < 4; k++) {
        const int H = (int)lrintf(23 * s);
        const int h = (int)lrintf(H * clampf(in->mot[k]) * kin);
        set_hidden(v->mclip[k], h <= 0);
        if (h > 0) {
            lv_obj_set_y(v->mclip[k], (int)lrintf(632 * s) - h), lv_obj_set_height(v->mclip[k], h);
            lv_obj_set_y(v->mfill[k], h - H);
        }
    }
    // ---- timer + tally
    {
        const lv_font_t *fx = fhd ? &fr0g_lv_tm_l : &fr0g_lv_tm_s, *fl = fhd ? &fr0g_lv_lg_l : &fr0g_lv_lg_s;
        const bool lng = strlen(in->tim) > 4;
        if (lv_obj_get_style_text_font(v->tim, 0) != (lng ? fl : fx)) {
            lv_obj_set_style_text_font(v->tim, lng ? fl : fx, 0);
            lv_obj_set_y(v->tim, by(lng ? fl : fx, (int)lrintf((lng ? 92 : 107) * s)) - P);
        }
        set_txt(v->tim, in->tim);
        if (in->armed && !v->t_arm)
            v->t_arm = ms | 1;
        if (!in->armed)
            v->t_arm = 0;
        const uint32_t sa = v->t_arm ? ms - v->t_arm : 99999;
        const bool flash = sa < 90 || (sa >= 180 && sa < 270);
        set_opa_border(v->sq, kin);
        set_opa_bg(v->sq, (in->armed && !flash ? 1 : 0) * kin);
        // the glint: a sheen crosses the blue as it arms
        for (int i = 0; i < 2; i++) {
            const bool g = sa < 520;
            set_hidden(v->glint[i], !g);
            if (g)
                set_y(v->glint[i], (int)lrintf((-90 + (v->sh / s + 90) * ease_io(sa / 520.0f)) * s));
        }
    }
    // ---- cell: the readout climbs to the right; low cell beats in the slashes
    {
        const float a = LV_ROT * 0.0174533f, ca = cosf(a), sa = sinf(a);
        const lv_font_t *f = fhd ? &fr0g_lv_rot_l : &fr0g_lv_rot_s, *fv = fhd ? &fr0g_lv_rv_l : &fr0g_lv_rv_s;
        const float x0 = 14 * s, y0 = 308 * s;
        const int PR = (int)lrintf(28 * s);
        const lv_color_t ic = in->beat_k > 0.01f && in->beat > 0.3f ? lv_color_mix(LV_RED, LV_INK, (uint8_t)(255 * clampf((in->beat - 0.3f) / 0.4f) * in->beat_k)) : LV_INK;
        float pen = lv_rot_str(v->cl, 4, f, x0, y0, in->cell, PR, ic, kin);
        lv_rot_str(v->cell_l, 4, fhd ? &fr0g_lv_rcl_l : &fr0g_lv_rcl_s, 26 * s, 228 * s, "CELL", PR, LV_INK, kin);
        pen += 15 * s;
        const float rise = 30 * s;   // the unit sits up off the baseline
        set_pos(v->cv, (int)lrintf(x0 + pen * ca - rise * sa) - PR, by(fv, (int)lrintf(y0 - pen * sa - rise * ca)) - PR);
        set_tc(v->cv, ic);
        lv_opa(v->cv, kin);
        const lv_color_t sc = in->beat_k > 0.01f ? lv_color_mix(LV_RED, LV_ORG, (uint8_t)(255 * in->beat_k)) : LV_ORG;
        for (int i = 0; i < 2; i++) {
            if (lv_obj_get_style_img_recolor(v->sl[i], 0).full != sc.full)
                lv_obj_set_style_img_recolor(v->sl[i], sc, 0);
            const float pulse = in->beat_k > 0.01f ? 0.35f + 0.65f * clampf(in->beat * (i ? 0.8f : 1)) : 1;
            set_opa_img(v->sl[i], 1 - in->beat_k + in->beat_k * pulse);
        }
    }
    // ---- link rows: values with rules that fill
    {
        const char *vs[3];
        char q[3][12];
        float fr[3];
        snprintf(q[0], 12, "%d", in->lq), fr[0] = clampf(in->lq / 100.0f);
        if (in->vlq >= 0)
            snprintf(q[1], 12, "%d/8", in->vlq), fr[1] = clampf(in->vlq / 8.0f);
        else
            snprintf(q[1], 12, "--"), fr[1] = 0;
        if (in->temp >= 0)
            snprintf(q[2], 12, "%d°C", in->temp), fr[2] = clampf(in->temp / 100.0f);
        else
            snprintf(q[2], 12, "--"), fr[2] = 0;
        for (int i = 0; i < 3; i++) {
            vs[i] = q[i];
            if (set_txt(v->val[i], vs[i]))
                lv_setx(v->val[i], (int)lrintf(143 * s) - tw(fhd ? &fr0g_lv_md_l : &fr0g_lv_md_s, vs[i]) - P);
            lv_opa(v->val[i], kin);
            const int w = (int)lrintf(82 * s * fr[i] * kin);
            set_hidden(v->bar[i], w < 1);
            if (w >= 1)
                lv_obj_set_width(v->bar[i], w);
        }
        const bool hot = in->temp > 80;
        set_tc(v->val[2], hot ? LV_RED : LV_INK);
        set_bg(v->bar[2], hot ? LV_RED : LV_BLUE);
    }
    // ---- mode: glyphs in on change; the slashes sweep once; colour is the state
    {
        const char *m = in->crash ? "CRASH" : !in->armed ? "SAFE" : strcmp(in->mode, "ACRO") ? in->mode : in->air ? "AIR" : "ACRO";
        if (strcmp(m, v->mode_s)) {
            snprintf(v->mode_s, sizeof(v->mode_s), "%s", m);
            ot_set(&v->mode, m);
            v->t_mode = ms | 1;
        }
        ot_hide(&v->mode, false);
        ot_opa(&v->mode, (lv_opa_t)(255 * kin));
        const lv_color_t mc = in->crash ? LV_AMB : !in->armed ? LV_GRN : LV_ORG;
        const float tm = v->t_mode ? (float)(ms - v->t_mode) : 9999;
        for (int i = 0; i < 3; i++) {
            if (lv_obj_get_style_img_recolor(v->msl[i], 0).full != mc.full)
                lv_obj_set_style_img_recolor(v->msl[i], mc, 0);
            const float k = clampf((tm - i * 60) / 140.0f);
            set_opa_img(v->msl[i], kin * (0.25f + 0.75f * ease_out(k)));
            lv_setx(v->msl[i], (int)lrintf((104 + i * 16) * s - (1 - ease_out(k)) * 8 * s));
        }
    }
}
