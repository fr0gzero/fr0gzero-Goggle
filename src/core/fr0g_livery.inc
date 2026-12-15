// fr0gOS 6.2 "Livery / Telemetry" - 4-2's side bars: Tom's white/blue/orange race livery fused with everything that
// made Apex useful (sticks, combat log, G trace, cell trend, draw, link, specs). Laid out from the approved mock-up
// (4-2_Telemetry_FR0GZERO.png) in 720p units. Type is the squared racing italic from misc/fr0g/livfont.py.
// Included by fr0g_apex.c: Apex still does the data, pops, boot console, session report, card and state frames; the
// livery's artwork is opaque, so Apex's own bar content is skipped, not drawn under it.
//
// Motion only means change: the arrow climbs the throttle panel's edge with the throttle, the chevrons light at 35
// and 70 %, the G slashes fill with G, the stick pucks move (with a short fading trail), motor bars and link rules
// fill with their values, low cell beats in the orange flashes, the mode glyphs in and its slashes sweep once, the
// newest log line types in, and a sheen crosses the blue as the quad arms.

LV_FONT_DECLARE(fr0g_lv_xl_s) LV_FONT_DECLARE(fr0g_lv_xl_l) LV_FONT_DECLARE(fr0g_lv_tm_s) LV_FONT_DECLARE(fr0g_lv_tm_l)
LV_FONT_DECLARE(fr0g_lv_pc_s) LV_FONT_DECLARE(fr0g_lv_pc_l) LV_FONT_DECLARE(fr0g_lv_hero_s) LV_FONT_DECLARE(fr0g_lv_hero_l)
LV_FONT_DECLARE(fr0g_lv_pv_s) LV_FONT_DECLARE(fr0g_lv_pv_l)
LV_FONT_DECLARE(fr0g_lv_lg_s) LV_FONT_DECLARE(fr0g_lv_lg_l) LV_FONT_DECLARE(fr0g_lv_md_s) LV_FONT_DECLARE(fr0g_lv_md_l)
LV_FONT_DECLARE(fr0g_lv_sm_s) LV_FONT_DECLARE(fr0g_lv_sm_l) LV_FONT_DECLARE(fr0g_lv_lab_s) LV_FONT_DECLARE(fr0g_lv_lab_l)
LV_FONT_DECLARE(fr0g_lv_labl_s) LV_FONT_DECLARE(fr0g_lv_labl_l) LV_FONT_DECLARE(fr0g_lv_hdl_s) LV_FONT_DECLARE(fr0g_lv_hdl_l)
LV_FONT_DECLARE(fr0g_lv_tiny_s) LV_FONT_DECLARE(fr0g_lv_tiny_l) LV_FONT_DECLARE(fr0g_lv_brand_s) LV_FONT_DECLARE(fr0g_lv_brand_l)
LV_FONT_DECLARE(fr0g_lv_fpv_s) LV_FONT_DECLARE(fr0g_lv_fpv_l) LV_FONT_DECLARE(fr0g_lv_mode_s) LV_FONT_DECLARE(fr0g_lv_mode_l)

#define LV_BLUE lv_color_hex(0x0B0DC4)
#define LV_ORG lv_color_hex(0xFE4401)
#define LV_INK lv_color_hex(0x0D0D10)
#define LV_WHT lv_color_hex(0xFFFFFF)
#define LV_PALE lv_color_hex(0xDADDE8)
#define LV_RED lv_color_hex(0xE4102A)
#define LV_GRN lv_color_hex(0x13A86B)
#define LV_AMB lv_color_hex(0xF2B200)
#define LV_GREY lv_color_hex(0x787C8A)
#define LV_WELL lv_color_hex(0xF3F4FA)
#define LV_TRAIL 7

static void lv_opa(lv_obj_t *o, float a) {
    const lv_opa_t v = (lv_opa_t)lrintf(255 * clampf(a));
    if (o && lv_obj_get_style_opa(o, 0) != v)
        lv_obj_set_style_opa(o, v, 0);
}
static void lv_setx(lv_obj_t *o, int x) {
    if (o && lv_obj_get_x(o) != x)
        lv_obj_set_x(o, x);
}
static void lv_setw(lv_obj_t *o, int w) {
    if (o && lv_obj_get_width(o) != w)
        lv_obj_set_width(o, w < 1 ? 1 : w);
}
static void lv_recol(lv_obj_t *o, lv_color_t c) {
    if (o && lv_obj_get_style_img_recolor(o, 0).full != c.full)
        lv_obj_set_style_img_recolor(o, c, 0);
}
typedef struct {
    lv_obj_t *puck, *dot[LV_TRAIL];
    float tx[LV_TRAIL], ty[LV_TRAIL];
    uint32_t last;
    int x, y, n;   // the box, 720 units
} lvstick_t;
typedef struct {
    bool made;
    float s;
    int bw, sh, P;
    lv_obj_t *lc, *rc;   // Apex's bar content, hidden under the livery
    lv_img_dsc_t dbg[2];
    lv_color_t *bbuf[2];
    lv_obj_t *bg[2], *glint[2];
    lv_obj_t *all[200];   // every livery object, for show / hide
    int n_all;
    // left
    lv_obj_t *arrow, *chev[2], *thr, *pct, *gv, *gsl[3], *gpk, *mval[4], *mfill[4], *svl[2];
    lv_obj_t *spec[3], *gog;
    lv_obj_t *gtr;   // G trace canvas
    lv_color_t *gtr_b;
    int gtr_w, gtr_h;
    // right
    lv_obj_t *tim, *ten, *sq, *val[3], *sub[3], *bar[3], *svr[2], *msl[3];
    // 6.4 power cluster: the quad's cell (hero), its draw, charge bar and beat tab; the radio's and goggle's rows
    lv_obj_t *qdraw, *hero, *qfil, *qtab, *pic[2], *plab[2], *pip[2][5], *pv[2], *plow[2], *ptab[2];
    lv_obj_t *lt[4], *lb[4], *le[4], *lval[4];
    lvstick_t st[2];
    otxt_t mode;
    // state
    uint32_t t_show, t_arm, t_mode, gtr_ms;
    char mode_s[8];
    int pct_x, fpv_x;
    int in_n;
    lv_obj_t *in_o[48];
    int in_dx[48], in_x[48];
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


static void lv_seg(lvc_t *c, float x0, float y0, float x1, float y1, float w, lv_color_t col) {   // a line as a quad
    const float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy) + 1e-4f, nx = -dy / l * w / 2, ny = dx / l * w / 2;
    const float p[8] = {x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny};
    lv_poly(c, p, 4, 1, 0, 0, col, 1, LVP_OVER);
}

