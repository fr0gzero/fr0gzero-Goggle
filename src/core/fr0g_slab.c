/*
 * fr0gOS 5.4 "Slab" theme: Mark 4-1 (craft name 4-1). Tom's mock-up: pure black bars, huge ultra-condensed white
 * numerals with tall thin units, hard rules, nothing decorative.
 *
 * Left = power: frog + craft, THROTTLE (huge) over a nine-stripe meter that lights from the bottom, G (huge) over
 *   a purple bar, then the four motors' RPM in a ruled 2 x 2 grid laid out like the quad (FL FR / RL RR).
 * Right = systems: REC, FLIGHT TIME (huge), CELL (huge, colour drops with the pack) over a battery bar, rows for
 *   radio RSSI (analog) or LQ, FC temperature (red above 80 C) and mAh, then the LINK (huge: LQ on analog, the
 *   HDZero video 0-8 otherwise), the mode | AIR row, and the fr0gOS mark.
 * Motion is only change: numbers just change, the meter's top stripe fades with the fraction, the REC light blinks.
 * Shared with every theme: the boot console, Betaflight alerts, the LIKE & SUB card.
 * Fonts: misc/fr0g/slabfonts.sh (Anton and Roboto, squeezed). Frog: from Tom's mock-up (fr0g_slab_assets.c).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

#define FD(n) LV_FONT_DECLARE(fr0g_slab_##n##_s); LV_FONT_DECLARE(fr0g_slab_##n##_l);
FD(xl) FD(lg) FD(md) FD(uxl) FD(ulg) FD(umd) FD(tx) FD(mode) FD(ft)
LV_IMG_DECLARE(fr0g_slab_frog_s); LV_IMG_DECLARE(fr0g_slab_frog_l);

#define SB_BG lv_color_hex(0x000000)
#define SB_INK lv_color_hex(0xFFFFFF)
#define SB_OFF lv_color_hex(0x3C3C3C)    // unlit stripes, empty battery
#define SB_DIM lv_color_hex(0x6E6E6E)
#define SB_RULE lv_color_hex(0xD8D8D8)
#define SB_PUR lv_color_hex(0x7C3CFF)
#define SB_GRN lv_color_hex(0x22E03C)
#define SB_YEL lv_color_hex(0xFFD23F)
#define SB_ORG lv_color_hex(0xFF8A1F)
#define SB_RED lv_color_hex(0xFF2A3A)
#define NSTRIPE 9

typedef struct {
    float s;
    int SW, SH, BAR, gap_now;
    lv_obj_t *root, *rb, *name, *thr, *thr_u, *stripe[NSTRIPE], *g, *g_u, *gbar, *gfill, *mot[4];
    lv_obj_t *recdot, *rec, *tim, *cell, *cell_u, *batt, *bfill, *row_l[3], *row_v[3], *link, *link_u, *mode, *air, *mdiv;
    const lv_font_t *f_mode;
    const lv_font_t *f_xl, *f_lg, *f_md, *f_uxl, *f_ulg, *f_umd;
    int x0, iw, thr_base, g_base, tim_base, cell_base, link_base;
    dos_t dos;
    alert_t al;
    subcard_t card;
} sb_t;
static sb_t B[2];
static bool made[2];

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
static lv_obj_t *lab(lv_obj_t *p, const lv_font_t *f, lv_color_t c) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, "");
    return l;
}
static void set_txt(lv_obj_t *l, const char *s) {
    if (strcmp(lv_label_get_text(l), s))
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
    if (lv_obj_get_width(o) != w)
        lv_obj_set_width(o, w < 0 ? 0 : w);
}
static void set_hidden(lv_obj_t *o, bool h) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        if (h)
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}
static int tw(const lv_font_t *f, const char *s) {
    int w = 0;
    for (; *s; s++)
        w += lv_font_get_glyph_width(f, (uint8_t)s[0], (uint8_t)s[1]);
    return w;
}
// put a label's text baseline at y_base
static void at_base(lv_obj_t *l, const lv_font_t *f, int x, int y_base) {
    const int y = y_base - (f->line_height - f->base_line);
    if (lv_obj_get_x(l) != x || lv_obj_get_y(l) != y)
        lv_obj_set_pos(l, x, y);
}
// a huge number with its tall thin unit right behind it, both from x0 on one baseline. If the pair is too wide
// for the bar, the unit goes and the number is centred (100 % throttle, LQ 100).
static void big(lv_obj_t *n, lv_obj_t *u, const lv_font_t *fn, const lv_font_t *fu, const char *num, const char *unit, int x0,
                int x_end, int base, int gap) {
    set_txt(n, num), set_txt(u, unit);
    const int wn = tw(fn, num), wu = unit[0] ? tw(fu, unit) : 0;
    const bool fit = x0 + wn + gap + wu <= x_end + 2;
    set_hidden(u, !fit || !unit[0]);
    at_base(n, fn, fit ? x0 : (x0 + x_end - wn) / 2, base);
    if (fit)
        at_base(u, fu, x0 + wn + gap, base);
}

void fr0g_slab_create(uint8_t fhd, lv_obj_t *parent) {
    sb_t *u = &B[fhd];
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
#define F(n) (fhd ? &fr0g_slab_##n##_l : &fr0g_slab_##n##_s)
    u->s = s;
    u->SW = fhd ? 1920 : 1280, u->SH = fhd ? 1080 : 720, u->BAR = S(160), u->gap_now = -1;
    u->f_xl = F(xl), u->f_lg = F(lg), u->f_md = F(md), u->f_uxl = F(uxl), u->f_ulg = F(ulg), u->f_umd = F(umd);
    const lv_font_t *tx = F(tx), *mode = F(mode), *ft = F(ft);
    u->x0 = S(8), u->iw = u->BAR - 2 * u->x0;
    const int x0 = u->x0, xe = u->BAR - S(8), xR = u->SW - u->BAR;
    u->root = box(parent);
    lv_obj_set_size(u->root, u->SW, u->SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, u->BAR, u->SH, SB_BG);
    u->rb = fill(R, xR, 0, u->BAR, u->SH, SB_BG);   // repositioned each tick to reach over the picture's sliver
    lv_obj_t *Rb = u->rb;

    // ---- left: power
    lv_obj_t *frog = lv_img_create(L);
    lv_img_set_src(frog, fhd ? &fr0g_slab_frog_l : &fr0g_slab_frog_s);
    lv_obj_set_pos(frog, x0 + S(4), S(9));
    u->name = lab(L, tx, SB_INK);
    at_base(u->name, tx, S(74), S(45));
    u->thr_base = S(229);
    u->thr = lab(L, u->f_xl, SB_INK), u->thr_u = lab(L, u->f_uxl, SB_INK);
    for (int i = 0; i < NSTRIPE; i++)   // stripe 0 is the bottom one
        u->stripe[i] = fill(L, x0, S(365) - i * S(14), u->iw, S(9), SB_OFF);
    u->g_base = S(527);
    u->g = lab(L, u->f_lg, SB_INK), u->g_u = lab(L, u->f_ulg, SB_INK);
    u->gbar = fill(L, x0, S(537), u->iw, S(26), SB_OFF);
    u->gfill = fill(u->gbar, 0, 0, 1, S(26), SB_PUR);
    fill(L, x0, S(576), u->iw, (int)fmaxf(1, s), SB_RULE);
    fill(L, x0 + u->iw / 2, S(582), (int)fmaxf(1, s), S(118), SB_RULE);     // grid: vertical
    fill(L, x0, S(641), u->iw, (int)fmaxf(1, s), SB_RULE);                  // grid: horizontal
    for (int k = 0; k < 4; k++) {
        u->mot[k] = lab(L, tx, SB_INK);
        lv_obj_set_width(u->mot[k], u->iw / 2);
        lv_obj_set_style_text_align(u->mot[k], LV_TEXT_ALIGN_CENTER, 0);
        at_base(u->mot[k], tx, x0 + (k % 2) * u->iw / 2, k < 2 ? S(624) : S(688));
    }

    // ---- right: systems (x relative to the bar; it reaches left over the picture's sliver)
    const int rx = x0, re = u->BAR - S(8);
    u->recdot = fill(Rb, rx + S(2), S(15), S(15), S(15), SB_RED);
    lv_obj_set_style_radius(u->recdot, LV_RADIUS_CIRCLE, 0);
    u->rec = lab(Rb, tx, SB_INK);
    at_base(u->rec, tx, rx + S(23), S(33));
    u->tim_base = S(178);
    u->tim = lab(Rb, u->f_lg, SB_INK);
    u->cell_base = S(312);
    u->cell = lab(Rb, u->f_md, SB_INK), u->cell_u = lab(Rb, u->f_umd, SB_INK);
    u->batt = fill(Rb, rx, S(322), re - rx, S(17), SB_OFF);
    u->bfill = fill(u->batt, 0, 0, 1, S(17), SB_GRN);
    static const int RB[3] = {377, 414, 451};
    for (int i = 0; i < 3; i++) {
        u->row_l[i] = lab(Rb, tx, SB_INK);
        at_base(u->row_l[i], tx, rx, S(RB[i]));
        u->row_v[i] = lab(Rb, tx, SB_INK);
        lv_obj_set_width(u->row_v[i], re - rx);
        lv_obj_set_style_text_align(u->row_v[i], LV_TEXT_ALIGN_RIGHT, 0);
        at_base(u->row_v[i], tx, rx, S(RB[i]));
        fill(Rb, rx, S(RB[i] + 4), re - rx, (int)fmaxf(1, s), SB_RULE);
    }
    u->link_base = S(598);
    u->link = lab(Rb, u->f_lg, SB_INK), u->link_u = lab(Rb, u->f_umd, SB_INK);
    fill(Rb, rx, S(611), re - rx, (int)fmaxf(1, s), SB_RULE);
    u->mode = lab(Rb, mode, SB_INK);
    at_base(u->mode, mode, rx, S(657));
    u->mdiv = fill(Rb, rx + S(90), S(622), (int)fmaxf(1, s), S(38), SB_RULE);
    u->f_mode = mode;
    u->air = lab(Rb, mode, SB_INK);
    lv_label_set_text(u->air, "AIR");
    at_base(u->air, mode, re - tw(mode, "AIR"), S(657));
    lv_obj_t *mark = lab(Rb, ft, SB_INK);
    lv_label_set_text(mark, "fr0gOS");
    at_base(mark, ft, rx + (re - rx - tw(ft, "fr0gOS")) / 2, S(699));
    (void)xe;

    // ---- shared overlays
    const int vx = u->BAR + S(36);
    subcard_make(&u->card, R, fhd, vx, u->SH);
    alert_make(&u->al, R, mode, tx, vx, u->SH, s);
    dos_make(&u->dos, R, fhd, u->SW, u->SH);
    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    made[fhd] = true;
#undef S
#undef F
}

void fr0g_slab_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (made[f])
            set_hidden(B[f].root, !show);
    if (!show)
        return;
    static uint32_t last = 0;
    const float dt = last && ms - last < 300 ? (ms - last) / 1000.0f : 0.033f;
    last = ms;
    const bool armed = D.flags & 1, crash = D.flags & 64, air = D.flags & 32, an = D.analog;
    // throttle: straight from the radio when its sticks are fresh (~66 Hz), else the quad's
    static float thr_s = 0, g_s = 1;
    const bool rs = fr0g_rs_fresh();
    const float thr_in = rs ? (fr0g_rs(1) + 1) * 50 : (float)D.thr;
    thr_s += (thr_in - thr_s) * (1 - expf(-dt / (rs ? 0.035f : 0.06f)));
    g_s += (D.g10 / 10.0f - g_s) * (1 - expf(-dt / 0.08f));
    static int core_c = -1;
    {
        const int ct = core_temp(D.wtxt);
        if (ct >= 0)
            core_c = ct;
        if (D.temp_c > 0)
            core_c = D.temp_c;
    }
    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;
    char b[24], name[16], thr[8], g[8], tim[12], cell[8], r0l[8], r0v[16], r1v[12], r2v[16], link[8];
    snprintf(name, sizeof(name), "MK%s", cn[0] ? cn : "--");
    const int tv = (int)lrintf(fminf(fmaxf(thr_s, 0), 100));
    snprintf(thr, sizeof(thr), "%d", tv);
    snprintf(g, sizeof(g), "%.1f", fminf(fmaxf(g_s, -9.9f), 19.9f));
    snprintf(tim, sizeof(tim), "%d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
    if (D.cv > 0)
        snprintf(cell, sizeof(cell), "%d.%02d", D.cv / 100, D.cv % 100);
    else
        snprintf(cell, sizeof(cell), "-.--");
    if (an) {
        snprintf(r0l, sizeof(r0l), "RSSI");
        if (D.rssi_dbm)
            snprintf(r0v, sizeof(r0v), "%ddBm", D.rssi_dbm);
        else
            snprintf(r0v, sizeof(r0v), "--");
        snprintf(link, sizeof(link), "%d", D.lq);
    } else {
        snprintf(r0l, sizeof(r0l), "LQ");
        snprintf(r0v, sizeof(r0v), "%d", D.lq);
        if (FG.vlq >= 0)
            snprintf(link, sizeof(link), "%d/8", FG.vlq);
        else
            snprintf(link, sizeof(link), "-/8");
    }
    if (core_c >= 0)
        snprintf(r1v, sizeof(r1v), "%d\xC2\xB0" "C", core_c);
    else
        snprintf(r1v, sizeof(r1v), "--");
    snprintf(r2v, sizeof(r2v), "%d mAh", D.mah);
    const int blvl = fr0g_batt_level();
    const lv_color_t bcol = blvl >= 3 ? SB_RED : blvl == 2 ? SB_ORG : blvl == 1 ? SB_YEL : SB_GRN;
    const lv_color_t ccol = blvl >= 3 ? SB_RED : blvl == 2 ? SB_ORG : blvl == 1 ? SB_YEL : SB_INK;
    const float bf = D.cv > 0 ? fminf(fmaxf((D.cv - 330) / 90.0f, 0), 1) : 0;
    static const int MORD[4] = {3, 1, 2, 0};   // FL FR RL RR = Betaflight motors 4 2 3 1
    int mavg = 0;
    for (int k = 0; k < 4; k++)
        mavg += D.mot[k] / 4;

    for (int f = 0; f < 2; f++) {
        if (!made[f])
            continue;
        sb_t *u = &B[f];
        if (lv_obj_has_flag(lv_obj_get_parent(u->root), LV_OBJ_FLAG_HIDDEN) && made[!f])
            continue;   // only the resolution on screen does the work
        const float s = u->s;
        const int want = (int)lrintf((an ? 10 : 5) * s);   // reach over the black sliver beside the picture
        if (want != u->gap_now) {
            lv_obj_set_pos(u->rb, u->SW - u->BAR - want, 0), lv_obj_set_width(u->rb, u->BAR + want);
            // keep the right bar's contents where they were: shift every child by the reach
            for (uint32_t i = 0; i < lv_obj_get_child_cnt(u->rb); i++) {
                lv_obj_t *c = lv_obj_get_child(u->rb, (int32_t)i);
                lv_obj_set_x(c, lv_obj_get_x(c) + want - (u->gap_now < 0 ? 0 : u->gap_now));
            }
            u->gap_now = want;
        }
        const bool bt_on = dos_tick(&u->dos, ms, BOOT.show, BOOT.ms0, core_c);
        const int x0 = u->x0, xe = u->BAR - (int)lrintf(8 * s);
        set_txt(u->name, name);
        // throttle and its meter
        big(u->thr, u->thr_u, u->f_xl, u->f_uxl, thr, "%", x0, xe, u->thr_base, (int)lrintf(5 * s));
        set_tc(u->thr, crash ? SB_YEL : SB_INK), set_tc(u->thr_u, crash ? SB_YEL : SB_INK);
        const float lit = fminf(fmaxf(thr_s, 0), 100) / 100.0f * NSTRIPE;
        for (int i = 0; i < NSTRIPE; i++) {
            const float k = fminf(fmaxf(lit - i, 0), 1);   // the top stripe fades in with the fraction
            set_bg(u->stripe[i], lv_color_mix(SB_INK, SB_OFF, (uint8_t)lrintf(255 * k)));
        }
        // G and its bar (0..4 G)
        big(u->g, u->g_u, u->f_lg, u->f_ulg, g, "G", x0, xe, u->g_base, (int)lrintf(5 * s));
        set_w(u->gfill, (int)lrintf(lv_obj_get_width(u->gbar) * fminf(fmaxf(g_s / 4.0f, 0), 1)));
        // motors: FL FR / RL RR; one lagging the others goes yellow
        for (int k = 0; k < 4; k++) {
            const int r = D.mot[MORD[k]];
            snprintf(b, sizeof(b), "%d", r);
            set_txt(u->mot[k], b);
            set_tc(u->mot[k], armed && !crash && mavg > 3000 && r < mavg * 85 / 100 ? SB_YEL : r > 300 ? SB_INK : SB_DIM);
        }
        // right
        const bool rec = FG.rec && !FG.nosd;
        set_txt(u->rec, FG.nosd ? "NO SD" : "REC");
        set_tc(u->rec, FG.nosd ? SB_YEL : rec ? SB_INK : SB_DIM);
        set_hidden(u->recdot, FG.nosd);
        set_bg(u->recdot, rec && (ms % 1000) < 650 ? SB_RED : SB_OFF);
        set_txt(u->tim, tim);
        at_base(u->tim, u->f_lg, x0, u->tim_base);
        set_tc(u->tim, armed ? SB_INK : SB_DIM);
        big(u->cell, u->cell_u, u->f_md, u->f_umd, cell, "V", x0, xe, u->cell_base, (int)lrintf(5 * s));
        set_tc(u->cell, ccol), set_tc(u->cell_u, ccol);
        set_bg(u->bfill, bcol);
        set_w(u->bfill, (int)lrintf(lv_obj_get_width(u->batt) * bf));
        set_txt(u->row_l[0], r0l), set_txt(u->row_v[0], r0v);
        set_txt(u->row_l[1], "FC"), set_txt(u->row_v[1], r1v);
        set_tc(u->row_v[1], core_c > 80 ? SB_RED : SB_INK);
        set_txt(u->row_l[2], r2v);   // mAh sits on the left, as in the mock-up
        big(u->link, u->link_u, u->f_lg, u->f_umd, link, an ? "LQ" : "", x0, xe, u->link_base, (int)lrintf(5 * s));
        {
            const bool lq_bad = an ? D.lq < 50 : FG.vlq >= 0 && FG.vlq < 3;
            const bool lq_mid = an ? D.lq < 70 : FG.vlq >= 0 && FG.vlq < 5;
            set_tc(u->link, lq_bad ? SB_RED : lq_mid ? SB_YEL : SB_INK), set_tc(u->link_u, lq_bad ? SB_RED : lq_mid ? SB_YEL : SB_INK);
        }
        {   // the rule sits halfway between the mode and AIR, whatever the mode's width
            const char *m = crash ? "CRASH" : (D.flags & 8) ? "ANGLE" : (D.flags & 16) ? "HORZ" : "ACRO";
            set_txt(u->mode, m);
            const int a = lv_obj_get_x(u->mode) + tw(u->f_mode, m), bx = lv_obj_get_x(u->air);
            const int dx = (a + bx) / 2;
            if (lv_obj_get_x(u->mdiv) != dx)
                lv_obj_set_x(u->mdiv, dx);
        }
        set_tc(u->mode, crash ? SB_YEL : armed ? SB_INK : SB_DIM);
        set_tc(u->air, air ? SB_INK : SB_OFF);
        subcard_tick(&u->card, bt_on ? -1 : card_t);
        alert_tick(&u->al, ms, bt_on, SB_RED, SB_YEL, SB_INK);
    }
}
