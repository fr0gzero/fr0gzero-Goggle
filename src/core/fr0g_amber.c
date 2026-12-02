/*
 * fr0gOS "amber terminal" HUD theme (Mark 5-1).
 * Monochrome amber on black in a pixel font (Unifont), text-mode bars, a dashed horizon, scanlines over the side bars,
 * a blinking cursor in the log, typed-in boot screen and like & subscribe. Data, log and warning text come from fr0g_hud.c.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

#define A_ON lv_color_hex(0xFFB000)
#define A_DIM lv_color_hex(0x7A4C00)
#define A_FAINT lv_color_hex(0x3A2400)
#define A_HOT lv_color_hex(0xFF5A28)
#define A_BRIGHT lv_color_hex(0xFFDC8C)
#define A_BLK lv_color_hex(0x000000)

LV_IMG_DECLARE(fr0g_a_scan);
LV_FONT_DECLARE(fr0g_uni_16); LV_FONT_DECLARE(fr0g_uni_24);
LV_FONT_DECLARE(fr0g_uni_32); LV_FONT_DECLARE(fr0g_uni_48);

typedef struct {
    float s;
    int SW, SH, BAR;
    lv_obj_t *root;
    lv_obj_t *head, *sub, *volt, *vbar, *mahamp, *lq, *lqbar, *log[4], *cursor, *gog[5];
    lv_obj_t *tim, *status, *mode, *mrow[4], *thr, *thrbar, *att;
    lv_obj_t *hor;
    lv_color_t *hor_buf;
    int hor_w, hor_h;
    lv_obj_t *trail[2][10], *cur[2];
    int stk_x[2], stk_y, stk_sz;
    lv_obj_t *wrn, *wrn_t, *wrn_h, *edge[2];
    lv_obj_t *card, *c_l[3];
    lv_obj_t *boot, *b_l[7];
} am_t;

static am_t M[2];
static bool m_created[2];
static lv_color_t hor_hd[136 * 108], hor_fhd[204 * 162];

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
static lv_obj_t *frame(lv_obj_t *p, int x, int y, int w, int h, lv_color_t c, int bw) {
    lv_obj_t *o = fill(p, x, y, w, h, A_BLK);
    lv_obj_set_style_border_color(o, c, 0);
    lv_obj_set_style_border_width(o, bw, 0);
    return o;
}
static lv_obj_t *text(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, "");
    lv_obj_set_pos(l, x, y);
    return l;
}
// right-aligned at x (inside a parent of width pw)
static lv_obj_t *rtext(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int pw, int x, int y) {
    lv_obj_t *l = text(p, f, c, 0, 0);
    lv_obj_align(l, LV_ALIGN_TOP_RIGHT, x - pw, y);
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
// "[#######.......]"
static void tbar(char *out, size_t n, int cells, float v, char on) {
    const int k = (int)lrintf(cells * clampf(v));
    size_t p = 0;
    out[p++] = '[';
    for (int i = 0; i < cells && p < n - 2; i++)
        out[p++] = i < k ? on : '.';
    out[p++] = ']';
    out[p] = '\0';
}

// vector-terminal horizon: bright dashed horizon, a wireframe ground grid running away to it (scrolls with throttle),
// short ladder ticks above. pitch: nose up positive.
static void hor_draw(am_t *u, float roll, float pitch, float zoff) {
    const int w = u->hor_w, h = u->hor_h;
    const float s = u->s;
    lv_color_t *b = u->hor_buf;
    const float cx = w / 2.0f, cy = h / 2.0f, sn = sinf(roll * 0.01745f), cn = cosf(roll * 0.01745f), hz = pitch * 1.6f * s,
                focal = 0.9f * w;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const float dx = x - cx + 0.5f, dy = y - cy + 0.5f;
            const float v = dx * sn + dy * cn, uu = dx * cn - dy * sn, below = v - hz;
            lv_color_t col = A_BLK;
            if (below > 0.8f * s) {
                const float depth = focal / (below + 0.5f * s);
                const float gx = uu * depth / focal * 2.5f, gz = depth * 0.5f + zoff;
                const float lw = 0.03f + depth * 0.01f;
                if ((fabsf(gx - roundf(gx)) < lw || fabsf(gz - roundf(gz)) < lw) && depth < 6.0f)
                    col = lv_color_mix(A_ON, A_BLK, (uint8_t)(50 + 150 * clampf(1.4f / depth)));
            } else if (fabsf(below) <= 0.8f * s) {
                if (fmodf(uu + 1000.0f * 9 * s, 9 * s) < 6 * s)   // dashed horizon
                    col = A_ON;
            } else {
                for (int p = 10; p <= 20; p += 10)
                    if (fabsf(v - (hz - p * 1.6f * s)) < 0.6f * s && fabsf(uu) < (p == 10 ? 10 : 16) * s && fabsf(uu) > 3 * s)
                        col = A_DIM;
            }
            b[y * w + x] = col;
        }
    lv_obj_invalidate(u->hor);
}

void fr0g_amber_create(uint8_t fhd, lv_obj_t *parent) {
    am_t *u = &M[fhd];
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
    u->s = s;
    u->SW = fhd ? 1920 : 1280;
    u->SH = fhd ? 1080 : 720;
    u->BAR = S(160);
    const int SW = u->SW, SH = u->SH, BAR = u->BAR, xR = SW - BAR;
    const lv_font_t *f = fhd ? &fr0g_uni_24 : &fr0g_uni_16, *fb = fhd ? &fr0g_uni_48 : &fr0g_uni_32;

    u->root = box(parent);
    lv_obj_set_size(u->root, SW, SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, BAR, SH, A_BLK);
    lv_obj_t *Rb = fill(R, xR, 0, BAR, SH, A_BLK);

    // ---- left
    u->head = text(L, f, A_ON, S(8), S(8));
    u->sub = text(L, f, A_DIM, S(8), S(26));
    lv_obj_t *l;
    l = text(L, f, A_DIM, S(8), S(56));
    lv_label_set_text(l, "BATT");
    u->volt = text(L, fb, A_ON, S(8), S(72));
    u->vbar = text(L, f, A_ON, S(8), S(110));
    u->mahamp = text(L, f, A_ON, S(8), S(134));
    l = text(L, f, A_DIM, S(8), S(166));
    lv_label_set_text(l, "LINK");
    u->lq = text(L, f, A_ON, S(8), S(182));
    u->lqbar = text(L, f, A_ON, S(8), S(200));
    l = text(L, f, A_DIM, S(8), S(234));
    lv_label_set_text(l, "LOG");
    for (int i = 0; i < 4; i++)
        u->log[i] = text(L, f, A_ON, S(8), S(252 + i * 18));
    u->cursor = fill(L, S(8), S(252 + 4 * 18), S(8), S(15), A_ON);
    // goggle status (was the stock HDZero overlay)
    l = text(L, f, A_DIM, S(8), S(352));
    lv_label_set_text(l, "GOGGLE");
    for (int i = 0; i < 5; i++)
        u->gog[i] = text(L, f, A_ON, S(8), S(370 + i * 18));

    // ---- right
    l = text(Rb, f, A_DIM, S(8), S(8));
    lv_label_set_text(l, "T+");
    u->tim = rtext(Rb, fb, A_ON, BAR, BAR - S(8), S(4));
    u->status = text(Rb, f, A_ON, S(8), S(46));
    u->mode = text(Rb, f, A_ON, S(8), S(64));
    l = text(Rb, f, A_DIM, S(8), S(92));
    lv_label_set_text(l, "MOTORS  KRPM");
    for (int k = 0; k < 4; k++)
        u->mrow[k] = text(Rb, f, A_ON, S(8), S(110 + k * 18));
    l = text(Rb, f, A_DIM, S(8), S(196));
    lv_label_set_text(l, "THROTTLE");
    u->thr = text(Rb, fb, A_ON, S(8), S(212));
    u->thrbar = text(Rb, f, A_ON, S(8), S(250));
    l = text(Rb, f, A_DIM, S(8), S(286));
    lv_label_set_text(l, "ATTITUDE");
    lv_obj_t *hb = frame(Rb, S(10), S(304), BAR - S(20), S(112), A_DIM, fhd ? 2 : 1);
    u->hor_w = BAR - S(24);
    u->hor_h = S(108);
    u->hor_buf = fhd ? hor_fhd : hor_hd;
    u->hor = lv_canvas_create(hb);
    lv_canvas_set_buffer(u->hor, u->hor_buf, u->hor_w, u->hor_h, LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(u->hor);
    lv_obj_t *ac = text(hb, f, A_BRIGHT, 0, 0);
    lv_label_set_text(ac, "-^-");
    lv_obj_center(ac);
    hor_draw(u, 0, 0, 0);
    u->att = text(Rb, f, A_ON, S(8), S(420));

    // ---- sticks: dim box, dotted cross, fading trail, a big '+' for the stick
    u->stk_sz = S(128);
    u->stk_y = S(560);
    for (int k = 0; k < 2; k++) {
        lv_obj_t *P = k ? Rb : L;
        const int x = S(16);
        u->stk_x[k] = x;
        lv_obj_t *t = text(P, f, A_DIM, x, u->stk_y - S(20));
        lv_label_set_text(t, k ? "ROLL/PITCH" : "YAW/THR");
        frame(P, x, u->stk_y, u->stk_sz, u->stk_sz, A_ON, fhd ? 2 : 1);
        for (int q = S(4); q < u->stk_sz - S(2); q += S(8)) {
            fill(P, x + u->stk_sz / 2, u->stk_y + q, fhd ? 2 : 1, fhd ? 2 : 1, A_DIM);
            fill(P, x + q, u->stk_y + u->stk_sz / 2, fhd ? 2 : 1, fhd ? 2 : 1, A_DIM);
        }
        for (int i = 0; i < 10; i++)
            u->trail[k][i] = fill(P, 0, 0, S(2), S(2), lv_color_mix(A_ON, A_BLK, (uint8_t)(40 + i * 20)));
        u->cur[k] = text(P, fb, A_ON, 0, 0);
        lv_label_set_text(u->cur[k], "+");
    }
    // CRT scanlines over both bars
    for (int k = 0; k < 2; k++) {
        lv_obj_t *sc = lv_img_create(R);
        lv_img_set_src(sc, &fr0g_a_scan);
        lv_img_set_pivot(sc, 0, 0);
        if (fhd)
            lv_img_set_zoom(sc, 384);
        lv_obj_set_pos(sc, k ? xR : 0, 0);
    }

    // ---- over the picture
    for (int k = 0; k < 2; k++) {
        u->edge[k] = fill(R, k == 0 ? BAR : xR - S(4), 0, S(4), SH, A_HOT);
        lv_obj_add_flag(u->edge[k], LV_OBJ_FLAG_HIDDEN);
    }
    u->wrn = frame(R, (SW - S(420)) / 2, S(16), S(420), S(54), A_ON, S(2));
    u->wrn_t = text(u->wrn, f, A_ON, 0, 0);
    lv_obj_align(u->wrn_t, LV_ALIGN_TOP_MID, 0, S(6));
    u->wrn_h = text(u->wrn, f, A_DIM, 0, 0);
    lv_obj_align(u->wrn_h, LV_ALIGN_TOP_MID, 0, S(28));
    lv_obj_add_flag(u->wrn, LV_OBJ_FLAG_HIDDEN);

    u->card = frame(R, (SW - S(300)) / 2, SH - S(96), S(300), S(70), A_ON, S(2));
    for (int i = 0; i < 3; i++)
        u->c_l[i] = text(u->card, f, i == 2 ? A_DIM : A_ON, S(12), S(6 + i * 19));
    lv_obj_add_flag(u->card, LV_OBJ_FLAG_HIDDEN);

    u->boot = frame(R, (SW - S(420)) / 2, (SH - S(190)) / 2, S(420), S(190), A_ON, S(2));
    for (int i = 0; i < 7; i++)
        u->b_l[i] = text(u->boot, f, A_ON, S(14), S(12 + i * 24));
    lv_obj_add_flag(u->boot, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    m_created[fhd] = true;
#undef S
}

void fr0g_amber_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (m_created[f])
            set_hidden(M[f].root, !show);
    if (!show)
        return;

    const bool armed = D.flags & 1, air = D.flags & 32, bwarn = D.flags & 2, bcrit = D.flags & 4;
    static float thr_s = 0, roll_s = 0, pitch_s = 0, st[4] = {100, 0, 100, 100}, mfull = 30000;
    static float trail[2][10][2];
    static uint32_t trail_ms = 0, hor_ms = 0;
    static float h_roll = 999, h_pitch = 999;
    thr_s += (D.thr - thr_s) * 0.3f;
    roll_s += (D.roll / 10.0f - roll_s) * 0.6f;
    pitch_s += (D.pitch / 10.0f - pitch_s) * 0.6f;
    for (int i = 0; i < 4; i++) {
        st[i] += (D.stk[i] - st[i]) * 0.5f;
        if (D.mot[i] > mfull)
            mfull = D.mot[i];
    }
    if (ms - trail_ms >= 40) {
        trail_ms = ms;
        for (int k = 0; k < 2; k++) {
            memmove(&trail[k][0], &trail[k][1], sizeof(trail[k][0]) * 9);
            trail[k][9][0] = st[k * 2] / 199.0f;
            trail[k][9][1] = st[k * 2 + 1] / 199.0f;
        }
    }
    bool hor_dirty = false;
    static float zoff = 0;
    static uint32_t z_ms = 0;
    (void)thr_s;   // fr0gOS 2.14: ground no longer scrolls
    z_ms = ms;
    if (ms - hor_ms >= 33 && (fabsf(roll_s - h_roll) > 0.3f || fabsf(pitch_s - h_pitch) > 0.3f || armed)) {
        hor_ms = ms;
        h_roll = roll_s;
        h_pitch = pitch_s;
        hor_dirty = true;
    }
    const float pct = clampf((D.cv - 340) / 75.0f);
    int mavg = 0;
    for (int i = 0; i < 4; i++)
        mavg += D.mot[i] / 4;
    static const int MORD[4] = {3, 1, 2, 0};   // FL FR RL RR -> Betaflight motors 4 2 3 1
    static const char *MN[4] = {"FL", "FR", "RL", "RR"};

    const char *nm = D.name;
    if (nm[0] == 'M' && nm[1] == 'K')
        nm += nm[2] == '.' ? 3 : 2;
    char head[24], volt[12], vbar[24], ma[24], lq[16], lqbar[24], lg[4][24], tim[12], stat[24], mode[20], mr[4][28], thr[8],
        thrbar[24], att[20];
    snprintf(head, sizeof(head), "FR0G://%s", nm);
    snprintf(volt, sizeof(volt), "%d.%02dV", D.cv / 100, D.cv % 100);
    tbar(vbar, sizeof(vbar), 14, pct, '#');
    snprintf(ma, sizeof(ma), "%4dMAH %2d.%dA", D.mah, D.da / 10, D.da % 10);
    snprintf(lq, sizeof(lq), "LQ %3d%%", D.lq);
    tbar(lqbar, sizeof(lqbar), 14, D.lq / 100.0f, '|');
    for (int i = 0; i < 4; i++) {
        if (i < n_ev && ms - EV[i].born < 30000)
            snprintf(lg[i], sizeof(lg[i]), "> %s %s", EV[i].e, EV[i].v);
        else
            lg[i][0] = '\0';
    }
    snprintf(tim, sizeof(tim), "%02d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
    snprintf(stat, sizeof(stat), "%s %s", armed ? "[ARMED]" : "[SAFE] ", air ? "[AIR]" : "[---]");
    snprintf(mode, sizeof(mode), "MODE: %s", (D.flags & 8) ? "ANGLE" : (D.flags & 16) ? "HORIZON" : "ACRO");
    bool lag[4];
    for (int k = 0; k < 4; k++) {
        const int r = D.mot[MORD[k]];
        char b[16];
        tbar(b, sizeof(b), 8, r / mfull, '=');
        snprintf(mr[k], sizeof(mr[k]), "%s%s%3d.%d", MN[k], b, r / 1000, (r % 1000) / 100);
        lag[k] = armed && mavg > 3000 && r < mavg * 85 / 100;
    }
    snprintf(thr, sizeof(thr), "%3d%%", (int)lrintf(thr_s));
    tbar(thrbar, sizeof(thrbar), 14, thr_s / 100.0f, '#');
    snprintf(att, sizeof(att), "R%+04d P%+04d", (int)lrintf(roll_s), (int)lrintf(pitch_s));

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
    const bool wcrit = D.wsev >= 3 || core_temp(shown) >= 0;
    char wt[24], wh[40], wtt[32];
    wrn_map(shown, wt, sizeof(wt), wh, sizeof(wh));
    snprintf(wtt, sizeof(wtt), "!! %s !!", wt);
    const bool flash = (ms / 250) % 2;

    // card: typed in, then gone
    const char *CL[3] = {"> LIKE & SUBSCRIBE <3", "youtube.com/@fr0gzerofpv", "github.com/fr0gzero"};
    const float ct_s = card_t / 1000.0f;
    const bool cshow = card_t >= 0 && ct_s < 8.0f;
    int ctyped = cshow ? (int)(ct_s * 40) : 0;   // characters revealed so far

    // boot: typed terminal
    char bl[7][56];
    snprintf(bl[0], sizeof(bl[0]), "%s // %s", BOOT.title, BOOT.craft);
    for (int i = 0; i < 4; i++) {
        if (i < BOOT.n) {
            char dots[24];
            int nd = 15 - (int)strlen(BOOT.line[i]);
            if (nd < 2)
                nd = 2;
            memset(dots, '.', (size_t)nd);
            dots[nd] = '\0';
            snprintf(bl[1 + i], sizeof(bl[1 + i]), "%s %s %s", BOOT.line[i], dots, BOOT.val[i]);
        } else
            bl[1 + i][0] = '\0';
    }
    bl[5][0] = '\0';
    snprintf(bl[6], sizeof(bl[6]), "> fly it, break it, fix it, send it again%s", flash ? "_" : " ");

    // goggle status lines, 18 chars max
    char gl[5][24];
    if (FG.vlq >= 0)
        snprintf(gl[0], sizeof(gl[0]), "VID %-3s VLQ %d", FG.ch, FG.vlq);
    else
        snprintf(gl[0], sizeof(gl[0]), "VID %-3s NO LINK", FG.ch);
    snprintf(gl[1], sizeof(gl[1]), "ANT %d %d %d %d", FG.ant[0], FG.ant[1], FG.ant[2], FG.ant[3]);
    snprintf(gl[2], sizeof(gl[2]), "%s%s", FG.nosd ? "NO SD   " : FG.rec ? (flash ? "REC *   " : "REC     ") : "DVR OFF ", FG.llock ? "LOCK" : "");
    snprintf(gl[3], sizeof(gl[3]), "GOG %-6s %s", FG.gbat, FG.clock);
    if (FG.vrx_hot)
        snprintf(gl[4], sizeof(gl[4]), "%s", flash ? "VRX HOT!" : "");
    else if (FG.vtx_temp) {
        char tb[16];
        tbar(tb, sizeof(tb), 8, FG.vtx_temp / 8.0f, '#');
        snprintf(gl[4], sizeof(gl[4]), "VTX %s", tb);
    } else
        gl[4][0] = '\0';
    const bool gl_hot[5] = {FG.vlq >= 0 && FG.vlq <= 3, false, FG.nosd || FG.rec, FG.gbat_low, FG.vrx_hot || FG.vtx_temp >= 7};

    for (int f = 0; f < 2; f++) {
        if (!m_created[f])
            continue;
        am_t *u = &M[f];
        const float s = u->s;
        set_txt(u->head, head);
        set_txt(u->sub, !strcmp(nm, "5-1") ? "MOBULA8 HDZERO" : "HDZERO");
        set_txt(u->volt, volt);
        set_tc(u->volt, fr0g_batt_col(A_ON, ms));
        set_txt(u->vbar, vbar);
        set_txt(u->mahamp, ma);
        set_txt(u->lq, lq);
        set_tc(u->lq, D.lq < 70 ? A_HOT : A_ON);
        set_txt(u->lqbar, lqbar);
        for (int i = 0; i < 4; i++) {
            set_txt(u->log[i], lg[i]);
            set_tc(u->log[i], lv_color_mix(A_ON, A_BLK, (uint8_t)(255 - i * 55)));
        }
        set_hidden(u->cursor, (ms / 500) % 2);
        set_txt(u->tim, tim);
        set_txt(u->status, stat);
        set_tc(u->status, armed ? A_BRIGHT : A_ON);
        set_txt(u->mode, mode);
        for (int k = 0; k < 4; k++) {
            set_txt(u->mrow[k], mr[k]);
            set_tc(u->mrow[k], lag[k] ? A_HOT : A_ON);
        }
        set_txt(u->thr, thr);
        set_txt(u->thrbar, thrbar);
        if (hor_dirty)
            hor_draw(u, roll_s, pitch_s, zoff);
        set_txt(u->att, att);
        for (int i = 0; i < 5; i++) {
            set_txt(u->gog[i], gl[i]);
            set_tc(u->gog[i], gl_hot[i] ? A_HOT : A_ON);
        }
        // sticks
        const int in = u->stk_sz - (int)(16 * s);
        for (int k = 0; k < 2; k++) {
            for (int i = 0; i < 10; i++)
                lv_obj_set_pos(u->trail[k][i], u->stk_x[k] + (int)(8 * s) + (int)(trail[k][i][0] * in),
                               u->stk_y + (int)(8 * s) + (int)((1 - trail[k][i][1]) * in));
            const int px = u->stk_x[k] + (int)(8 * s) + (int)(st[k * 2] / 199.0f * in);
            const int py = u->stk_y + (int)(8 * s) + (int)((1 - st[k * 2 + 1] / 199.0f) * in);
            const lv_font_t *fb = lv_obj_get_style_text_font(u->cur[k], 0);
            lv_obj_set_pos(u->cur[k], px - (int)(8 * s), py - fb->line_height / 2);
        }
        // warning box
        for (int k = 0; k < 2; k++)
            set_hidden(u->edge[k], !(wshow && wcrit && flash));
        set_hidden(u->wrn, !wshow);
        if (wshow) {
            set_txt(u->wrn_t, wtt);
            set_txt(u->wrn_h, wh);
            const bool inv = wcrit && flash;   // critical: flashing inverse video
            set_bg(u->wrn, inv ? A_HOT : A_BLK);
            set_tc(u->wrn_t, inv ? A_BLK : wcrit ? A_HOT : A_ON);
            set_tc(u->wrn_h, inv ? A_BLK : A_DIM);
        }
        // card
        set_hidden(u->card, !cshow);
        if (cshow) {
            int left = ctyped;
            for (int i = 0; i < 3; i++) {
                char b[32];
                const int n = (int)strlen(CL[i]);
                const int k = left < 0 ? 0 : left > n ? n : left;
                memcpy(b, CL[i], (size_t)k);
                b[k] = '\0';
                set_txt(u->c_l[i], b);
                left -= n;
            }
        }
        // boot
        set_hidden(u->boot, !BOOT.show);
        if (BOOT.show)
            for (int i = 0; i < 7; i++) {
                const bool on = (i == 0 && BOOT.visible >= -1) || (i >= 1 && i <= 4 && BOOT.visible > i - 1) || (i == 6 && BOOT.visible > BOOT.n);
                set_txt(u->b_l[i], on ? bl[i] : "");
                if (i >= 1 && i <= 4)
                    set_tc(u->b_l[i], BOOT.ok[i - 1] ? A_ON : A_HOT);
            }
    }
}