// ---- sprites (white with alpha; recoloured per use)
enum { SP_ARROW, SP_CHEV, SP_GSL, SP_PIP, SP_MSL, SP_GLINT, SP_PUCK, SP_DOT, SP_BUL, SP_N };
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
    const float p[] = {0, 0, 8.1f, 0, 18, 13.5f, 8.1f, 27, 0, 27, 9.9f, 13.5f};
    lv_poly(c, p, 6, s, 0, 0, lv_color_white(), 1, LVP_ALPHA);
}
static void d_gsl(lvc_t *c, float s) { lv_para(c, 0, 0, 5, 14, 6, s, lv_color_white(), LVP_ALPHA); }
static void d_ppip(lvc_t *c, float s) { lv_para(c, 0, 0, 8, 6, 2.6f, s, lv_color_white(), LVP_ALPHA); }   // 6.4 power pips
static void d_msl(lvc_t *c, float s) { lv_para(c, 0, 0, 8, 26, 10, s, lv_color_white(), LVP_ALPHA); }
static void d_bul(lvc_t *c, float s) { lv_para(c, 0, 0, 3, 11, 4, s, lv_color_white(), LVP_ALPHA); }
static void d_dot(lvc_t *c, float s) { lv_disc(c, 3, 3, 2.2f, s, lv_color_white(), LVP_ALPHA); }
static void d_puck(lvc_t *c, float s) {   // the stick: a white ring round an orange puck (baked colours)
    lv_disc(c, 8, 8, 7.5f, s, lv_color_white(), LVP_ALPHA);
    lv_color_t o = LV_ORG;
    for (int i = 0; i < c->w * c->h; i++)
        if (c->b[i].ch.alpha) {
            const float r = 5.5f * s, cx = 8 * s, cy = 8 * s, x = i % c->w + 0.5f, y = i / c->w + 0.5f;
            const float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
            const float k = clampf(r + 0.5f - d);
            const uint8_t a = c->b[i].ch.alpha;
            c->b[i] = lv_color_mix(o, lv_color_white(), (uint8_t)(255 * k));
            c->b[i].ch.alpha = a;
        }
}
static void d_glint(lvc_t *c, float s) {   // a soft diagonal sheen band
    for (int i = 0; i < 12; i++) {
        const float a = 0.05f + 0.05f * (1 - fabsf(i - 5.5f) / 6);
        const float p[] = {0, 40 + i * 4.0f, 160, i * 4.0f, 160, 4 + i * 4.0f, 0, 44 + i * 4.0f};
        lv_poly(c, p, 4, s, 0, 0, lv_color_white(), a * 4, LVP_ALPHA);
    }
}

// ---- the bar artwork (720p units, scaled)
static void lv_stick_art(lvc_t *c, float s, float x, float y, float n) {
    lv_rect(c, x, y, x + n, y + n, s, LV_WHT, LVP_OVER);
    for (int q = 1; q <= 3; q += 2) {
        lv_rect(c, x + n * q / 4 - 0.5f, y + 4, x + n * q / 4 + 0.5f, y + n - 4, s, LV_PALE, LVP_OVER);
        lv_rect(c, x + 4, y + n * q / 4 - 0.5f, x + n - 4, y + n * q / 4 + 0.5f, s, LV_PALE, LVP_OVER);
    }
    const lv_color_t mid = lv_color_hex(0x969AE6);
    lv_rect(c, x + n / 2 - 0.75f, y + 3, x + n / 2 + 0.75f, y + n - 3, s, mid, LVP_OVER);
    lv_rect(c, x + 3, y + n / 2 - 0.75f, x + n - 3, y + n / 2 + 0.75f, s, mid, LVP_OVER);
    const float w = 2.5f;
    lv_rect(c, x, y, x + n, y + w, s, LV_BLUE, LVP_OVER), lv_rect(c, x, y + n - w, x + n, y + n, s, LV_BLUE, LVP_OVER);
    lv_rect(c, x, y, x + w, y + n, s, LV_BLUE, LVP_OVER), lv_rect(c, x + n - w, y, x + n, y + n, s, LV_BLUE, LVP_OVER);
    for (int k = 0; k < 4; k++) {   // orange corner ticks
        const float cx = k & 1 ? x + n : x, cy = k & 2 ? y + n : y, dx = k & 1 ? -1 : 1, dy = k & 2 ? -1 : 1;
        lv_rect(c, fminf(cx, cx + dx * 12), fminf(cy, cy + dy * 3.5f), fmaxf(cx, cx + dx * 12), fmaxf(cy, cy + dy * 3.5f), s, LV_ORG, LVP_OVER);
        lv_rect(c, fminf(cx, cx + dx * 3.5f), fminf(cy, cy + dy * 12), fmaxf(cx, cx + dx * 3.5f), fmaxf(cy, cy + dy * 12), s, LV_ORG, LVP_OVER);
    }
}
static void liv_paint_left(lvc_t *c, float s, float fx, float sw) {
    for (int i = 0; i < c->w * c->h; i++)
        c->b[i] = LV_WHT;
    // under the mark: /// and the twin rules after FPV
    for (int i = 0; i < 3; i++)
        lv_para(c, fx + i * 8, 43, 4, 13, 6, s, LV_BLUE, LVP_OVER);
    lv_rect(c, fx + 30, 47, 156, 49.5f, s, LV_BLUE, LVP_OVER);
    lv_rect(c, fx + 24, 55, 156, 56.5f, s, LV_BLUE, LVP_OVER);
    // the handles' marks: a play mark for the channel, a code mark for the repo
    lv_disc(c, 15, 74, 8, s, lv_color_hex(0xE3242B), LVP_OVER);
    {
        const float p[] = {12.2f, 69.5f, 12.2f, 78.5f, 19.5f, 74};
        lv_poly(c, p, 3, s, 0, 0, LV_WHT, 1, LVP_OVER);
    }
    lv_disc(c, 15, 95, 8, s, LV_INK, LVP_OVER);
    {
        const float a[] = {13.4f, 90.8f, 14.7f, 91.8f, 11.2f, 95, 14.7f, 98.2f, 13.4f, 99.2f, 8.9f, 95};
        const float b[] = {16.6f, 90.8f, 21.1f, 95, 16.6f, 99.2f, 15.3f, 98.2f, 18.8f, 95, 15.3f, 91.8f};
        lv_poly(c, a, 6, s, 0, 0, LV_WHT, 1, LVP_OVER), lv_poly(c, b, 6, s, 0, 0, LV_WHT, 1, LVP_OVER);
    }
    for (int r = 0; r < 2; r++)   // the orange chequer
        for (int k = 0; k < 5; k++)
            if ((k + r) % 2 == 0)
                lv_para(c, 8 + k * 8 + (1 - r) * 3.6f, 110 + r * 8, 8, 8, 3.6f, s, LV_ORG, LVP_OVER);
    {   // the throttle panel
        const float p[] = {0, 196, 160, 120, 160, 278, 140, 304, 0, 318};
        lv_poly(c, p, 5, s, 0, 0, LV_BLUE, 1, LVP_OVER);
    }
    // G rule with its lead-in slash, the G trace well
    lv_para(c, 5, 366, 3.5f, 13, 5, s, LV_BLUE, LVP_OVER);
    lv_rect(c, 14, 370, 121, 373, s, LV_BLUE, LVP_OVER);
    lv_rect(c, 8, 372 + 4, 152, 420, s, LV_WELL, LVP_OVER);
    // THR / YAW head rule and the stick box
    lv_rect(c, 10 + sw + 4, 451, 154, 453, s, LV_BLUE, LVP_OVER);
    lv_stick_art(c, s, 8, 464, 96);
    for (int k = 0; k < 4; k++) {   // motor tracks
        const float x = 6 + (k % 2) * 78, y = 576 + (k / 2) * 30;
        lv_rect(c, x + 2, y + 18, x + 70, y + 21, s, LV_PALE, LVP_OVER);
    }
    lv_rect(c, 6, 644, 154, 645.5f, s, LV_BLUE, LVP_OVER);
    lv_rect(c, 6, 706, 154, 707.5f, s, LV_BLUE, LVP_OVER);
}
static void liv_paint_right(lvc_t *c, float s, float rw) {
    for (int i = 0; i < c->w * c->h; i++)
        c->b[i] = LV_WHT;
    for (int i = 0; i < 3; i++)
        lv_para(c, 12 + i * 11, 10, 6, 18, 8, s, LV_BLUE, LVP_OVER);
    {
        const float a[] = {18, 30, 160, 30, 160, 80, 0, 108, 0, 51};                    // the timer panel
        const float z[] = {0, 312, 24, 306, 10, 356, 26, 350, 0, 408};                   // the bolt beside the rows
        lv_poly(c, a, 5, s, 0, 0, LV_BLUE, 1, LVP_OVER), lv_poly(c, z, 5, s, 0, 0, LV_BLUE, 1, LVP_OVER);
    }
    lv_rect(c, 12, 187, 152, 190.5f, s, LV_PALE, LVP_OVER);   // 6.4: the quad's charge track under the hero cell
    lv_para(c, 4, 186, 3, 6, 3, s, LV_BLUE, LVP_OVER);
    for (int i = 0; i < 3; i++) {   // the three rows' tracks and lead-in slashes
        const float y = 332 + i * 36 + 6;
        lv_rect(c, 42, y, 150, y + 2.5f, s, LV_PALE, LVP_OVER);
        lv_para(c, 28, y + 2, 4, 12, 5, s, LV_BLUE, LVP_OVER);
    }
    lv_rect(c, 6, 441, 154 - rw - 10, 443, s, LV_BLUE, LVP_OVER);   // ROLL / PITCH head rule
    lv_stick_art(c, s, 56, 454, 96);
    for (int i = 0; i < 3; i++)   // LOG head: rule and orange slashes
        lv_para(c, 120 + i * 10, 563, 5, 13, 6, s, LV_ORG, LVP_OVER);
    lv_rect(c, 44, 567, 116, 569, s, LV_BLUE, LVP_OVER);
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
static int lv_tw(const lv_font_t *f, const char *t, int track) {   // advance width incl. the font's tracking
    int w = 0, n = 0;
    for (; *t; t++, n++)
        w += lv_font_get_glyph_width(f, (uint8_t)*t, 0);
    return w + (n > 1 ? (n - 1) * track : 0);
}
// a right-aligned readout ending at x_right (720 units -> px done by the caller)
static void lv_rset(lv_obj_t *l, const lv_font_t *f, int x_right, int pad, const char *t) {
    if (set_txt(l, t))
        lv_setx(l, x_right - lv_tw(f, t, lv_obj_get_style_text_letter_space(l, 0)) - pad);
}
static lv_obj_t *lv_keep(liv_t *v, lv_obj_t *o) {
    if (v->n_all < (int)(sizeof(v->all) / sizeof(v->all[0])))
        v->all[v->n_all++] = o;
    return o;
}
static void liv_in(liv_t *v, lv_obj_t *o, int dx) {   // register for the intro cascade
    if (v->in_n >= 48)
        return;
    v->in_o[v->in_n] = o, v->in_dx[v->in_n] = dx;
    v->in_x[v->in_n] = lv_obj_get_style_x(o, 0);
    v->in_n++;
}
static lv_obj_t *lv_sprite(liv_t *v, lv_obj_t *p, int fhd, int k, int x, int y, lv_color_t c, bool recol) {
    const lv_img_dsc_t *d = &sp_dsc[fhd][k];
    lv_obj_t *o = mkimg(p, d, x, y, d->header.w, d->header.h);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    if (recol)
        lv_obj_set_style_img_recolor_opa(o, 255, 0), lv_obj_set_style_img_recolor(o, c, 0);
    return lv_keep(v, o);
}
static lv_obj_t *liv_canvas(liv_t *v, lv_obj_t *p, int x, int y, int w, int h, lv_color_t **buf) {
    *buf = malloc((size_t)w * h * sizeof(lv_color_t));
    for (int i = 0; i < w * h; i++)
        (*buf)[i] = LV_WELL;
    lv_obj_t *o = lv_canvas_create(p);
    lv_canvas_set_buffer(o, *buf, w, h, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(o, x, y);
    return lv_keep(v, o);
}

static void liv_make(int fhd, ax_t *u, lv_obj_t *L, lv_obj_t *Rb, lv_obj_t *lc, lv_obj_t *rc) {
    liv_t *v = &LV[fhd];
    const float s = u->s;
    v->s = s, v->bw = u->BAR, v->sh = u->SH, v->lc = lc, v->rc = rc;
    const bool F = fhd;
#define S(x) ((int)lrintf((x) * s))
#define LF(n) (F ? &fr0g_lv_##n##_l : &fr0g_lv_##n##_s)
    const int P = S(10);
    v->P = P;
    const int lt = 0, hlt = 0, tyt = 0, llt = 0;   // tracking is baked into these fonts' advances (livfont --track)
    const float fx = 8 + (lv_tw(LF(fpv), "FPV", 0) / s) + 8;
    const float sw = lv_tw(LF(lab), "THR / YAW", lt) / s, rw = lv_tw(LF(lab), "ROLL / PITCH", lt) / s;
    for (int side = 0; side < 2; side++) {   // the artwork
        v->bbuf[side] = malloc((size_t)u->BAR * u->SH * sizeof(lv_color_t));
        lvc_t c = {v->bbuf[side], u->BAR, u->SH};
        if (side == 0)
            liv_paint_left(&c, s, fx, sw);
        else
            liv_paint_right(&c, s, rw);
        lv_img_dsc_t *d = &v->dbg[side];
        memset(d, 0, sizeof(*d));
        d->header.cf = LV_IMG_CF_TRUE_COLOR, d->header.w = u->BAR, d->header.h = u->SH;
        d->data_size = (uint32_t)u->BAR * u->SH * sizeof(lv_color_t), d->data = (const uint8_t *)v->bbuf[side];
        v->bg[side] = lv_keep(v, mkimg(side ? Rb : L, d, 0, 0, u->BAR, u->SH));
    }
    static bool sp_done[2];
    if (!sp_done[fhd]) {
        sp_make(fhd, SP_ARROW, 35, 36, d_arrow), sp_make(fhd, SP_CHEV, 19, 28, d_chev), sp_make(fhd, SP_GSL, 12, 14, d_gsl);
        sp_make(fhd, SP_PIP, 11, 6, d_ppip), sp_make(fhd, SP_MSL, 19, 26, d_msl), sp_make(fhd, SP_GLINT, 160, 90, d_glint);
        sp_make(fhd, SP_PUCK, 16, 16, d_puck), sp_make(fhd, SP_DOT, 6, 6, d_dot), sp_make(fhd, SP_BUL, 8, 11, d_bul);
        sp_done[fhd] = true;
    }
    for (int side = 0; side < 2; side++) {
        v->glint[side] = mkimg(side ? Rb : L, &sp_dsc[fhd][SP_GLINT], 0, -S(90), S(160), S(90));
        set_hidden(v->glint[side], true);
    }
    lv_obj_t *t;
    // ---- left: the FR0GZERO mark (one word, the zero slashed and orange), FPV, the handles
    {
        int x = S(6);
        static const char *const W[3] = {"FR", "\xC3\x98", "GZERO"};
        for (int i = 0; i < 3; i++) {
            t = lv_keep(v, lv_lab(L, LF(brand), i == 1 ? LV_ORG : LV_BLUE, x, S(32), W[i], P));
            liv_in(v, t, -S(16));
            x += lv_tw(LF(brand), W[i], 0);
        }
        liv_in(v, lv_keep(v, lv_lab(L, LF(fpv), LV_ORG, S(8), S(56), "FPV", P)), -S(16));
        t = lv_keep(v, lv_lab(L, LF(hdl), LV_INK, S(29), S(79), "FR\xC3\x98GZEROFPV", P));
        lv_obj_set_style_text_letter_space(t, hlt, 0), liv_in(v, t, -S(12));
        t = lv_keep(v, lv_lab(L, LF(hdl), LV_INK, S(29), S(100), "FR\xC3\x98GZERO", P));
        lv_obj_set_style_text_letter_space(t, hlt, 0), liv_in(v, t, -S(12));
    }
    // throttle
    v->arrow = lv_sprite(v, L, fhd, SP_ARROW, 0, 0, LV_ORG, true);
    for (int i = 0; i < 2; i++)
        v->chev[i] = lv_sprite(v, L, fhd, SP_CHEV, S(104 + i * 21), S(182), LV_WHT, true);
    v->thr = lv_keep(v, lv_lab(L, LF(xl), LV_WHT, S(6), S(266), "", P));
    v->pct = lv_keep(v, lv_lab(L, LF(pc), LV_WHT, S(70), S(251), "%", P));
    t = lv_keep(v, lv_lab(L, LF(lab), LV_WHT, S(14), S(292), "THROTTLE", P));
    lv_obj_set_style_text_letter_space(t, lt, 0);
    liv_in(v, v->thr, -S(20)), liv_in(v, v->pct, -S(20)), liv_in(v, t, -S(20));
    // G, peak, trace
    v->gv = lv_keep(v, lv_lab(L, LF(lg), LV_INK, S(12), S(356), "1.0 G", P));
    liv_in(v, v->gv, -S(16));
    for (int i = 0; i < 3; i++)
        v->gsl[i] = lv_sprite(v, L, fhd, SP_GSL, S(126 + i * 10), S(360), LV_PALE, true);
    t = lv_keep(v, lv_lab(L, LF(lab), LV_GREY, 0, S(341), "PK", P));
    lv_obj_set_x(t, S(150) - lv_tw(LF(lab), "PK", 0) - P);
    v->gpk = lv_keep(v, lv_lab(L, LF(sm), LV_BLUE, S(110), S(358), "", P));
    v->gtr_w = S(144), v->gtr_h = S(44);
    v->gtr = liv_canvas(v, L, S(8), S(376), v->gtr_w, v->gtr_h, &v->gtr_b);
    t = lv_keep(v, lv_lab(L, LF(tiny), LV_GREY, 0, S(434), "G TRACE  6S", P));
    lv_obj_set_style_text_letter_space(t, tyt, 0), lv_obj_set_x(t, S(150) - lv_tw(LF(tiny), "G TRACE  6S", tyt) - P);
    // THR / YAW stick
    t = lv_keep(v, lv_lab(L, LF(lab), LV_INK, S(8), S(456), "THR / YAW", P));
    lv_obj_set_style_text_letter_space(t, lt, 0);
    static const char *const SL[2][2] = {{"THR", "YAW"}, {"ROL", "PIT"}};
    for (int i = 0; i < 2; i++) {
        t = lv_keep(v, lv_lab(L, LF(lab), LV_GREY, S(112), S(476 + i * 48), SL[0][i], P));
        lv_obj_set_style_text_letter_space(t, lt, 0);
        v->svl[i] = lv_keep(v, lv_lab(L, LF(md), LV_INK, S(112), S(500 + i * 48), "", P));
    }
    // motors, kRPM
    for (int k = 0; k < 4; k++) {
        const int x = 6 + (k % 2) * 78, y = 576 + (k / 2) * 30;
        char m[4] = {'M', (char)('1' + k), 0, 0};
        t = lv_keep(v, lv_lab(L, LF(tiny), LV_GREY, S(x + 2), S(y + 12), m, P));
        lv_obj_set_style_text_letter_space(t, tyt, 0);
        v->mval[k] = lv_keep(v, lv_lab(L, LF(sm), LV_INK, S(x + 20), S(y + 13), "", P));
        v->mfill[k] = lv_keep(v, fill(L, S(x + 2), S(y + 18), 1, S(3), LV_ORG));
    }
    // specs + goggle
    v->spec[0] = lv_keep(v, lv_lab(L, LF(hdl), LV_INK, S(8), S(662), "", P));
    lv_obj_set_style_text_letter_space(v->spec[0], hlt, 0);
    v->spec[1] = lv_keep(v, lv_lab(L, LF(tiny), LV_GREY, S(8), S(678), "", P));
    v->spec[2] = lv_keep(v, lv_lab(L, LF(tiny), LV_GREY, S(8), S(696), "", P));
    for (int i = 1; i < 3; i++)
        lv_obj_set_style_text_letter_space(v->spec[i], tyt, 0);
    v->gog = lv_keep(v, lv_lab(L, LF(sm), LV_INK, S(100), S(696), "", P));
    // ---- right
    v->sq = lv_keep(v, mkrect(Rb, S(132), S(10), S(18), S(18), LV_ORG, 0));
    lv_obj_clear_flag(v->sq, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_border_color(v->sq, LV_ORG, 0), lv_obj_set_style_border_width(v->sq, S(2.5f) < 2 ? 2 : S(2.5f), 0);
    v->tim = lv_keep(v, lv_lab(Rb, LF(tm), LV_WHT, S(14), S(86), "0:00", P));
    v->ten = lv_keep(v, lv_lab(Rb, LF(sm), lv_color_hex(0xC8CDFF), S(110), S(86), "", P));
    liv_in(v, v->tim, S(20));
    // 6.4 power cluster (Tom's pick, C "hero + pips"): the quad's cell is the big readout, draw and mAh on its label
    // row; the radio's and the goggle's own packs sit underneath as five pips each, red and beating when low
    t = lv_keep(v, lv_lab(Rb, LF(hdl), LV_GREY, S(10), S(134), "QUAD", P));
    lv_obj_set_style_text_letter_space(t, lt, 0);
    v->qdraw = lv_keep(v, lv_lab(Rb, LF(tiny), LV_GREY, S(60), S(134), "", P));
    v->hero = lv_keep(v, lv_lab(Rb, LF(hero), LV_INK, S(12), S(180), "", P));
    liv_in(v, v->hero, S(16));
    v->qfil = lv_keep(v, fill(Rb, S(12), S(187), 1, S(3.5f) < 3 ? 3 : S(3.5f), LV_BLUE));
    v->qtab = lv_keep(v, mkrect(Rb, S(3), S(118), S(3) < 2 ? 2 : S(3), S(76), LV_RED, 0));
    for (int k = 0; k < 2; k++) {
        const int yb = 218 + 30 * k;
        v->pic[k] = lv_keep(v, mkimg(Rb, &d_pwi[fhd][k], S(10), S(yb - 10), S(11), S(11)));
        lv_obj_clear_flag(v->pic[k], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_img_recolor_opa(v->pic[k], 255, 0), lv_obj_set_style_img_recolor(v->pic[k], LV_GREY, 0);
        v->plab[k] = lv_keep(v, lv_lab(Rb, LF(tiny), LV_GREY, S(25), S(yb - 1), k ? "GOG" : "RAD", P));
        lv_obj_set_style_text_letter_space(v->plab[k], lt, 0);
        for (int i = 0; i < 5; i++)
            v->pip[k][i] = lv_sprite(v, Rb, fhd, SP_PIP, S(57 + i * 10), S(yb - 8), LV_PALE, true);
        v->pv[k] = lv_keep(v, lv_lab(Rb, LF(pv), LV_INK, S(110), S(yb), "--", P));
        v->plow[k] = lv_keep(v, lv_lab(Rb, LF(tiny), LV_RED, S(57), S(yb - 1), "", P));
        v->ptab[k] = lv_keep(v, mkrect(Rb, S(3), S(yb - 15), S(3) < 2 ? 2 : S(3), S(20), LV_RED, 0));
    }
    static const char *const RL[3] = {"LQ", "VID", "FC"};
    for (int i = 0; i < 3; i++) {
        const int base = 332 + i * 36;
        t = lv_keep(v, lv_lab(Rb, LF(lab), LV_INK, S(38), S(base - 2), RL[i], P));
        lv_obj_set_style_text_letter_space(t, lt, 0), liv_in(v, t, S(12));
        v->val[i] = lv_keep(v, lv_lab(Rb, LF(md), LV_INK, S(100), S(base), "--", P));
        v->sub[i] = lv_keep(v, lv_lab(Rb, LF(tiny), LV_GREY, S(38), S(base + 17), "", P));
        lv_obj_set_style_text_letter_space(v->sub[i], tyt, 0);
        v->bar[i] = lv_keep(v, fill(Rb, S(42), S(base + 6), 1, S(2.5f) < 2 ? 2 : S(2.5f), LV_BLUE));
    }
    t = lv_keep(v, lv_lab(Rb, LF(lab), LV_INK, 0, S(446), "ROLL / PITCH", P));
    lv_obj_set_style_text_letter_space(t, lt, 0), lv_obj_set_x(t, S(154) - lv_tw(LF(lab), "ROLL / PITCH", lt) - P);
    for (int i = 0; i < 2; i++) {
        t = lv_keep(v, lv_lab(Rb, LF(lab), LV_GREY, S(6), S(466 + i * 48), SL[1][i], P));
        lv_obj_set_style_text_letter_space(t, lt, 0);
        v->svr[i] = lv_keep(v, lv_lab(Rb, LF(md), LV_INK, S(6), S(490 + i * 48), "", P));
    }
    // the combat log
    t = lv_keep(v, lv_lab(Rb, LF(labl), LV_INK, S(10), S(574), "LOG", P));
    lv_obj_set_style_text_letter_space(t, llt, 0);
    for (int k = 0; k < 4; k++) {
        const int base = 598 + k * 20;
        v->lt[k] = lv_keep(v, lv_lab(Rb, LF(sm), LV_GREY, S(6), S(base), "", P));
        v->lb[k] = lv_sprite(v, Rb, fhd, SP_BUL, S(48), S(base - 11), LV_BLUE, true);
        v->le[k] = lv_keep(v, lv_lab(Rb, LF(labl), LV_INK, S(57), S(base), "", P));
        lv_obj_set_style_text_letter_space(v->le[k], llt, 0);
        v->lval[k] = lv_keep(v, lv_lab(Rb, LF(labl), LV_BLUE, S(120), S(base), "", P));
        lv_obj_set_style_text_letter_space(v->lval[k], llt, 0);
    }
    // mode
    ot_make(&v->mode, Rb, LF(mode), LV_INK, S(16) - P, by(LF(mode), S(704)) - P, 0);
    lv_obj_set_style_pad_all(v->mode.l, P, 0);
    ot_mode(&v->mode, OT_DECODE, LV_INK);
    for (int i = 0; i < 3; i++)
        v->msl[i] = lv_sprite(v, Rb, fhd, SP_MSL, S(104 + i * 16), S(678), LV_ORG, true);
    // the sticks: a puck and a short fading trail per box
    for (int k = 0; k < 2; k++) {
        lvstick_t *st = &v->st[k];
        st->x = k ? 56 : 8, st->y = k ? 454 : 464, st->n = 96;
        lv_obj_t *p = k ? Rb : L;
        for (int i = 0; i < LV_TRAIL; i++)
            st->dot[i] = lv_sprite(v, p, fhd, SP_DOT, 0, 0, LV_ORG, true);
        st->puck = lv_sprite(v, p, fhd, SP_PUCK, 0, 0, LV_ORG, false);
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
    int tenths, gpk10, da10, mah, dbm, vtx8, rpm[4];
    const char *ch, *gbat, *clock, *model, *spec1;
    float st[4];          // yaw, throttle, roll, pitch: -1..1
    const float *hg, *hc; // G (8 Hz) and cell (2 Hz) histories, HN samples
    fr0g_pack_t radio, gog;   // 6.4: the radio's and the goggle's own packs
    float pbeat;              //      their lub-dub when one runs low
} liv_in_t;

// ---- the traces: drawn into small canvases when their history moves
static void lv_spark(lv_color_t *buf, int w, int h, const float *v, int n, float lo, float hi, lv_color_t line, bool area, bool peak) {
    lvc_t c = {buf, w, h};
    for (int i = 0; i < w * h; i++)
        buf[i] = LV_WELL;
    float px[64], py[64];
    if (n > 64)
        n = 64;
    int pk = 0;
    for (int i = 0; i < n; i++) {
        px[i] = 2 + i * (w - 4) / (float)(n - 1);
        py[i] = h - 3 - (fminf(fmaxf(v[i], lo), hi) - lo) / (hi - lo) * (h - 6);
        if (v[i] > v[pk])
            pk = i;
    }
    if (area)
        for (int i = 0; i + 1 < n; i++) {
            const float p[8] = {px[i], py[i], px[i + 1], py[i + 1], px[i + 1], (float)h, px[i], (float)h};
            lv_poly(&c, p, 4, 1, 0, 0, lv_color_hex(0xD6D9F7), 1, LVP_OVER);
        }
    const float lw = w > 160 ? 2.4f : 1.6f;
    for (int i = 0; i + 1 < n; i++)
        lv_seg(&c, px[i], py[i], px[i + 1], py[i + 1], lw, line);
    if (peak)
        lv_disc(&c, px[pk], py[pk], w > 160 ? 4.8f : 3.2f, 1, LV_ORG, LVP_OVER);
}

static void liv_stick(liv_t *v, lvstick_t *st, uint32_t ms, float sx, float sy, float k) {
    const float s = v->s, r = st->n / 2.0f - 10, m = st->n / 2.0f;
    if (!st->last || ms - st->last >= 45) {   // the trail: where the stick was over the last third of a second
        memmove(st->tx + 1, st->tx, sizeof(float) * (LV_TRAIL - 1)), memmove(st->ty + 1, st->ty, sizeof(float) * (LV_TRAIL - 1));
        st->tx[0] = sx, st->ty[0] = sy, st->last = ms | 1;
    }
    for (int i = 0; i < LV_TRAIL; i++) {
        const float x = st->x + m + st->tx[i] * r, y = st->y + m - st->ty[i] * r;
        set_pos(st->dot[i], (int)lrintf((x - 3) * s), (int)lrintf((y - 3) * s));
        const float moved = fabsf(st->tx[i] - sx) + fabsf(st->ty[i] - sy);
        set_opa_img(st->dot[i], k * (1 - (i + 1) / (float)(LV_TRAIL + 1)) * 0.7f * clampf(moved * 20));
    }
    const float x = st->x + m + sx * r, y = st->y + m - sy * r;
    set_pos(st->puck, (int)lrintf((x - 8) * s), (int)lrintf((y - 8) * s));
    set_opa_img(st->puck, k);
}

static void liv_tick(int fhd, ax_t *u, uint32_t ms, const liv_in_t *in) {
    liv_t *v = &LV[fhd];
    if (!v->made)
        return;
    const float s = v->s;
    const bool on = in->on;
    for (int i = 0; i < v->n_all; i++)
        set_hidden(v->all[i], !on);
    set_hidden(v->lc, on || in->hide_apex), set_hidden(v->rc, on || in->hide_apex);
    set_hidden(u->cg, on || in->hide_apex);
    if (!on) {
        ot_hide(&v->mode, true), set_hidden(v->glint[0], true), set_hidden(v->glint[1], true);
        v->t_show = 0;
        return;
    }
#define S(x) ((int)lrintf((x) * s))
#define LF(n) (fhd ? &fr0g_lv_##n##_l : &fr0g_lv_##n##_s)
    if (!v->t_show)
        v->t_show = ms | 1, v->gtr_ms = 0;
    const float ti = (float)(ms - v->t_show);
    {   // intro: the bars light up, then the readouts cascade in from their edges
        const float kb = expo_out(ti / 320.0f);
        set_opa_img(v->bg[0], kb), set_opa_img(v->bg[1], kb);
        for (int i = 0; i < v->in_n; i++) {
            const float k = expo_out((ti - 140 - i * 18) / 260.0f);
            lv_obj_t *o = v->in_o[i];
            lv_opa(o, k);
            const int hx = o == v->pct && v->pct_x ? v->pct_x : v->in_x[i];
            lv_setx(o, hx + (int)lrintf(v->in_dx[i] * (1 - k)));
        }
    }
    const float kin = expo_out((ti - 260) / 300.0f);   // dynamic marks follow the cascade
    const int P = v->P;
    char b[24];

    // ---- throttle: the arrow climbs the panel's top edge, chevrons light at 35 and 70 %
    {
        const float t = clampf(in->thr / 100.0f);
        const float ax = 4 + t * 118, ay = 196 - (ax + 12) * (76.0f / 160) + 8;
        set_pos(v->arrow, S(ax), S(ay));
        set_opa_img(v->arrow, kin);
        for (int i = 0; i < 2; i++)
            set_opa_img(v->chev[i], kin * (in->thr >= (i ? 70 : 35) ? 1 : 0.3f));
        const int tv = (int)lrintf(in->thr < 0 ? 0 : in->thr > 100 ? 100 : in->thr);
        snprintf(b, sizeof(b), "%d", tv);
        if (set_txt(v->thr, b)) {
            set_hidden(v->pct, tv >= 100);
            const int ls = tv >= 100 ? -S(6) : 0;
            if (lv_obj_get_style_text_letter_space(v->thr, 0) != ls)
                lv_obj_set_style_text_letter_space(v->thr, ls, 0);
            v->pct_x = S(6) + lv_tw(LF(xl), b, ls) + S(10) - P;
        }
    }
    // ---- G, its slashes, the peak and the trace
    {
        const int g10 = (int)lrintf(in->g * 10);
        snprintf(b, sizeof(b), "%d.%d G", g10 / 10, g10 % 10);
        set_txt(v->gv, b);
        const int lit = in->g < 1.5f ? 0 : in->g < 2.5f ? 1 : in->g < 3.5f ? 2 : 3;
        for (int i = 0; i < 3; i++)
            lv_recol(v->gsl[i], i < lit ? (in->g >= 4 ? LV_ORG : LV_BLUE) : LV_PALE), set_opa_img(v->gsl[i], kin);
        snprintf(b, sizeof(b), "%d.%d", in->gpk10 / 10, in->gpk10 % 10);
        lv_rset(v->gpk, LF(sm), S(152), P, in->gpk10 > 10 ? b : "--");
        if (in->hg && (!v->gtr_ms || ms - v->gtr_ms >= 125)) {
            float g[HN];
            for (int i = 0; i < HN; i++)
                g[i] = fminf(in->hg[i], 4.6f);
            lv_spark(v->gtr_b, v->gtr_w, v->gtr_h, g, HN, 0.4f, 4.6f, LV_BLUE, true, true);
            lv_obj_invalidate(v->gtr), v->gtr_ms = ms | 1;
        }
    }
    // ---- sticks
    liv_stick(v, &v->st[0], ms, in->st[0], in->st[1], kin);
    liv_stick(v, &v->st[1], ms, in->st[2], in->st[3], kin);
    {
        const float sv[4] = {(in->st[1] + 1) * 50, in->st[0] * 100, in->st[2] * 100, in->st[3] * 100};
        for (int i = 0; i < 4; i++) {
            const int q = (int)lrintf(sv[i]);
            if (i == 0)
                snprintf(b, sizeof(b), "%d", q);
            else if (q >= -1 && q <= 1)
                snprintf(b, sizeof(b), "0");
            else
                snprintf(b, sizeof(b), "%+d", q);
            if (i < 2)
                lv_rset(v->svl[i], LF(md), S(154), P, b);
            else
                lv_rset(v->svr[i - 2], LF(md), S(46), P, b);
        }
    }
    // ---- motors: kRPM and a bar each
    for (int k = 0; k < 4; k++) {
        const int x = 6 + (k % 2) * 78;
        snprintf(b, sizeof(b), "%d.%dK", in->rpm[k] / 1000, (in->rpm[k] % 1000) / 100);
        lv_rset(v->mval[k], LF(sm), S(x + 70), P, in->rpm[k] > 0 ? b : "0");
        lv_setw(v->mfill[k], (int)lrintf(68 * s * clampf(in->mot[k]) * kin));
        set_hidden(v->mfill[k], in->mot[k] * kin < 0.01f);
    }
    // ---- specs + goggle
    set_txt(v->spec[0], in->model);
    set_txt(v->spec[1], in->spec1);
    snprintf(b, sizeof(b), "%s  GOG", in->ch);
    set_txt(v->spec[2], b);
    snprintf(b, sizeof(b), "%s  %s", in->gbat, in->clock);
    lv_rset(v->gog, LF(sm), S(152), P, b);
    // ---- timer + tally + the arming sheen
    {
        set_txt(v->tim, in->tim);
        snprintf(b, sizeof(b), ".%d", in->tenths % 10);
        set_txt(v->ten, b);
        lv_setx(v->ten, S(14) + lv_tw(LF(tm), in->tim, 0) + S(6) - P);
        if (in->armed && !v->t_arm)
            v->t_arm = ms | 1;
        if (!in->armed)
            v->t_arm = 0;
        const uint32_t sa = v->t_arm ? ms - v->t_arm : 99999;
        const bool flash = sa < 90 || (sa >= 180 && sa < 270);
        set_opa_border(v->sq, kin);
        set_opa_bg(v->sq, (in->armed && !flash ? 1 : 0) * kin);
        for (int i = 0; i < 2; i++) {
            const bool g = sa < 520;
            set_hidden(v->glint[i], !g);
            if (g)
                set_y(v->glint[i], (int)lrintf((-90 + (v->sh / s + 90) * ease_io(sa / 520.0f)) * s));
        }
    }
    // ---- 6.4 power cluster: the quad's cell beats red when low; radio and goggle rows show their pips, or LOW
    {
        const lv_color_t ic = in->beat_k > 0.01f && in->beat > 0.3f ? lv_color_mix(LV_RED, LV_INK, (uint8_t)(255 * clampf((in->beat - 0.3f) / 0.4f) * in->beat_k)) : LV_INK;
        snprintf(b, sizeof(b), "%sV", in->cell);
        set_txt(v->hero, b), set_tc(v->hero, ic);
        snprintf(b, sizeof(b), "%d.%dA %dMAH", in->da10 / 10, in->da10 % 10, in->mah);
        lv_rset(v->qdraw, LF(tiny), S(152), P, b);
        const float cv = (float)atof(in->cell);
        const int fw = (int)lrintf(140 * s * clampf((cv - 3.30f) / 0.90f));
        set_w(v->qfil, fw < 1 ? 1 : fw);
        set_bg(v->qfil, in->beat_k > 0.01f ? LV_RED : LV_BLUE);
        lv_opa(v->qfil, kin);
        set_hidden(v->qtab, in->beat_k <= 0.01f);
        if (in->beat_k > 0.01f)
            set_opa_bg(v->qtab, kin * in->beat_k * (0.35f + 0.65f * in->beat));
        const fr0g_pack_t *pk[2] = {&in->radio, &in->gog};
        for (int k = 0; k < 2; k++) {
            const fr0g_pack_t *p = pk[k];
            const bool low = p->have && p->low;
            set_tc(v->plab[k], low ? LV_RED : LV_GREY);
            lv_recol(v->pic[k], low ? LV_RED : LV_GREY);
            if (p->have)
                snprintf(b, sizeof(b), "%.1f", p->v);
            else
                snprintf(b, sizeof(b), "--");
            lv_rset(v->pv[k], LF(pv), S(152), P, b);
            set_tc(v->pv[k], low ? LV_RED : p->have ? LV_INK : LV_PALE);
            const int lit = p->have ? (int)(p->pct * 5 + 0.5f) : 0;
            const lv_color_t pc = p->pct <= 0.25f ? LV_ORG : LV_BLUE;
            for (int i = 0; i < 5; i++) {
                set_hidden(v->pip[k][i], low);
                lv_recol(v->pip[k][i], i < lit ? pc : LV_PALE);
                set_opa_img(v->pip[k][i], kin);
            }
            set_txt(v->plow[k], low ? "LOW" : "");   // the row is narrow here: the red value says how low
            set_hidden(v->ptab[k], !low);
            if (low)
                set_tc(v->plow[k], lv_color_mix(LV_RED, LV_WHT, (uint8_t)(255 * (0.55f + 0.45f * in->pbeat)))),
                    set_opa_bg(v->ptab[k], kin * (0.35f + 0.65f * in->pbeat));
        }
    }
    // ---- link rows: values, subs, rules that fill
    {
        char q[3][12], w[3][16];
        float fr[3];
        snprintf(q[0], 12, "%d", in->lq), fr[0] = clampf(in->lq / 100.0f);
        if (in->dbm)
            snprintf(w[0], 16, "%d DBM", in->dbm);
        else
            w[0][0] = 0;
        if (in->vlq >= 0)
            snprintf(q[1], 12, "%d/8", in->vlq), fr[1] = clampf(in->vlq / 8.0f);
        else
            snprintf(q[1], 12, "--"), fr[1] = 0;
        snprintf(w[1], 16, "%s HDZ", in->ch);
        if (in->temp >= 0)
            snprintf(q[2], 12, "%d\xC2\xB0" "C", in->temp), fr[2] = clampf(in->temp / 100.0f);
        else
            snprintf(q[2], 12, "--"), fr[2] = 0;
        if (in->vtx8 > 0)
            snprintf(w[2], 16, "VTX %d/8", in->vtx8);
        else
            w[2][0] = 0;
        for (int i = 0; i < 3; i++) {
            lv_rset(v->val[i], LF(md), S(150), P, q[i]);
            lv_opa(v->val[i], kin);
            set_txt(v->sub[i], w[i]);
            const int wd = (int)lrintf(108 * s * fr[i] * kin);
            set_hidden(v->bar[i], wd < 1);
            lv_setw(v->bar[i], wd);
        }
        const bool hot = in->temp > 80;
        set_tc(v->val[2], hot ? LV_RED : LV_INK);
        set_bg(v->bar[2], hot ? LV_RED : LV_BLUE);
    }
    // ---- the combat log: newest on top, the newest types in
    for (int k = 0; k < 4; k++) {
        const bool have = k < n_ev && ms - EV[k].born < 120000;
        set_hidden(v->lt[k], !have), set_hidden(v->lb[k], !have), set_hidden(v->le[k], !have), set_hidden(v->lval[k], !have);
        if (!have)
            continue;
        char e[24], t[12];
        snprintf(t, sizeof(t), "%d:%02d", EV[k].tenths / 600, (EV[k].tenths / 10) % 60);
        snprintf(e, sizeof(e), "%.23s", EV[k].e);
        char *md = strstr(e, " MODE");   // "AIR MODE" -> "AIR": the bar is narrow
        if (md)
            *md = 0;
        const uint32_t age = ms - EV[k].born;
        const int le = (int)strlen(e);
        if (k == 0 && age < (uint32_t)le * 28)
            e[age / 28] = 0;
        set_txt(v->lt[k], t);
        set_txt(v->le[k], e);
        const bool pb = strstr(EV[k].e, "PB") != NULL, bad = strstr(EV[k].e, "CRASH") || strstr(EV[k].e, "IMPACT") || strstr(EV[k].e, "LOST");
        const bool trick = EV[k].v[0] == 'X' || strstr(EV[k].e, "FLIP") || strstr(EV[k].e, "ROLL") || strstr(EV[k].e, "SPIN");
        lv_recol(v->lb[k], pb || trick ? LV_ORG : bad ? LV_RED : LV_BLUE);
        set_tc(v->le[k], bad ? LV_RED : pb ? LV_ORG : LV_INK);
        set_tc(v->lval[k], pb ? LV_ORG : LV_BLUE);
        const char *val = k == 0 && age < (uint32_t)le * 28 ? "" : EV[k].v;
        lv_rset(v->lval[k], LF(labl), S(154), P, val);
        const float fade = k == 0 ? clampf(age / 200.0f) : 1;
        lv_opa(v->lt[k], kin * fade), set_opa_img(v->lb[k], kin * fade);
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
            lv_recol(v->msl[i], mc);
            const float k = clampf((tm - i * 60) / 140.0f);
            set_opa_img(v->msl[i], kin * (0.25f + 0.75f * ease_out(k)));
            lv_setx(v->msl[i], (int)lrintf((104 + i * 16) * s - (1 - ease_out(k)) * 8 * s));
        }
    }
#undef LF
#undef S
}
