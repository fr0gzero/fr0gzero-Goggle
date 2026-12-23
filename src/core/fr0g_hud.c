#include "fr0g_hud.h"
#include "fr0g_hud_int.h"
#include "core/app_state.h"
#include "core/fr0g_note.h"
#include "ui/page_common.h"
#include "ui/ui_porting.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#define FR0G_PARKED 0   // 6.0: Gouache, Amber, Arcade, Swiss, Pit, the analog themes, Pinball, Old Navy, Scope

/*
 * fr0gOS 2.2 goggle HUD - "Science Teal" LCARS.
 * Packet (OSD row 17, font page 1; each value cell 0x30 + v, v = 0..199; two-cell values hi * 200 + lo):
 *   col 0:  0xFC, severity, Betaflight warning text (15)
 *   col 17: 0xFE, yaw, throttle, roll, pitch (0..199)
 *   col 23: 0xFD, cell cV (2), current dA (2), mAh (2), LQ %, throttle %, RPM / 200, G x10, armed tenths (2),
 *           flags (1 armed, 2 batt warn, 4 batt crit, 8 angle, 16 horizon, 32 air), craft name (6)
 */
#define ROW 17
#define STK_COL 17
#define STK_LEN 5
#define DAT_COL 23
#define DAT_LEN 20
#define MARK_STK (0x100 + 0xFE)
#define MARK_DAT (0x100 + 0xFD)
#define WRN_COL 0
#define WRN_LEN 17
#define MARK_WRN (0x100 + 0xFC)

// Science Teal (Mega Drive levels 0,52,87,116,144,172,206,255)
#define C_FRAME lv_color_hex(0x00CEAC)
#define C_FRAME2 lv_color_hex(0x74ACAC)
#define C_ACC lv_color_hex(0x90FFCE)
#define C_LAB lv_color_hex(0x749090)
#define C_VAL lv_color_hex(0x90FFCE)
#define C_VAL2 lv_color_hex(0xFFAC74)
#define C_OK lv_color_hex(0x00CE57)
#define C_WARN lv_color_hex(0xFFCE00)
#define C_RED lv_color_hex(0xCE0000)
#define C_AIR lv_color_hex(0x90FFCE)
#define C_MODE lv_color_hex(0xCECEAC)
#define C_THR lv_color_hex(0x00AC90)
#define C_WHT lv_color_hex(0xFFFFFF)
#define C_BLK lv_color_hex(0x000000)
#define C_HEART lv_color_hex(0xFF5757)
#define DIM(c, k) lv_color_mix((c), C_BLK, (k))   // k/255 of the colour, opaque

LV_FONT_DECLARE(fr0g_cbl_22); LV_FONT_DECLARE(fr0g_cbl_33);
LV_FONT_DECLARE(fr0g_cbl_34); LV_FONT_DECLARE(fr0g_cbl_51);
LV_FONT_DECLARE(fr0g_cbl_36); LV_FONT_DECLARE(fr0g_cbl_54);
LV_FONT_DECLARE(fr0g_cbl_26); LV_FONT_DECLARE(fr0g_cbl_39);
LV_FONT_DECLARE(fr0g_cbl_20); LV_FONT_DECLARE(fr0g_cbl_30);
LV_FONT_DECLARE(fr0g_cbl_24);
LV_FONT_DECLARE(fr0g_cb_11); LV_FONT_DECLARE(fr0g_cb_17);
LV_FONT_DECLARE(fr0g_cb_13); LV_FONT_DECLARE(fr0g_cb_20);
LV_FONT_DECLARE(fr0g_cb_12); LV_FONT_DECLARE(fr0g_cb_18);
LV_FONT_DECLARE(fr0g_sb_18); LV_FONT_DECLARE(fr0g_sb_27);
LV_FONT_DECLARE(fr0g_sb_15); LV_FONT_DECLARE(fr0g_sb_23);
LV_FONT_DECLARE(fr0g_b_15); LV_FONT_DECLARE(fr0g_b_23);

enum { F_IDLE, F_BLINK, F_BLINKH, F_GL, F_GR, F_GU, F_GD, F_GRIN, F_EXCL, F_HURT, F_KO, F_PUMPED, F_DIZZY, F_N };
LV_IMG_DECLARE(fr0g_frog_idle); LV_IMG_DECLARE(fr0g_frog_blink); LV_IMG_DECLARE(fr0g_frog_blinkH);
LV_IMG_DECLARE(fr0g_frog_glanceL); LV_IMG_DECLARE(fr0g_frog_glanceR); LV_IMG_DECLARE(fr0g_frog_glanceU);
LV_IMG_DECLARE(fr0g_frog_glanceD); LV_IMG_DECLARE(fr0g_frog_grin); LV_IMG_DECLARE(fr0g_frog_exclgrin);
LV_IMG_DECLARE(fr0g_frog_hurt); LV_IMG_DECLARE(fr0g_frog_ko); LV_IMG_DECLARE(fr0g_frog_pumped);
LV_IMG_DECLARE(fr0g_frog_dizzy); LV_IMG_DECLARE(fr0g_heart);
#if FR0G_PARKED
static const lv_img_dsc_t *FROG[F_N] = {&fr0g_frog_idle, &fr0g_frog_blink, &fr0g_frog_blinkH, &fr0g_frog_glanceL,
                                        &fr0g_frog_glanceR, &fr0g_frog_glanceU, &fr0g_frog_glanceD, &fr0g_frog_grin,
                                        &fr0g_frog_exclgrin, &fr0g_frog_hurt, &fr0g_frog_ko, &fr0g_frog_pumped, &fr0g_frog_dizzy};
#else   // 6.1: the 2.x HUD never shows now; one face keeps it working and frees ~1.9 MB for 5-1's Arcade frog
static const lv_img_dsc_t *FROG[F_N] = {&fr0g_frog_idle, &fr0g_frog_idle, &fr0g_frog_idle, &fr0g_frog_idle,
                                        &fr0g_frog_idle, &fr0g_frog_idle, &fr0g_frog_idle, &fr0g_frog_idle,
                                        &fr0g_frog_idle, &fr0g_frog_idle, &fr0g_frog_idle, &fr0g_frog_idle, &fr0g_frog_idle};
#endif

#define NSEG 12
#define NFLOAT 5
#define NTRAIL 12
#define NHIST 120   // graph: 30 s at 4 Hz
#define NMSEG 16
static lv_color_t seg_col(int k, bool lit) {
    const lv_color_t c = k < 2 ? C_RED : k < 4 ? C_WARN : C_OK;
    return lit ? c : DIM(c, 56);
}

typedef struct {
    float s;
    lv_obj_t *root, *frog, *name, *model;
    lv_obj_t *volt, *pct, *seg[NSEG], *mah, *amp;
    lv_obj_t *graph;
    lv_color_t *gbuf;
    int gw, gh;
    lv_obj_t *lg_bar[NLOG], *lg_t[NLOG], *lg_e[NLOG], *lg_v[NLOG];
    int lg_x[4];
    lv_obj_t *gim[2], *gdot[2], *trail[2][NTRAIL], *gval[2][2];
    int gim_in, gim_pad;
    lv_obj_t *tim, *blk[3], *blk_txt[3];
    lv_obj_t *thr_fill, *thr_pct, *rpm_val;
    int bar_h;
    lv_obj_t *mseg[4][NMSEG], *mval[4];
    lv_obj_t *ball, *att;
    lv_color_t *ball_buf, *ball_tpl;
    int ball_r, ball_cs;
    lv_obj_t *wrn, *wcap[2], *wmain, *wrn_txt, *hint, *hint_txt, *edge[2];
    const lv_font_t *f_wrn, *f_hint;
    int wrn_y;
    lv_obj_t *card, *c_title, *c_heart, *c_yt, *c_gh, *c_float[NFLOAT];
    lv_obj_t *boot, *b_title, *b_craft, *b_line[4], *b_val[4], *b_motto;
    int card_y, heart_x, heart_y;
} hud_t;

static hud_t U[2];
static bool created[2];
static lv_timer_t *timer;
static void tick(lv_timer_t *tm);
static float render_ms = 20;   // smoothed full-screen redraw time, from LVGL
static void hud_monitor(lv_disp_drv_t *drv, uint32_t time, uint32_t px) {
    (void)drv, (void)px;
    render_ms += ((float)time - render_ms) * 0.1f;
}
static lv_obj_t *diag[2];
static lv_color_t gbuf_hd[136 * 82], gbuf_fhd[204 * 123];
static lv_color_t ball_hd[132 * 132], ball_fhd[198 * 198], tpl_hd[132 * 132], tpl_fhd[198 * 198];

fr0g_data_t D = {.stk = {100, 0, 100, 100}, .alt_dm = -999999};
static volatile uint32_t seen_ms;

static uint32_t now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint32_t)(tv.tv_sec * 1000u + tv.tv_usec / 1000u);
}
static float clampf(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

// ---------------- small helpers ----------------
static lv_obj_t *box(lv_obj_t *p) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}
// a flat, opaque LCARS block
static lv_obj_t *fill(lv_obj_t *p, int x, int y, int w, int h, lv_color_t c, int r) {
    lv_obj_t *o = box(p);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, r, 0);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}
// a transparent strip whose children are clipped to its pill ends (LCARS end caps; gaps show the picture)
static lv_obj_t *strip(lv_obj_t *p, int h) {
    lv_obj_t *o = box(p);
    lv_obj_set_height(o, h);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(o, true, 0);
    return o;
}
static lv_obj_t *text(lv_obj_t *p, const lv_font_t *f, lv_color_t c, const char *s) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, s ? s : "");
    return l;
}
// put a label's baseline at y, x as its left (mode 0), right (1) or centre (2) edge, inside a bar of width g_bar
static int g_bar;
static void at(lv_obj_t *l, int x, int base, int mode) {
    const lv_font_t *f = lv_obj_get_style_text_font(l, 0);
    const int top = base - (f->line_height - f->base_line);
    if (mode == 0)
        lv_obj_align(l, LV_ALIGN_TOP_LEFT, x, top);
    else if (mode == 1)
        lv_obj_align(l, LV_ALIGN_TOP_RIGHT, x - g_bar, top);
    else
        lv_obj_align(l, LV_ALIGN_TOP_MID, x - g_bar / 2, top);
}
// only touch LVGL when something really changed (every touch is a redraw)
static void set_txt(lv_obj_t *l, const char *s) {
    if (strcmp(lv_label_get_text(l), s) != 0)
        lv_label_set_text(l, s);
}
static void set_bg(lv_obj_t *o, lv_color_t c) {
    if (lv_obj_get_style_bg_color(o, 0).full != c.full)
        lv_obj_set_style_bg_color(o, c, 0);
}
static void set_tc(lv_obj_t *o, lv_color_t c) {
    if (lv_obj_get_style_text_color(o, 0).full != c.full)
        lv_obj_set_style_text_color(o, c, 0);
}
static void set_hidden(lv_obj_t *o, bool h) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        if (h)
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}

// ---------------- artificial horizon ----------------
static void ball_template(hud_t *u) {   // ring + bank scale, drawn once
    const int cs = u->ball_cs, r = u->ball_r, c = cs / 2;
    u->ball_tpl = u->ball_buf == ball_hd ? tpl_hd : tpl_fhd;
    lv_color_t *b = u->ball_tpl;
    static const int TICK[] = {-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60};
    const float s = u->s;
    for (int y = 0; y < cs; y++)
        for (int x = 0; x < cs; x++) {
            const float dx = x - c + 0.5f, dy = y - c + 0.5f, d = sqrtf(dx * dx + dy * dy);
            lv_color_t col = C_BLK;
            // anti-aliased ring
            const float ring = 1.1f * s - fabsf(d - (r - 0.1f * s));
            if (ring > -1.0f)
                col = lv_color_mix(C_FRAME2, C_BLK, (uint8_t)(255 * clampf(ring + 1.0f) ));
            else if (d > r + 2 * s) {
                const float a = atan2f(dx, -dy) * 57.2958f;
                for (size_t i = 0; i < sizeof(TICK) / sizeof(TICK[0]); i++) {
                    const float len = (TICK[i] % 30 == 0 ? 9 : 5) * s;
                    if (d <= r + 2 * s + len && fabsf(a - TICK[i]) * 0.01745f * d < 1.0f * s)
                        col = C_FRAME2;
                }
            }
            b[y * cs + x] = col;
        }
}
// synthetic-vision horizon ball: sky gradient, a perspective ground grid that scrolls with the throttle, white horizon,
// pitch ladder (solid above the horizon, dashed below), bank pointer riding the horizon. pitch: nose up positive.
static void ball_draw(hud_t *u, float roll, float pitch, float zoff) {
    const int cs = u->ball_cs, r = u->ball_r, c = cs / 2;
    lv_color_t *b = u->ball_buf;
    memcpy(b, u->ball_tpl, sizeof(lv_color_t) * cs * cs);
    const float s = u->s, ppd = r / 40.0f, ri = r - 1.2f * s;
    const float sn = sinf(roll * 0.01745f), cn = cosf(roll * 0.01745f), h = pitch * ppd;
    const lv_color_t sky_lo = DIM(C_FRAME, 120), sky_hi = lv_color_hex(0x001A2A), gnd = lv_color_hex(0x06140F),
                     grid = C_FRAME, lad = lv_color_hex(0xDDDDDD);
    const float aptr = -roll, focal = 1.4f * r;
    for (int y = c - r; y < c + r; y++)
        for (int x = c - r; x < c + r; x++) {
            const float dx = x - c + 0.5f, dy = y - c + 0.5f, d2 = dx * dx + dy * dy;
            if (d2 > ri * ri)
                continue;
            const float d = sqrtf(d2);
            // horizon frame: u along the horizon, v down from it; rolling right turns the horizon anticlockwise
            const float v = dx * sn + dy * cn, uu = dx * cn - dy * sn, below = v - h;
            lv_color_t col;
            if (below < 0) {
                col = lv_color_mix(sky_hi, sky_lo, (uint8_t)(255 * clampf(-below / (1.2f * r))));
            } else {
                // ground plane: depth from the screen row, x from the column; grid every 1 unit, fading with distance
                const float depth = focal / (below + 0.6f * s);
                const float gx = uu * depth / focal * 3.0f, gz = depth * 0.5f + zoff;
                const float lw = 0.035f + depth * 0.012f;
                const float fx = fabsf(gx - roundf(gx)), fz = fabsf(gz - roundf(gz));
                const float fade = clampf(1.6f / depth);
                col = gnd;
                if ((fx < lw || fz < lw) && depth < 7.0f)
                    col = lv_color_mix(grid, gnd, (uint8_t)(40 + 170 * fade));
            }
            if (fabsf(below) < 0.9f * s)
                col = C_WHT;
            else
                for (int p = -20; p <= 20; p += 10) {
                    if (!p)
                        continue;
                    const float half = (p == 10 || p == -10 ? 0.18f : 0.28f) * r;
                    const bool dash = p < 0 && fmodf(fabsf(uu) + 100.0f, 6.0f * s) > 3.5f * s;   // below the horizon: dashed
                    if (fabsf(v - (h - p * ppd)) < 0.6f * s && fabsf(uu) < half && fabsf(uu) > 0.06f * r && !dash)
                        col = lad;
                }
            // bank pointer, rides with the horizon
            if (d > r - 13 * s && d < r - 3 * s) {
                float a = atan2f(dx, -dy) * 57.2958f - aptr;
                while (a > 180) a -= 360;
                while (a < -180) a += 360;
                if (fabsf(a) * 0.01745f * d < (r - 3 * s - d) * 0.5f)
                    col = C_WARN;
            }
            if (d > ri - 1.0f)   // soften the edge into the ring
                col = lv_color_mix(b[y * cs + x], col, (uint8_t)(255 * clampf(d - (ri - 1.0f))));
            b[y * cs + x] = col;
        }
    lv_obj_invalidate(u->ball);
}

// ---------------- create ----------------
static void make_gimbal(hud_t *u, lv_obj_t *bar, int k, int x, int y, const char *l_top, const char *l_bot, float s) {
#define S(v) ((int)lrintf((v) * s))
    const int sz = S(128), L = S(14), t = S(2);
    lv_obj_t *g = box(bar);
    lv_obj_set_pos(g, x, y);
    lv_obj_set_size(g, sz, sz);
    // corner brackets only
    fill(g, 0, 0, L, t, C_FRAME2, 0);
    fill(g, 0, 0, t, L, C_FRAME2, 0);
    fill(g, sz - L, 0, L, t, C_FRAME2, 0);
    fill(g, sz - t, 0, t, L, C_FRAME2, 0);
    fill(g, 0, sz - t, L, t, C_FRAME2, 0);
    fill(g, 0, sz - L, t, L, C_FRAME2, 0);
    fill(g, sz - L, sz - t, L, t, C_FRAME2, 0);
    fill(g, sz - t, sz - L, t, L, C_FRAME2, 0);
    const int hl = s > 1.2f ? 2 : 1;
    fill(g, S(8), sz / 2, sz - S(16), hl, DIM(C_FRAME2, 90), 0);
    fill(g, sz / 2, S(8), hl, sz - S(16), DIM(C_FRAME2, 90), 0);
    for (int i = 0; i < NTRAIL; i++) {
        const int d = S(2) + (S(6) * i) / NTRAIL;
        lv_obj_t *o = fill(g, 0, 0, d, d, lv_color_mix(C_ACC, C_BLK, (uint8_t)(30 + 170 * i / NTRAIL)), LV_RADIUS_CIRCLE);
        u->trail[k][i] = o;
    }
    lv_obj_t *dot = fill(g, 0, 0, S(14), S(14), C_WHT, LV_RADIUS_CIRCLE);
    lv_obj_t *core = fill(dot, 0, 0, S(6), S(6), C_ACC, LV_RADIUS_CIRCLE);
    lv_obj_center(core);
    u->gim[k] = g;
    u->gdot[k] = dot;
    const lv_font_t *f = s > 1.2f ? &fr0g_cb_17 : &fr0g_cb_11;
    at(text(bar, f, C_LAB, l_top), x, y - S(4), 0);
    at(text(bar, f, C_LAB, l_bot), x, y + sz + S(14), 0);
    u->gval[k][0] = text(bar, f, C_VAL, "");
    at(u->gval[k][0], x + sz, y - S(4), 1);
    u->gval[k][1] = text(bar, f, C_VAL, "");
    at(u->gval[k][1], x + sz, y + sz + S(14), 1);
#undef S
}

// nothing here scrolls: without this, where the scrollbars would go is worked out for every box in every picture
static void still(lv_obj_t *o) {
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++)
        still(lv_obj_get_child(o, (int32_t)i));
}
void fr0g_hud_create(uint8_t fhd, lv_obj_t *parent) {
    hud_t *u = &U[fhd];
    const float s = fhd ? 1.5f : 1.0f;
    u->s = s;
#define S(v) ((int)lrintf((v) * s))
    const int SW = fhd ? 1920 : 1280, SH = fhd ? 1080 : 720, BAR = S(160);
    g_bar = BAR;
    const lv_font_t *f_name = fhd ? &fr0g_cbl_33 : &fr0g_cbl_22, *f_volt = fhd ? &fr0g_cbl_51 : &fr0g_cbl_34,
                    *f_tim = fhd ? &fr0g_cbl_54 : &fr0g_cbl_36, *f_pct = fhd ? &fr0g_cbl_39 : &fr0g_cbl_26,
                    *f_rpm = fhd ? &fr0g_cbl_30 : &fr0g_cbl_20, *f_lab = fhd ? &fr0g_cb_17 : &fr0g_cb_11,
                    *f_blk = fhd ? &fr0g_cb_20 : &fr0g_cb_13, *f_val = fhd ? &fr0g_sb_27 : &fr0g_sb_18,
                    *f_small = fhd ? &fr0g_sb_23 : &fr0g_sb_15;

    u->root = box(parent);
    lv_obj_set_size(u->root, SW, SH);
    // the OSD screen has theme padding; sit the HUD on the real screen edges
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));

    // ================= left bar =================
    lv_obj_t *L = fill(u->root, 0, 0, BAR, SH, C_BLK, 0);
    u->frog = lv_img_create(L);
    lv_img_set_src(u->frog, FROG[F_IDLE]);
    lv_img_set_antialias(u->frog, true);
    lv_img_set_pivot(u->frog, 0, 0);
    lv_img_set_zoom(u->frog, (uint16_t)lrintf(256.0f * S(112) / 210.0f));
    lv_obj_set_pos(u->frog, S(10), S(8));
    const int fy = S(8) + S(102);
    // craft name: LCARS block flush to the left screen edge (clipped flat by the bar), rounded right end
    lv_obj_t *nb = fill(L, -S(20), fy + S(8), BAR - S(8) + S(20), S(28), C_FRAME, LV_RADIUS_CIRCLE);
    u->name = text(nb, f_name, C_BLK, "");
    lv_obj_align(u->name, LV_ALIGN_LEFT_MID, S(20) + S(12), 0);
    u->model = text(nb, f_lab, C_BLK, "");
    lv_obj_align(u->model, LV_ALIGN_RIGHT_MID, -S(12), 0);
    // battery
    const int by = fy + S(50);
    u->volt = text(L, f_volt, C_WHT, "");
    at(u->volt, S(12), by + S(30), 0);
    at(text(L, f_lab, C_LAB, "V"), S(12) + lv_txt_get_width("4.02", 4, f_volt, 0, LV_TEXT_FLAG_NONE) + S(3), by + S(30), 0);
    u->pct = text(L, f_val, C_VAL, "");
    at(u->pct, BAR - S(12), by + S(30), 1);
    const int gy = by + S(40), gap = S(3);
    for (int k = 0; k < NSEG; k++) {
        const int x0 = S(12) + (k * (BAR - S(24) + gap)) / NSEG, x1 = S(12) + ((k + 1) * (BAR - S(24) + gap)) / NSEG - gap;
        u->seg[k] = fill(L, x0, gy, x1 - x0, S(12), seg_col(k, false), S(3));
    }
    u->mah = text(L, f_val, C_WHT, "");
    at(u->mah, S(12), gy + S(34), 0);
    at(text(L, f_lab, C_LAB, "MAH"), S(54), gy + S(34), 0);
    u->amp = text(L, f_val, C_VAL2, "");
    at(u->amp, BAR - S(12), gy + S(34), 1);
    // graph: link quality (line) over amps (filled), last 30 s
    const int gy2 = gy + S(50);
    fill(L, S(12), gy2, BAR - S(24), S(3), C_FRAME2, 0);
    at(text(L, f_lab, C_VAL, "LINK"), S(12), gy2 + S(18), 0);
    at(text(L, f_lab, C_VAL2, "AMPS"), S(46), gy2 + S(18), 0);
    at(text(L, f_lab, C_LAB, "30 S"), BAR - S(12), gy2 + S(18), 1);
    u->gw = BAR - S(24);
    u->gh = S(82);
    u->gbuf = fhd ? gbuf_fhd : gbuf_hd;
    u->graph = lv_canvas_create(L);
    lv_canvas_set_buffer(u->graph, u->gbuf, u->gw, u->gh, LV_IMG_CF_TRUE_COLOR);
    lv_canvas_fill_bg(u->graph, C_BLK, LV_OPA_COVER);
    lv_obj_set_pos(u->graph, S(12), gy2 + S(26));
    const int gy3 = gy2 + S(26) + u->gh;
    fill(L, S(12), gy3 + S(6), BAR - S(24), S(2), DIM(C_FRAME2, 128), 0);
    // combat log
    const int ly = gy3 + S(30);
    at(text(L, f_lab, C_LAB, "LOG"), S(12), ly - S(4), 0);
    fill(L, S(40), ly - S(9), BAR - S(52), fhd ? 2 : 1, DIM(C_FRAME2, 100), 0);
    const lv_font_t *f_lt = f_lab, *f_le = fhd ? &fr0g_cb_18 : &fr0g_cb_12, *f_lv = f_lab;
    for (int i = 0; i < NLOG; i++) {
        const int y = ly + S(14) + i * S(24);
        u->lg_bar[i] = fill(L, S(12), y - S(11), S(3), S(14), C_FRAME, 0);
        u->lg_t[i] = text(L, f_lt, C_LAB, "");
        at(u->lg_t[i], S(20), y, 0);
        u->lg_e[i] = text(L, f_le, C_WHT, "");
        at(u->lg_e[i], S(20) + lv_txt_get_width("0:00", 4, f_lt, 0, LV_TEXT_FLAG_NONE) + S(5), y, 0);
        u->lg_v[i] = text(L, f_lv, C_VAL, "");
        at(u->lg_v[i], BAR - S(12), y, 1);
        lv_obj_add_flag(u->lg_bar[i], LV_OBJ_FLAG_HIDDEN);
    }
    u->gim_pad = S(10);
    u->gim_in = S(128) - 2 * S(10);
    make_gimbal(u, L, 0, S(16), SH - S(148), "YAW", "THR", s);

    // ================= right bar =================
    lv_obj_t *R = fill(u->root, SW - BAR, 0, BAR, SH, C_BLK, 0);
    u->tim = text(R, f_tim, C_WHT, "");
    at(u->tim, BAR / 2, S(40), 2);
    // the goggle's burn-in orbit shifts the frame up to 8 px and wraps the right-most columns onto the left edge,
    // so nothing coloured may touch the last 8 px: the flush-right LCARS pieces live in a container that stops short
    lv_obj_t *Ri = box(R);
    lv_obj_set_size(Ri, BAR - S(8), SH);
    const int sy = S(54);
    for (int k = 0; k < 3; k++) {
        // pills with a rounded left end that run off the screen edge (clipped flat by the bar)
        u->blk[k] = fill(Ri, S(8), sy + k * S(28), BAR, S(22), DIM(C_FRAME2, 60), LV_RADIUS_CIRCLE);
        u->blk_txt[k] = text(u->blk[k], f_blk, C_BLK, "");
        lv_obj_align(u->blk_txt[k], LV_ALIGN_RIGHT_MID, -S(26), 0);   // block runs 16 px past the container; text ends 10 px in
    }
    // LCARS elbow: header arm, the vertical arm is the throttle, per-motor segment bars beside it
    const int ey = sy + 3 * S(28) + S(8), armw = S(30), armh = S(14), Rr = S(22), ybot = S(300);
    lv_obj_t *elb = fill(Ri, S(8), ey, BAR + S(60), ybot + S(60) - ey, C_FRAME2, Rr);
    fill(Ri, S(8) + armw, ey + armh, BAR + S(60), ybot + S(120) - ey, C_BLK, Rr / 2);
    lv_obj_t *el = text(elb, f_lab, C_BLK, "THROTTLE / MOTORS");
    lv_obj_align(el, LV_ALIGN_TOP_RIGHT, -(S(60) + S(26)), (armh - lv_font_get_line_height(f_lab)) / 2 + 1);
    const int ry0 = ey + armh + Rr;
    fill(R, S(8), ry0, armw, ybot + S(60) - ry0, C_BLK, 0);
    u->bar_h = ybot - (ry0 + S(4));
    lv_obj_t *tb = fill(R, S(8), ry0 + S(4), armw, u->bar_h, DIM(C_THR, 46), S(6));
    u->thr_fill = fill(tb, 0, 0, armw, 0, C_THR, S(6));
    lv_obj_align(u->thr_fill, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_set_style_border_side(u->thr_fill, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(u->thr_fill, S(3), 0);
    lv_obj_set_style_border_color(u->thr_fill, C_WHT, 0);
    // motors, in frame order FL FR RL RR (Betaflight quad X: 4 2 3 1)
    static const char *MN[4] = {"FL", "FR", "RL", "RR"};
    const int mx0 = S(8) + armw + S(12), mx1 = BAR - S(14), sx0 = mx0 + S(20), sx1 = mx1 - S(28);
    for (int i = 0; i < 4; i++) {
        const int y = ry0 + S(8) + i * S(26);
        at(text(R, f_lab, C_LAB, MN[i]), mx0, y + S(10), 0);
        for (int k = 0; k < NMSEG; k++) {
            const int x0 = sx0 + (k * (sx1 - sx0 + 1)) / NMSEG, x1 = sx0 + ((k + 1) * (sx1 - sx0 + 1)) / NMSEG - 1;
            u->mseg[i][k] = fill(R, x0, y, x1 - x0 > 0 ? x1 - x0 : 1, S(12), DIM(C_FRAME2, 56), 0);
        }
        u->mval[i] = text(R, f_lab, C_WHT, "");
        at(u->mval[i], mx1, y + S(10), 1);
    }
    u->thr_pct = text(R, f_pct, C_WHT, "");
    at(u->thr_pct, S(8), ybot + S(30), 0);
    at(text(R, f_lab, C_LAB, "THROTTLE"), S(8), ybot + S(44), 0);
    u->rpm_val = text(R, f_rpm, C_FRAME2, "");
    at(u->rpm_val, mx1, ybot + S(30), 1);
    at(text(R, f_lab, C_LAB, "K RPM AVG"), mx1, ybot + S(44), 1);
    // artificial horizon ball
    u->ball_r = S(54);
    u->ball_cs = 2 * (u->ball_r + S(12));
    u->ball_buf = fhd ? ball_fhd : ball_hd;
    u->ball = lv_canvas_create(R);
    lv_canvas_set_buffer(u->ball, u->ball_buf, u->ball_cs, u->ball_cs, LV_IMG_CF_TRUE_COLOR);
    const int bcx = S(78), bcy = ybot + S(146);
    lv_obj_set_pos(u->ball, bcx - u->ball_cs / 2, bcy - u->ball_cs / 2);
    ball_template(u);
    ball_draw(u, 0, 0, 0);
    {   // fixed aircraft symbol
        const int r = u->ball_r, t = S(3);
        fill(R, bcx - r * 55 / 100, bcy - t / 2, r * 37 / 100, t, C_WARN, 0);
        fill(R, bcx + r * 18 / 100, bcy - t / 2, r * 37 / 100, t, C_WARN, 0);
        fill(R, bcx - S(3), bcy - S(3), S(6), S(6), C_WARN, LV_RADIUS_CIRCLE);
    }
    u->att = text(R, f_lab, C_VAL, "");
    at(u->att, bcx, bcy + u->ball_r + S(26), 2);
    make_gimbal(u, R, 1, BAR - S(144), SH - S(148), "ROLL", "PITCH", s);

    // ================= over the picture =================
    for (int k = 0; k < 2; k++) {
        u->edge[k] = fill(u->root, k == 0 ? BAR : SW - BAR - S(5), 0, S(5), SH, C_RED, 0);
        lv_obj_add_flag(u->edge[k], LV_OBJ_FLAG_HIDDEN);
    }
    // warning: LCARS strip [cap][ TITLE ][cap] + a small black chip with the hint underneath
    u->wrn_y = S(18);
    u->wrn = strip(u->root, S(34));
    u->wcap[0] = fill(u->wrn, 0, 0, S(40), S(34), C_WARN, 0);
    u->wmain = fill(u->wrn, 0, 0, S(100), S(34), C_WARN, 0);
    u->wcap[1] = fill(u->wrn, 0, 0, S(40), S(34), C_WARN, 0);
    u->f_wrn = fhd ? &fr0g_cbl_36 : &fr0g_cbl_24;
    u->wrn_txt = text(u->wmain, u->f_wrn, C_BLK, "");
    lv_obj_center(u->wrn_txt);
    lv_obj_add_flag(u->wrn, LV_OBJ_FLAG_HIDDEN);
    u->f_hint = fhd ? &fr0g_b_23 : &fr0g_b_15;
    u->hint = fill(u->root, 0, 0, S(100), S(24), C_BLK, LV_RADIUS_CIRCLE);
    u->hint_txt = text(u->hint, u->f_hint, C_WHT, "");
    lv_obj_center(u->hint_txt);
    lv_obj_add_flag(u->hint, LV_OBJ_FLAG_HIDDEN);

    // like & subscribe: [cap] [ LIKE & SUBSCRIBE ] [heart] [ links ] [cap]
    const lv_font_t *f_card = f_rpm;
    const int ch = S(36), cg = S(6), cap = S(30);
    const char *T = "LIKE & SUBSCRIBE", *YT = "youtube.com/@fr0gzerofpv", *GH = "github.com/fr0gzero";
    const int tw = lv_txt_get_width(T, strlen(T), f_card, 0, LV_TEXT_FLAG_NONE) + S(32);
    const int yw = lv_txt_get_width(YT, strlen(YT), f_small, 0, LV_TEXT_FLAG_NONE);
    const int gw = lv_txt_get_width(GH, strlen(GH), f_small, 0, LV_TEXT_FLAG_NONE);
    const int lw = (yw > gw ? yw : gw) + S(22), hw = S(40);
    const int cw = cap + cg + tw + cg + hw + cg + lw + cg + cap;
    u->card = strip(u->root, ch);
    lv_obj_set_width(u->card, cw);
    u->card_y = SH - ch - S(34);
    lv_obj_set_pos(u->card, (SW - cw) / 2, u->card_y);
    int x = 0;
    fill(u->card, x, 0, cap, ch, C_FRAME, 0);
    x += cap + cg;
    lv_obj_t *tbk = fill(u->card, x, 0, tw, ch, C_AIR, 0);
    u->c_title = text(tbk, f_card, C_BLK, T);
    lv_obj_center(u->c_title);
    x += tw + cg;
    lv_obj_t *hb = fill(u->card, x, 0, hw, ch, C_RED, 0);
    u->heart_x = x + hw / 2;
    u->heart_y = ch / 2;
    x += hw + cg;
    lv_obj_t *lb = fill(u->card, x, 0, lw, ch, DIM(C_FRAME2, 64), 0);
    x += lw + cg;
    fill(u->card, x, 0, cap, ch, C_FRAME2, 0);
    for (int i = 0; i < NFLOAT; i++) {
        lv_obj_t *h = lv_img_create(u->root);   // on the root so they can float up out of the strip
        lv_img_set_src(h, &fr0g_heart);
        lv_img_set_antialias(h, true);
        lv_obj_set_style_img_recolor_opa(h, LV_OPA_COVER, 0);
        lv_obj_set_style_img_recolor(h, i % 3 == 0 ? C_HEART : i % 3 == 1 ? C_ACC : C_VAL2, 0);
        lv_obj_add_flag(h, LV_OBJ_FLAG_HIDDEN);
        u->c_float[i] = h;
    }
    u->c_heart = lv_img_create(hb);
    lv_img_set_src(u->c_heart, &fr0g_heart);
    lv_img_set_antialias(u->c_heart, true);
    lv_obj_set_style_img_recolor_opa(u->c_heart, LV_OPA_COVER, 0);
    lv_obj_set_style_img_recolor(u->c_heart, C_WHT, 0);
    lv_obj_center(u->c_heart);
    lv_img_set_zoom(u->c_heart, (uint16_t)(256 * S(20) / 48));
    const int lh = lv_font_get_line_height(f_small);
    u->c_yt = text(lb, f_small, C_FRAME2, YT);
    lv_obj_set_pos(u->c_yt, S(11), ch / 2 - lh + 1);
    u->c_gh = text(lb, f_small, DIM(C_FRAME2, 180), GH);
    lv_obj_set_pos(u->c_gh, S(11), ch / 2 - 1);
    lv_obj_add_flag(u->card, LV_OBJ_FLAG_HIDDEN);

    // boot screen: LCARS panel over the picture until first arm
    {
        const int bw = S(440), bh = S(252);
        u->boot = fill(u->root, (SW - bw) / 2, (SH - bh) / 2, bw, bh, C_BLK, S(14));
        fill(u->boot, 0, S(20), bw, S(20), C_FRAME, 0);   // squares off the bottom of the header (drawn under it)
        lv_obj_t *hdr = fill(u->boot, 0, 0, bw, S(40), C_FRAME, S(14));
        u->b_title = text(hdr, u->f_wrn, C_BLK, "");
        lv_obj_align(u->b_title, LV_ALIGN_LEFT_MID, S(18), S(1));
        lv_obj_t *bt = text(hdr, f_blk, C_BLK, "BOOT");
        lv_obj_align(bt, LV_ALIGN_RIGHT_MID, -S(18), 0);
        u->b_craft = text(u->boot, f_val, C_FRAME2, "");
        lv_obj_set_pos(u->b_craft, S(18), S(50));
        fill(u->boot, S(18), S(80), bw - S(36), fhd ? 2 : 1, DIM(C_FRAME2, 110), 0);
        for (int i = 0; i < 4; i++) {
            u->b_line[i] = text(u->boot, f_blk, C_LAB, "");
            lv_obj_set_pos(u->b_line[i], S(18), S(92) + i * S(28));
            u->b_val[i] = text(u->boot, f_blk, C_OK, "");
            lv_obj_align(u->b_val[i], LV_ALIGN_TOP_RIGHT, -S(18), S(92) + i * S(28));
        }
        u->b_motto = text(u->boot, f_small, C_LAB, "fly it, break it, fix it, send it again.");
        lv_obj_align(u->b_motto, LV_ALIGN_BOTTOM_MID, 0, -S(12));
        lv_obj_add_flag(u->boot, LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    created[fhd] = true;
#if FR0G_PARKED   // 6.0: the parked themes are no longer built into the HUD (the app image has an 8 MB ceiling)
    fr0g_gouache_create(fhd, parent);
    fr0g_amber_create(fhd, parent);
    fr0g_arcade_create(fhd, parent);
    fr0g_swiss_create(fhd, parent);
    fr0g_pit_create(fhd, parent);
    fr0g_an_create(fhd, parent);
    fr0g_pinball_create(fhd, parent);
    fr0g_navy_create(fhd, parent);
    fr0g_scope_create(fhd, parent);
#endif
    fr0g_apex_create(fhd, parent);
    {   // analog with no ELRS telemetry yet: say so, with counters, instead of blank bars
        LV_FONT_DECLARE(fr0g_dvb_13);
        LV_FONT_DECLARE(fr0g_dvb_20);
        diag[fhd] = lv_label_create(parent);
        lv_obj_set_style_text_font(diag[fhd], fhd ? &fr0g_dvb_20 : &fr0g_dvb_13, 0);
        lv_obj_set_style_text_color(diag[fhd], lv_color_hex(0xFFD21F), 0);
        lv_obj_set_style_bg_color(diag[fhd], lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(diag[fhd], LV_OPA_COVER, 0);
        lv_obj_set_pos(diag[fhd], S(10) - lv_obj_get_style_pad_left(parent, LV_PART_MAIN), S(10) - lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
        lv_label_set_text(diag[fhd], "");
        lv_obj_add_flag(diag[fhd], LV_OBJ_FLAG_HIDDEN);
    }
    if (!timer) {
        // 4.1: the HUD runs as fast as this goggle can redraw it. LVGL reports how long each full-screen
        // refresh takes; the tick period follows it (16..33 ms, i.e. 60 down to 30 Hz), always leaving the
        // goggle more than half its time for video and DVR (the 3.5 flicker was a timing race, fixed in 3.52)
        timer = lv_timer_create(tick, 33, NULL);
        lv_disp_t *dp = lv_disp_get_default();
        if (dp && dp->driver && !dp->driver->monitor_cb)
            dp->driver->monitor_cb = hud_monitor;
    }
    still(parent);
#undef S
}

// ---------------- frog moods ----------------
static int frog_frame(uint32_t ms, bool armed) {
    static uint32_t until = 0, next = 0, react_until = 0;
    static int cur = F_IDLE, react = -1, seq = 0;
    static bool was_armed = false;
    // reactions first
    if (armed && D.g10 >= 35) {
        react = F_HURT;
        react_until = ms + 600;
    } else if (armed && D.thr >= 90 && (react < 0 || ms >= react_until)) {
        react = F_EXCL;
        react_until = ms + 300;
    }
    if (!armed && was_armed && react == F_HURT && ms < react_until + 400) {
        react = F_KO;               // a big hit and then a disarm: knocked out, then dizzy
        react_until = ms + 1500;
    }
    if (react == F_KO && ms >= react_until) {
        react = F_DIZZY;
        react_until = ms + 1200;
    }
    was_armed = armed;
    if (react >= 0 && ms < react_until)
        return react;
    react = -1;
    // random idle gestures
    if (ms >= until && cur != F_IDLE) {
        cur = F_IDLE;
        next = ms + 900 + (uint32_t)(rand() % 4500);
    }
    if (cur == F_IDLE && ms >= next) {
        static const int pick[] = {F_GL, F_GR, F_GU, F_GD, F_BLINK, F_BLINK, F_GRIN};
        cur = pick[(seq++ * 7 + rand()) % 7];
        until = ms + (cur == F_BLINK ? 120 : cur == F_GRIN ? 600 : 350 + rand() % 300);
    }
    if (cur == F_BLINK && until - ms < 50)
        return F_BLINKH;
    return cur;
}

// ---------------- history graph ----------------
static uint8_t h_lq[NHIST];
static uint16_t h_da[NHIST];
static int h_head;   // next write
static void graph_draw(hud_t *u) {
    const int w = u->gw, h = u->gh;
    lv_color_t *b = u->gbuf;
    const lv_color_t grid = DIM(C_FRAME2, 46), afill = DIM(C_VAL2, 60), aline = C_VAL2, lline = C_VAL;
    int amax = 100;   // >= 10 A full scale, else the peak + 15 %
    for (int i = 0; i < NHIST; i++)
        if (h_da[i] * 115 / 100 > amax)
            amax = h_da[i] * 115 / 100;
    for (int i = 0; i < w * h; i++)
        b[i] = C_BLK;
    for (int k = 1; k < 4; k++) {
        const int y = h * k / 4;
        for (int x = 0; x < w; x++)
            b[y * w + x] = grid;
    }
    int pa = -1, pl = -1;
    for (int x = 0; x < w; x++) {
        const int i = (h_head + (x * (NHIST - 1)) / (w - 1)) % NHIST;   // oldest on the left
        int ya = (h - 1) - (h_da[i] * (h - 1)) / amax;
        if (ya < 0) ya = 0;
        for (int y = ya; y < h; y++)
            b[y * w + x] = afill;
        const int a0 = pa < 0 ? ya : (pa < ya ? pa : ya), a1 = pa < 0 ? ya : (pa > ya ? pa : ya);
        for (int y = a0; y <= a1 && y < h; y++)
            b[y * w + x] = aline;
        pa = ya;
        int yl = 1 + ((100 - h_lq[i]) * (h - 3)) / 100;
        const int l0 = pl < 0 ? yl : (pl < yl ? pl : yl), l1 = pl < 0 ? yl : (pl > yl ? pl : yl);
        for (int y = l0; y <= l1 + 1 && y < h; y++)
            b[y * w + x] = lline;
        pl = yl;
    }
    lv_obj_invalidate(u->graph);
}

// ---------------- combat log ----------------
ev_t EV[NLOG];
int n_ev;
static void log_push(uint32_t ms, const char *e, const char *v, lv_color_t c) {
    memmove(&EV[1], &EV[0], sizeof(ev_t) * (NLOG - 1));
    snprintf(EV[0].e, sizeof(EV[0].e), "%s", e);
    snprintf(EV[0].v, sizeof(EV[0].v), "%s", v ? v : "");
    EV[0].c = c;
    EV[0].tenths = (uint16_t)D.tenths;
    EV[0].born = ms;
    if (n_ev < NLOG)
        n_ev++;
}
static void log_events(uint32_t ms) {
    static bool init = false, p_armed, p_air;
    static int p_mode, p_batt;
    static uint32_t imp_t = 0, imp_cool = 0, send_t = 0, send_cool = 0, low_t = 0, punch_t = 0, punch_cool = 0, wrn_cool = 0;
    static int imp_peak = 0, dip_min = 101, low_thr_prev = 0, pk_g = 0, pk_da = 0, pk_rpm = 0, minute = 0, batt_pct_mark = 100;
    static bool lifted = false;
    static char p_wrn[16] = "";
    const bool armed = D.flags & 1, air = D.flags & 32;
    const int mode = (D.flags & 8) ? 1 : (D.flags & 16) ? 2 : 0, batt = (D.flags & 4) ? 2 : (D.flags & 2) ? 1 : 0;
    static const char *MODES[] = {"ACRO", "ANGLE", "HORIZON"};
    char v[12];
    if (!init) {
        init = true;
        p_armed = armed;
        p_air = air;
        p_mode = mode;
        p_batt = batt;
        return;
    }
    if (armed && !p_armed) {
        n_ev = 0;   // 4.5: each flight starts a clean log (old entries carried the last flight's clock)
        log_push(ms, "ARMED", "", C_FRAME);
        lifted = false;
        pk_g = pk_da = pk_rpm = 0;
        if (D.cv >= 380)
            batt_pct_mark = 100;   // fresh pack
    }
    if (!armed && p_armed) {
        // why: Betaflight's own disarm reason (needs fr0gOS 2.9+ on the quad)
        static const char *WHY[] = {"ARM-OFF", "FAILSAFE", "THR-TIME", "STICKS", "SWITCH", "CRASH", "RUNAWAY", "RESCUE", "MSP", "LANDING", "CRASHFLP"};
        const int r = D.disarm_reason - 1;
        const char *why = D.disarm_reason == 0 ? "" : (r >= 0 && r < (int)(sizeof(WHY) / sizeof(WHY[0]))) ? WHY[r] : "SYSTEM";
        if (why[0])
            snprintf(v, sizeof(v), "%s", why);
        else
            snprintf(v, sizeof(v), "%02d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
        log_push(ms, why[0] ? "DISARM" : "DISARMED", v, (r == 3 || r == 4 || !why[0]) ? C_LAB : C_RED);
        // flight summary, newest on top
        if (pk_da) {
            snprintf(v, sizeof(v), "%d.%dA", pk_da / 10, pk_da % 10);
            log_push(ms, "MAX AMPS", v, C_VAL2);
        }
        (void)pk_rpm, (void)pk_g;   // 3.5: MAX RPM / MAX G dropped from the log (Tom)
    }
    // a new warning while flying (not turtle / arming stuff) goes in the log too
    if (armed && D.wtxt[0] && strcmp(D.wtxt, p_wrn) != 0 && ms >= wrn_cool && !strstr(D.wtxt, "CRASH") && !strstr(D.wtxt, "FLIP") && !wrn_ignored(D.wtxt)) {
        const int ct = core_temp(D.wtxt);
        if (ct < 0 && !strstr(D.wtxt, "BAT") && (!strstr(D.wtxt, "LAND") || fr0g_low_batt() == 2)) {   // 3.5 + 6.7j (LAND NOW only once it holds): temperature lives in the side bar, battery in the alert
            char title[24], hint[40];
            wrn_map(D.wtxt, title, sizeof(title), hint, sizeof(hint));
            if (ct >= 0) {
                snprintf(title, sizeof(title), "CPU HOT");
                snprintf(v, sizeof(v), "%dC", ct);
            } else
                v[0] = '\0';
            title[12] = '\0';
            log_push(ms, title, v, D.wsev >= 3 || ct >= 0 ? C_RED : C_WARN);
            wrn_cool = ms + 4000;
        }
    }
    if (!(armed && strstr(D.wtxt, "LAND") && fr0g_low_batt() != 2))   // 6.7j: an unconfirmed LAND NOW can still log once it holds
        snprintf(p_wrn, sizeof(p_wrn), "%s", D.wtxt);
    (void)MODES;   // 2.16: AIR MODE / MODE entries dropped from the log (Tom: noise)
    if (batt > p_batt) {
        snprintf(v, sizeof(v), "%d.%02dV", D.cv / 100, D.cv % 100);
        (void)0;   // 3.5: BATT LOW dropped from the log (the alert covers it)
    }
    p_armed = armed;
    p_air = air;
    p_mode = mode;
    p_batt = batt;
    if (!armed)
        return;
    if (D.g10 > pk_g)
        pk_g = D.g10;
    if (D.da > pk_da)
        pk_da = D.da;
    if (D.rpm200 * 200 > pk_rpm)
        pk_rpm = D.rpm200 * 200;
    // liftoff: first real throttle after arming
    if (!lifted && D.thr >= 25) {
        lifted = true;   // 2.16: LIFTOFF no longer logged
    }
    // flight time milestones
    if (D.tenths / 600 > minute) {
        minute = D.tenths / 600;
        snprintf(v, sizeof(v), "%dMIN", minute);
        log_push(ms, "FLIGHT TIME", v, C_LAB);
    } else if (D.tenths / 600 < minute)
        minute = D.tenths / 600;
    // battery milestones (same 3.40-4.15 V scale as the gauge)
    {
        const int bp = (int)(100 * clampf((D.cv - 340) / 75.0f));
        if (bp <= 50 && batt_pct_mark > 50) {
            batt_pct_mark = 50;   // 2.16: the voltage colours cover this now
        } else if (bp <= 25 && batt_pct_mark > 25) {
            batt_pct_mark = 25;
        }
    }
    // 4.0: no punch-outs (only real, tangible events: roll, flip, spin, air mode, impact)
    (void)punch_t, (void)punch_cool, (void)low_thr_prev;
    // freefall / dive: throttle near zero for a while (logged when the throttle comes back)
    if (D.thr <= 5) {
        if (!low_t)
            low_t = ms;
    } else {
        if (low_t && ms - low_t >= 800) {
            const uint32_t d = ms - low_t;
            snprintf(v, sizeof(v), "%d.%dS", (int)(d / 1000), (int)(d % 1000) / 100);
            (void)d;   // 2.16: FREEFALL dropped (Tom)
        }
        low_t = 0;
    }
    // impact: a G spike, logged with its peak once it settles
    if (D.g10 >= 60 && ms >= imp_cool) {   // 2.16: 6 G, real hits only (3 G fired on hard turns)
        if (!imp_t)
            imp_t = ms;
        if (D.g10 > imp_peak)
            imp_peak = D.g10;
    }
    if (imp_t && (D.g10 < 40 || ms - imp_t > 600)) {
        snprintf(v, sizeof(v), "%d.%dG", imp_peak / 10, imp_peak % 10);
        log_push(ms, "IMPACT", v, C_RED);
        imp_t = 0;
        imp_peak = 0;
        imp_cool = ms + 1500;
    }
    // send it: pinned throttle for a third of a second
    if (D.thr >= 98) {
        if (!send_t)
            send_t = ms;
        if (ms - send_t > 300 && ms >= send_cool) {
            ;   // 2.16: SEND IT dropped, PUNCH OUT covers it
            send_cool = ms + 6000;
        }
    } else
        send_t = 0;
    // link dip: logged with its lowest point when it recovers
    if (D.lq < 85 && D.lq < dip_min)
        dip_min = D.lq;
    if (dip_min <= 100 && D.lq >= 95) {
        snprintf(v, sizeof(v), "%d%%", dip_min);
        log_push(ms, dip_min == 0 ? "LINK LOST" : "LINK DIP", v, dip_min < 50 ? C_RED : C_WARN);
        dip_min = 101;
    }
}
static void log_draw(hud_t *u, uint32_t ms) {
    static const uint8_t base[NLOG] = {255, 200, 150, 105, 70};
    const float s = u->s;
    for (int i = 0; i < NLOG; i++) {
        if (i >= n_ev) {
            set_hidden(u->lg_bar[i], true);
            set_txt(u->lg_t[i], "");
            set_txt(u->lg_e[i], "");
            set_txt(u->lg_v[i], "");
            continue;
        }
        const ev_t *e = &EV[i];
        const uint32_t age = ms - e->born;
        float a = base[i] / 255.0f;
        if (age > 30000)
            a *= 1 - clampf((age - 30000) / 2000.0f);   // old entries fade away
        if (a <= 0.02f) {
            set_hidden(u->lg_bar[i], true);
            set_txt(u->lg_t[i], "");
            set_txt(u->lg_e[i], "");
            set_txt(u->lg_v[i], "");
            continue;
        }
        char t[8];
        snprintf(t, sizeof(t), "%d:%02d", (e->tenths / 600) % 10, (e->tenths / 10) % 60);
        set_hidden(u->lg_bar[i], false);
        set_txt(u->lg_t[i], t);
        set_txt(u->lg_e[i], e->e);
        set_txt(u->lg_v[i], e->v);
        // newest: flashes white and slides in
        const float fl = i == 0 ? 1 - clampf(age / 450.0f) : 0;
        const uint8_t k = (uint8_t)(255 * a);
        set_bg(u->lg_bar[i], lv_color_mix(C_WHT, DIM(e->c, k), (uint8_t)(255 * fl)));
        set_tc(u->lg_t[i], DIM(C_LAB, k));
        set_tc(u->lg_e[i], lv_color_mix(C_ACC, DIM(C_WHT, k), (uint8_t)(255 * fl)));
        set_tc(u->lg_v[i], lv_color_mix(C_WHT, DIM(e->c, k), (uint8_t)(255 * fl)));
        const int dx = i == 0 ? -(int)((1 - clampf(age / 220.0f)) * 18 * s) : 0;
        lv_obj_set_style_translate_x(u->lg_e[i], dx, 0);
        lv_obj_set_style_translate_x(u->lg_v[i], dx, 0);
        lv_obj_set_style_translate_x(u->lg_t[i], dx, 0);
    }
}

// ---------------- the card (once per pack, 5 s after arming) ----------------
static void card_tick(hud_t *u, int64_t t_ms) {
    const float t = t_ms / 1000.0f, T_OUT = 8.0f;
    if (t_ms < 0 || t > T_OUT + 0.6f) {
        set_hidden(u->card, true);
        for (int i = 0; i < NFLOAT; i++)
            set_hidden(u->c_float[i], true);
        return;
    }
    const float s = u->s;
    float pin = clampf(t / 0.5f);
    pin = 1 - (1 - pin) * (1 - pin) * (1 - pin);
    float pout = clampf((t - T_OUT) / 0.6f);
    pout *= pout;
    const float a = pin * (1 - pout);
    set_hidden(u->card, false);
    lv_obj_set_y(u->card, u->card_y + (int)((1 - pin) * 18 * s + pout * 18 * s));
    lv_obj_set_style_opa(u->card, (lv_opa_t)(255 * a), 0);
    float beat = 1.0f;
    if (t > 0.8f) {
        const float sb = fmaxf(0, sinf((t - 0.8f) * 2 * 3.14159f * 1.2f));
        beat = 1 + 0.14f * powf(sb, 6);
    }
    lv_img_set_zoom(u->c_heart, (uint16_t)(256 * 20 * s / 48 * beat));
    const int hx = lv_obj_get_x(u->card) + u->heart_x, hy = lv_obj_get_y(u->card) + u->heart_y;
    for (int k = 0; k < NFLOAT; k++) {
        const float ph = t - 1.0f - k * 0.7f;
        if (ph < 0 || ph > 1.8f || t > T_OUT) {
            set_hidden(u->c_float[k], true);
            continue;
        }
        const float p = ph / 1.8f;
        set_hidden(u->c_float[k], false);
        lv_img_set_zoom(u->c_float[k], (uint16_t)(256 * 12 * s / 48 * (1 - p * 0.4f)));
        lv_obj_set_pos(u->c_float[k], hx + (int)((10 * sinf(ph * 5 + k) + k * 3) * s) - 24,   // 48 px image, zoomed about its centre
                       hy - (int)((10 + p * 90) * s) - 24);
        lv_obj_set_style_opa(u->c_float[k], (lv_opa_t)(220 * (1 - p) * a), 0);
    }
}

// ---------------- warnings: Betaflight's terse text -> plain English + a hint ----------------
static const struct { const char *bf, *title, *hint; } WMAP[] = {
    {"CRASH FLIP", "TURTLE MODE", "FLIP IT BACK WITH THE STICKS"},
    {"CRASHFLIP SW", "TURTLE SWITCH ON", "TURN IT OFF TO ARM"},
    {"FLIP_SWITCH", "TURTLE SWITCH ON", "TURN IT OFF TO ARM"},
    {"LOW BATTERY", "BATTERY LOW", "BRING IT HOME"},
    {"LAND NOW", "LAND NOW", "BATTERY CRITICAL"},
    {"BATT < FULL", "PACK NOT FULL", "PLUGGED IN A USED PACK?"},
    {"RXLOSS", "SIGNAL LOST", "NO LINK TO THE RADIO"},
    {"FAIL SAFE", "FAILSAFE", "LINK LOST"},
    {"FAILSAFE", "FAILSAFE", "LINK LOST"},
    {"BOXFAILSAFE", "FAILSAFE SWITCH ON", "TURN IT OFF TO ARM"},
    {"LINK QUALITY", "WEAK LINK", "TURN BACK"},
    {"RSSI LOW", "WEAK SIGNAL", "TURN BACK"},
    {"RSNR LOW", "WEAK SIGNAL", "TURN BACK"},
    {"THROTTLE", "THROTTLE UP", "LOWER THE THROTTLE TO ARM"},
    {"ANGLE", "TOO TILTED", "LEVEL THE QUAD TO ARM"},
    {"NOGYRO", "NO GYRO", "POWER CYCLE THE QUAD"},
    {"RUNAWAY", "RUNAWAY TAKEOFF", "DISARMED FOR SAFETY"},
    {"CRASH", "CRASH DETECTED", "DISARM TO RESET"},
    {"BOOTGRACE", "STARTING UP", "ONE MOMENT"},
    {"CALIB", "CALIBRATING", "KEEP IT STILL"},
    {"CLI", "CLI OPEN", "CLOSE THE CONFIGURATOR"},
    {"MSP", "USB CONNECTED", "CLOSE THE CONFIGURATOR"},
    {"CMS", "MENU OPEN", "EXIT THE OSD MENU"},
    {"ARM_SWITCH", "ARM SWITCH ON", "SWITCH IT OFF FIRST"},
    {"NOPREARM", "PREARM OFF", "FLICK PREARM FIRST"},
    {"LOAD", "CPU OVERLOAD", "LOWER THE PID LOOP"},
    {"CPU OVERLOAD", "CPU OVERLOAD", "LOWER THE PID LOOP"},
    {"REBOOT_REQD", "REBOOT NEEDED", "POWER CYCLE THE QUAD"},
    {"DSHOT_TELEM", "NO MOTOR TELEMETRY", "CHECK BIDIR DSHOT"},
    {"MOTOR_PROTO", "NO MOTOR PROTOCOL", "SET ONE IN CONFIGURATOR"},
    {"PARALYZE", "PARALYZED", "POWER CYCLE TO CLEAR"},
    {"NO_ACC_CAL", "ACCEL NOT CALIBRATED", "CALIBRATE IN CONFIGURATOR"},
    {"BEACON ON", "BEACON ON", "BUZZER ACTIVE"},
    {"NOT_DISARMED", "NOT DISARMED", "DISARM FIRST"},
};
bool wrn_ignored(const char *raw) {   // the visual beeper's "* * * *" is noise
    return strchr(raw, '*') != NULL;
}
int core_temp(const char *raw) {   // "CORE ?:  81?" -> 81, or -1 if not a core temperature warning
    const char *p = strstr(raw, "CORE");
    if (!p)
        return -1;
    for (p += 4; *p; p++)
        if (*p >= '0' && *p <= '9')
            return atoi(p);
    return -1;
}
void wrn_map(const char *raw, char *title, size_t tn, char *hint, size_t hn) {
    char k[16];
    int n = 0;
    for (const char *p = raw; *p && n < 15; p++)
        k[n++] = *p;
    k[n] = '\0';
    if (n && k[n - 1] == '<')   // ">CRASH FLIP<"
        k[--n] = '\0';
    if (k[0] == '>')
        memmove(k, k + 1, (size_t)n--);
    while (n > 0 && k[n - 1] == ' ')
        k[--n] = '\0';
    const char *kk = k;
    while (*kk == ' ')
        kk++;
    const int t = core_temp(kk);
    if (t >= 0) {
        snprintf(title, tn, "CPU OVERHEAT");
        snprintf(hint, hn, "CORE CPU TEMPERATURE %d C", t);
        return;
    }
    for (size_t i = 0; i < sizeof(WMAP) / sizeof(WMAP[0]); i++)
        if (strcmp(kk, WMAP[i].bf) == 0) {
            snprintf(title, tn, "%s", WMAP[i].title);
            snprintf(hint, hn, "%s", WMAP[i].hint);
            return;
        }
    snprintf(title, tn, "%s", kk);
    hint[0] = '\0';
}
static void wrn_tick(hud_t *u, uint32_t ms) {
    static char shown[16] = "";
    static uint32_t changed = 0, gone = 0;
    const int ct = core_temp(D.wtxt);
    const bool has = D.wtxt[0] != '\0' && (ct < 0 || ct >= CPU_HOT_C) && !wrn_ignored(D.wtxt);
    if (has && strcmp(shown, D.wtxt) != 0) {
        strcpy(shown, D.wtxt);
        changed = ms;
    }
    if (has)
        gone = 0;
    else if (!gone)
        gone = ms;
    const float s = u->s;
    const float a = has ? clampf((ms - changed) / 150.0f) : 1 - clampf((ms - gone) / 250.0f);
    const bool crit = D.wsev >= 3 || core_temp(shown) >= 0, warn = D.wsev == 2;
    const lv_color_t pulse = lv_color_mix(C_RED, lv_color_hex(0x340000), (uint8_t)(255 * (0.5f + 0.5f * sinf(ms * 0.012f))));
    for (int k = 0; k < 2; k++) {
        set_hidden(u->edge[k], !(crit && has));
        if (crit && has)
            set_bg(u->edge[k], pulse);
    }
    if (a <= 0.01f || !shown[0]) {
        set_hidden(u->wrn, true);
        set_hidden(u->hint, true);
        return;
    }
    char title[24], hint[40];
    wrn_map(shown, title, sizeof(title), hint, sizeof(hint));
    set_hidden(u->wrn, false);
    if (strcmp(lv_label_get_text(u->wrn_txt), title) != 0) {
        lv_label_set_text(u->wrn_txt, title);
        const int cap = (int)(40 * s), gap = (int)(6 * s);
        const int mw = lv_txt_get_width(title, strlen(title), u->f_wrn, 0, LV_TEXT_FLAG_NONE) + (int)(48 * s);
        lv_obj_set_x(u->wmain, cap + gap);
        lv_obj_set_width(u->wmain, mw);
        lv_obj_set_x(u->wcap[1], cap + gap + mw + gap);
        lv_obj_set_width(u->wrn, cap + gap + mw + gap + cap);
        lv_label_set_text(u->hint_txt, hint);
        lv_obj_set_width(u->hint, lv_txt_get_width(hint, strlen(hint), u->f_hint, 0, LV_TEXT_FLAG_NONE) + (int)(28 * s));
    }
    const int dy = -(int)((1 - a) * 14 * s);
    lv_obj_align(u->wrn, LV_ALIGN_TOP_MID, 0, u->wrn_y + dy);
    const lv_color_t c = crit ? pulse : warn ? C_WARN : C_FRAME;
    set_bg(u->wcap[0], c);
    set_bg(u->wmain, c);
    set_bg(u->wcap[1], c);
    set_tc(u->wrn_txt, crit ? C_WHT : C_BLK);
    lv_obj_set_style_opa(u->wrn, (lv_opa_t)(255 * a), 0);
    set_hidden(u->hint, hint[0] == '\0');
    if (hint[0]) {
        lv_obj_align(u->hint, LV_ALIGN_TOP_MID, 0, u->wrn_y + (int)(40 * s) + dy);
        lv_obj_set_style_opa(u->hint, (lv_opa_t)(255 * a), 0);
    }
}

// ---------------- frame tick ----------------
static int64_t first_arm_ms = -1;
// ---------------- boot screen (once per pack, until arming) ----------------
fr0g_boot_t BOOT;
static uint32_t boot_ms;
static void boot_update(uint32_t ms, bool armed) {
    const uint32_t t = ms - boot_ms;
    BOOT.show = !armed && t < 8000;   // 4.1: the boot console runs ~7.6 s
    BOOT.visible = (int)(t / 280) - 1;   // lines type in one after another
    BOOT.ms0 = boot_ms;
    const char *nm = D.name;
    if (nm[0] == 'M' && nm[1] == 'K')
        nm += nm[2] == '.' ? 3 : 2;
    const char *model = !strcmp(nm, "4-1") ? "AIR65" : !strcmp(nm, "4-2") ? "MOBULA 6" : !strcmp(nm, "5-1") ? "MOBULA 8"
                      : !strcmp(nm, "6-1") ? "ANGEL 35" : !strcmp(nm, "6-2") ? "BEE35" : "";
    snprintf(BOOT.title, sizeof(BOOT.title), "fr0gOS %s", FR0G_VERSION);
    snprintf(BOOT.craft, sizeof(BOOT.craft), "%s  %s", nm, model);
    int n = 0;
    snprintf(BOOT.line[n], sizeof(BOOT.line[n]), "RADIO LINK");
    snprintf(BOOT.val[n], sizeof(BOOT.val[n]), D.lq > 0 ? "OK %d%%" : "WAIT", D.lq);
    BOOT.ok[n++] = D.lq > 0 ? 1 : 0;
    snprintf(BOOT.line[n], sizeof(BOOT.line[n]), "BATTERY");
    snprintf(BOOT.val[n], sizeof(BOOT.val[n]), "%d.%02dV %s", D.cv / 100, D.cv % 100, D.cv >= 370 ? "OK" : D.cv >= 330 ? "LOW" : "USB");
    BOOT.ok[n++] = D.cv >= 370 ? 2 : 0;
    snprintf(BOOT.line[n], sizeof(BOOT.line[n]), "ATTITUDE");
    snprintf(BOOT.val[n], sizeof(BOOT.val[n]), D.att_ok ? "OK" : "OLD FC FW");
    BOOT.ok[n++] = D.att_ok ? 2 : 0;
    snprintf(BOOT.line[n], sizeof(BOOT.line[n]), "HUD LINK");
    snprintf(BOOT.val[n], sizeof(BOOT.val[n]), "OK");
    BOOT.ok[n++] = 2;
    if (D.lq > 0)
        BOOT.ok[0] = 2;
    BOOT.n = n;
}
static bool in_view;
static int cpu_file(const char *name, int set) {   // the processor's clock settings, kHz; set = 0 reads
    char p[96];
    int v = 0;
    snprintf(p, sizeof(p), "/sys/devices/system/cpu/cpu0/cpufreq/%s", name);
    FILE *f = fopen(p, set ? "w" : "r");
    if (!f)
        return 0;
    if (set)
        fprintf(f, "%d", set);
    else if (fscanf(f, "%d", &v) != 1)
        v = 0;
    fclose(f);
    return v;
}
bool fr0g_hud_in_view(void) { return in_view; }
// 7.2: what the rest of the goggles does while the HUD is up. Only changes are drawn, and the processor runs at its full 1.1 GHz
// instead of waiting to be asked; in the menus it goes back to saving power
static void set_view(bool on) {
    lvgl_partial_refresh(on);
    if (on == in_view)
        return;
    in_view = on;
    static int slow, fast;   // kHz
    if (!fast)
        slow = cpu_file("scaling_min_freq", 0), fast = cpu_file("cpuinfo_max_freq", 0);
    if (slow > 0 && fast > slow)
        cpu_file("scaling_min_freq", on ? fast : slow);   // the goggles' own overheating limit still wins
}

// Real numbers from real flights: every 10 s, how often the HUD was drawn and what it cost. Once per start, sitting on the ground, a
// few pictures are drawn the old way as well, to compare
static struct {
    uint32_t n, late, gap_max, think, draw, draw_max, old_n, old_draw, whole;
    uint64_t px, t0, last, cpu;
} perf;
static uint64_t cpu_us(void) {   // what this thread has really worked, without the time it was made to wait
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}
static uint64_t cpu_from;
static uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}
static void perf_note(uint64_t a, uint64_t b, uint64_t c, bool old) {   // started, worked out, drawn
    if (old) {
        perf.old_n++, perf.old_draw += (uint32_t)(c - b), perf.last = 0;
        return;
    }
    const uint32_t gap = perf.last ? (uint32_t)(c - perf.last) : 0, d = (uint32_t)(c - b);
    perf.last = c, perf.t0 = perf.t0 ? perf.t0 : c, perf.cpu += cpu_us() - cpu_from;
    perf.n++, perf.late += gap > 25000, perf.gap_max = gap > perf.gap_max ? gap : perf.gap_max;
    perf.think += (uint32_t)(b - a), perf.draw += d, perf.draw_max = d > perf.draw_max ? d : perf.draw_max, perf.px += lvgl_handed_px();
    if (c - perf.t0 < 10000000u)
        return;
    const uint32_t n = perf.n;
    fr0g_note("/mnt/extsd/AR/hud.txt", "HUD %.1f times/s, longest gap %u ms, late %u | work it out %u us, draw and copy %u us (worst %u) | real work %u us, whole pictures %u%% | %u%% of the screen touched | the old way %u us | cpu %d MHz | %s, %s\n",
              (n - 1) * 1e6 / (double)(c - perf.t0), perf.gap_max / 1000, perf.late, perf.think / n, perf.draw / n, perf.draw_max, (unsigned)(perf.cpu / n), perf.whole * 100 / n,
              (unsigned)(perf.px * 100 / n / (uint64_t)(lv_disp_get_hor_res(NULL) * lv_disp_get_ver_res(NULL))), perf.old_n ? perf.old_draw / perf.old_n : 0,
              cpu_file("scaling_cur_freq", 0) / 1000, D.flags & 1 ? "armed" : "on the ground", lv_disp_get_hor_res(NULL) > 1400 ? "1080p" : "720p");
    memset(&perf, 0, sizeof(perf));
}
static void hud_tick(lv_timer_t *tm);
static void tick(lv_timer_t *tm) {
    const uint64_t a = now_us();
    cpu_from = cpu_us();
    {   // 7.4: everything is worked out and drawn 30 times a second; in between, only the sticks move, and not even those while he fights
        static bool between;
        between = !between && in_view && !BOOT.show && lvgl_is_partial();
        if (between) {
            const uint32_t ms = now_ms();
            fr0g_tlm_tick(ms);
            fr0g_gimbal_tick(ms);
            lvgl_partial_refresh(true);   // the screen shift, and live AR starting
            if (fr0g_apex_sticks(ms)) {
                const uint64_t b = now_us();
                lv_refr_now(lv_disp_get_default());
                perf_note(a, b, now_us(), false);
            }
            return;
        }
    }
    hud_tick(tm);
    if (!in_view) {
        perf.last = perf.t0 = 0, perf.n = 0;
        return;
    }
    static int old_way;   // pictures still to be drawn the old way: 8 of them, 15 s in, unless he's flying by then
    static uint32_t seen;
    if (++seen == 900 && !(D.flags & 1))
        old_way = 8;
    if (old_way)
        old_way--, lvgl_partial_refresh(false);
    const uint64_t b = now_us();
    lv_refr_now(lv_disp_get_default());   // now, not up to 10 ms later
    perf.whole++;
    perf_note(a, b, now_us(), !lvgl_is_partial());
}
static void hud_tick(lv_timer_t *tm) {
    const uint32_t ms = now_ms();
    {   // adapt the HUD rate to the measured redraw cost: 60 a second unless this goggle can't keep up
        static uint32_t adapt_ms = 0;
        if (tm && ms - adapt_ms > 500) {
            adapt_ms = ms;
            int want = (int)(render_ms * 2.2f + 2);
            want = want < 16 ? 16 : want > 22 ? 22 : want;   // 7.4: only every other one is a whole picture
            if (want < (int)tm->period - 2 || want > (int)tm->period)
                lv_timer_set_period(tm, (uint32_t)want);
        }
    }
    fr0g_tlm_tick(ms);
    fr0g_gimbal_tick(ms);
    fr0g_otxt_tick(ms);
    // hold the HUD through short video/OSD dropouts instead of blinking it off
    const bool live = (int32_t)(ms - seen_ms) < 3000;
    set_view(live && g_app_state == APP_STATE_VIDEO);
    static uint32_t prev_seen = 0;
    static bool hist_init = false;
    if (seen_ms != prev_seen) {
        if (!prev_seen || seen_ms - prev_seen > 8000) {
            // first contact, or the quad was unplugged for a while: new pack, new flight, boot screen
            first_arm_ms = -1;
            n_ev = 0;
            hist_init = false;
            boot_ms = seen_ms;
        }
        prev_seen = seen_ms;
    }
    // theme per quad: 4-2 Pit Wall, 5-1 amber terminal, everything else Science Teal (gouache, 16-bit arcade, Swiss Mono parked)
    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;
    // analog quads (ELRS telemetry): 7 Glass Cockpit, 6-1 Blueprint, 4-1 Swiss Mono, anything else Night Vision
    const bool an = D.analog;
    const bool gouache = false, arcade = false, swiss = false,
               pit = false, amber = false, apex = live;   // 3.4: Apex on every quad, HDZero and analog
    // parked: Old Navy, Scope, Pinball, the analog themes
    const bool navy = false, pinball = false, scope = false;
    const int an_theme = -1;
    (void)cn;
    for (int f = 0; f < 2; f++)
        if (created[f])
            set_hidden(U[f].root, !live || gouache || amber || arcade || swiss || pit || an || pinball || navy || scope || apex);
    fr0g_own_osd = live && (amber || swiss || pit || an || pinball || navy || scope || apex);
    {
        const bool an_src = g_source_info.source == SOURCE_AV_MODULE;
        for (int f = 0; f < 2; f++)
            if (diag[f]) {
                const bool sh = an_src && !live;
                if (sh) {
                    char t[160];
                    snprintf(t, sizeof(t), "fr0gOS %s\nANALOG\nNO ELRS\nTELEMETRY\n\nframes %d\nfr0g %d\nlast %s%02X", FR0G_VERSION,
                             fr0g_tlm_frames, fr0g_tlm_fr0g, fr0g_tlm_last_type < 0 ? "--" : "0x",
                             fr0g_tlm_last_type < 0 ? 0 : fr0g_tlm_last_type);
                    if (strcmp(lv_label_get_text(diag[f]), t))
                        lv_label_set_text(diag[f], t);
                }
                if (lv_obj_has_flag(diag[f], LV_OBJ_FLAG_HIDDEN) == sh) {
                    if (sh)
                        lv_obj_clear_flag(diag[f], LV_OBJ_FLAG_HIDDEN);
                    else
                        lv_obj_add_flag(diag[f], LV_OBJ_FLAG_HIDDEN);
                }
            }
    }
    if (!live) {
#if FR0G_PARKED
        fr0g_gouache_tick(ms, -1, false);
        fr0g_amber_tick(ms, -1, false);
        fr0g_arcade_tick(ms, -1, false);
        fr0g_swiss_tick(ms, -1, false);
        fr0g_pit_tick(ms, -1, false);
        fr0g_an_tick(ms, -1, -1);
        fr0g_pinball_tick(ms, -1, false);
        fr0g_navy_tick(ms, -1, false);
        fr0g_scope_tick(ms, -1, false);
#endif
        fr0g_apex_tick(ms, -1, false);
        fr0g3_tick(ms, false);
        return;
    }

    const bool armed = D.flags & 1, warn = D.flags & 2, crit = D.flags & 4, air = D.flags & 32;
    if (armed && first_arm_ms < 0)
        first_arm_ms = ms;
    boot_update(ms, armed);
    const int64_t card_t = first_arm_ms < 0 ? -1 : (int64_t)ms - first_arm_ms - 10000;   // 4.1: ten seconds after the first arm
    log_events(ms);
    fr0g_batt_update(ms);
#if FR0G_PARKED
    fr0g_gouache_tick(ms, card_t, gouache);
    fr0g_amber_tick(ms, card_t, amber);
    fr0g_arcade_tick(ms, card_t, arcade);
    fr0g_swiss_tick(ms, card_t, swiss);
    fr0g_pit_tick(ms, card_t, pit);
    fr0g_an_tick(ms, card_t, an_theme);
#endif
    fr0g3_tick(ms, true);
#if FR0G_PARKED
    fr0g_pinball_tick(ms, card_t, pinball);
    fr0g_navy_tick(ms, card_t, navy);
    fr0g_scope_tick(ms, card_t, scope);
#endif
    fr0g_apex_tick(ms, card_t, apex);
    if (gouache || amber || arcade || swiss || pit || an || pinball || navy || scope || apex)
        return;

    // history (4 Hz)
    static uint32_t hist_ms = 0;
    bool graph_dirty = false;
    if (!hist_init) {
        for (int i = 0; i < NHIST; i++) {
            h_lq[i] = (uint8_t)D.lq;
            h_da[i] = (uint16_t)D.da;
        }
        hist_init = true;
        graph_dirty = true;
        hist_ms = ms;
    } else if (ms - hist_ms >= 250) {
        hist_ms += 250;
        if (ms - hist_ms > 1000)
            hist_ms = ms;
        h_lq[h_head] = (uint8_t)D.lq;
        h_da[h_head] = (uint16_t)D.da;
        h_head = (h_head + 1) % NHIST;
        graph_dirty = true;
    }
    // stick trails (30 Hz)
    static float trail[2][NTRAIL][2];
    static uint32_t trail_ms = 0;
    static float st[4] = {100, 0, 100, 100};
    for (int i = 0; i < 4; i++)
        st[i] += (D.stk[i] - st[i]) * 0.5f;
    if (ms - trail_ms >= 33) {
        trail_ms = ms;
        for (int k = 0; k < 2; k++) {
            memmove(&trail[k][0], &trail[k][1], sizeof(trail[k][0]) * (NTRAIL - 1));
            trail[k][NTRAIL - 1][0] = st[k * 2] / 199.0f;
            trail[k][NTRAIL - 1][1] = st[k * 2 + 1] / 199.0f;
        }
    }

    static float thr_s = 0, rpm_s = 0, rpm_full = 30000, mfull = 30000, roll_s = 0, pitch_s = 0;
    static const int MORD[4] = {3, 1, 2, 0};   // FL FR RL RR -> Betaflight motors 4 2 3 1
    int mavg = 0;
    char mv[4][8], att[24];
    for (int i = 0; i < 4; i++) {
        mavg += D.mot[i] / 4;
        if (D.mot[i] > mfull)
            mfull = D.mot[i];
    }
    for (int i = 0; i < 4; i++) {
        const int r = D.mot[MORD[i]];
        snprintf(mv[i], sizeof(mv[i]), "%d.%d", r / 1000, (r % 1000) / 100);
    }
    // attitude: smooth a little, redraw the ball at 30 Hz when it moved
    roll_s += (D.roll / 10.0f - roll_s) * 0.6f;
    pitch_s += (D.pitch / 10.0f - pitch_s) * 0.6f;
    static uint32_t ball_ms = 0;
    static float b_roll = 999, b_pitch = 999;
    bool ball_dirty = false;
    static float zoff = 0;
    static uint32_t z_ms = 0;
    (void)thr_s;   // fr0gOS 2.14: ground grid no longer scrolls (Tom: too busy); it only moves with attitude
    z_ms = ms;
    if (ms - ball_ms >= 33 && (fabsf(roll_s - b_roll) > 0.3f || fabsf(pitch_s - b_pitch) > 0.3f || armed)) {
        ball_ms = ms;
        b_roll = roll_s;
        b_pitch = pitch_s;
        ball_dirty = true;
    }
    snprintf(att, sizeof(att), "R %+d   P %+d", (int)lrintf(roll_s), (int)lrintf(pitch_s));
    thr_s += (D.thr - thr_s) * 0.3f;
    const int rpm = D.rpm200 * 200;
    rpm_s += (rpm - rpm_s) * 0.3f;
    if (rpm > rpm_full)
        rpm_full = rpm;
    const float pct = clampf((D.cv - 340) / 75.0f);   // 3.40 V empty .. 4.15 V full (whoop cells sag early)
    const int lit = (int)lrintf(pct * NSEG);

    char volt[12], pc[8], mah[12], amp[12], tim[12], tp[8], rv[12], name[8], gv[4][8];
    snprintf(volt, sizeof(volt), "%d.%02d", D.cv / 100, D.cv % 100);
    snprintf(pc, sizeof(pc), "%d%%", (int)lrintf(pct * 100));
    snprintf(mah, sizeof(mah), "%d", D.mah);
    snprintf(amp, sizeof(amp), "%d.%d A", D.da / 10, D.da % 10);
    snprintf(tim, sizeof(tim), "%02d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
    snprintf(tp, sizeof(tp), "%d%%", (int)lrintf(thr_s));
    snprintf(rv, sizeof(rv), "%d.%d", rpm / 1000, (rpm % 1000) / 100);
    snprintf(gv[0], 8, "%+03d", D.stk[0] - 100);
    snprintf(gv[1], 8, "%d%%", D.thr);
    snprintf(gv[2], 8, "%+03d", D.stk[2] - 100);
    snprintf(gv[3], 8, "%+03d", D.stk[3] - 100);
    // craft name "MK4-2" / "mk.4-2" -> "4-2", and the model for the fleet
    const char *nm = D.name;
    if ((nm[0] == 'M') && (nm[1] == 'K'))
        nm += nm[2] == '.' ? 3 : 2;
    snprintf(name, sizeof(name), "%s", nm);
    const char *model = !strcmp(name, "4-1") ? "AIR65" : !strcmp(name, "4-2") ? "MOBULA 6" : !strcmp(name, "5-1") ? "MOBULA 8"
                      : !strcmp(name, "6-1") ? "ANGEL 35" : !strcmp(name, "6-2") ? "BEE35" : !strcmp(name, "7") ? "NAZGUL" : "";
    const char *mode = (D.flags & 8) ? "ANGLE" : (D.flags & 16) ? "HORIZON" : "ACRO";
    const int fr = frog_frame(ms, armed);
    static bool was_armed = false;
    static uint32_t armed_at = 0;
    if (armed && !was_armed)
        armed_at = ms;
    was_armed = armed;
    const uint32_t since = ms - armed_at;
    const uint8_t arm_flash = (armed && since < 450) ? (uint8_t)(255 - since * 255 / 450) : 0;

    for (int f = 0; f < 2; f++) {
        if (!created[f])
            continue;
        hud_t *u = &U[f];
        if (lv_img_get_src(u->frog) != FROG[fr]) {
            lv_img_set_src(u->frog, FROG[fr]);
            lv_img_set_pivot(u->frog, 0, 0);   // set_src re-centres the pivot
        }
        set_txt(u->name, name);
        set_txt(u->model, model);
        set_txt(u->volt, volt);
        set_tc(u->volt, fr0g_batt_col(C_WHT, ms));
        set_txt(u->pct, pc);
        for (int k = 0; k < NSEG; k++)
            set_bg(u->seg[k], seg_col(k, k < lit));
        set_txt(u->mah, mah);
        set_txt(u->amp, amp);
        if (graph_dirty)
            graph_draw(u);
        log_draw(u, ms);
        set_txt(u->tim, tim);
        set_bg(u->blk[0], armed ? lv_color_mix(C_WHT, C_RED, arm_flash) : DIM(C_RED, 90));
        set_tc(u->blk_txt[0], armed ? C_WHT : lv_color_hex(0xB3B3B3));
        set_txt(u->blk_txt[0], armed ? "ARMED" : "DISARMED");
        set_bg(u->blk[1], air ? C_AIR : DIM(C_FRAME2, 80));
        set_tc(u->blk_txt[1], air ? C_BLK : lv_color_hex(0x90ACAC));
        set_txt(u->blk_txt[1], air ? "AIR MODE" : "AIR OFF");
        set_bg(u->blk[2], C_MODE);
        set_txt(u->blk_txt[2], mode);
        lv_obj_set_height(u->thr_fill, (int)(u->bar_h * clampf(thr_s / 100.0f)));
        for (int i = 0; i < 4; i++) {
            const int r = D.mot[MORD[i]];
            const lv_color_t c = (armed && mavg > 3000 && r < mavg * 85 / 100) ? C_WARN : C_FRAME2;
            const int litm = (int)lrintf(NMSEG * clampf(r / mfull));
            for (int k = 0; k < NMSEG; k++)
                set_bg(u->mseg[i][k], k < litm ? c : DIM(c, 56));
            set_txt(u->mval[i], mv[i]);
            set_tc(u->mval[i], c.full == C_WARN.full ? C_WARN : C_WHT);
        }
        if (ball_dirty)
            ball_draw(u, roll_s, pitch_s, zoff);
        set_txt(u->att, att);
        set_txt(u->thr_pct, tp);
        set_txt(u->rpm_val, rv);
        for (int k = 0; k < 2; k++) {
            const int in = u->gim_in, pad = u->gim_pad;
            for (int i = 0; i < NTRAIL; i++) {
                const int d = lv_obj_get_width(u->trail[k][i]);
                lv_obj_set_pos(u->trail[k][i], pad + (int)(trail[k][i][0] * in) - d / 2, pad + (int)((1 - trail[k][i][1]) * in) - d / 2);
            }
            const int d = lv_obj_get_width(u->gdot[k]);
            lv_obj_set_pos(u->gdot[k], pad + (int)(st[k * 2] / 199.0f * in) - d / 2, pad + (int)((1 - st[k * 2 + 1] / 199.0f) * in) - d / 2);
            set_txt(u->gval[k][0], gv[k * 2]);
            set_txt(u->gval[k][1], gv[k * 2 + 1]);
        }
        card_tick(u, card_t);
        set_hidden(u->boot, !BOOT.show);
        if (BOOT.show) {
            set_txt(u->b_title, BOOT.title);
            set_txt(u->b_craft, BOOT.visible >= 0 ? BOOT.craft : "");
            for (int i = 0; i < 4; i++) {
                const bool on = i < BOOT.n && BOOT.visible > i;
                set_txt(u->b_line[i], on ? BOOT.line[i] : "");
                set_txt(u->b_val[i], on ? BOOT.val[i] : "");
                set_tc(u->b_val[i], BOOT.ok[i] ? C_OK : C_WARN);
            }
            set_hidden(u->b_motto, BOOT.visible <= BOOT.n);
        }
        wrn_tick(u, ms);
    }
}

// ---------------- hidden-cell decoder ----------------
static int dec(uint16_t ch) {
    if (ch < 0x100)
        return 0;
    const int v = (int)ch - 0x100 - 0x30;
    return v < 0 ? 0 : v > 199 ? 199 : v;
}

uint16_t fr0g_hud_filter(int row, int col, uint16_t ch, const uint16_t *rb) {
    if (row == ROW - 1) {
        if (col < 11 && rb[0] == 0x100 + 0xFB) {
            if (col == 0) {
                D.roll = dec(rb[1]) * 200 + dec(rb[2]) - 1800;
                D.pitch = -(dec(rb[3]) * 200 + dec(rb[4]) - 1800);   // Betaflight: nose down positive; HUD: nose up positive
                for (int i = 0; i < 4; i++)
                    D.mot[i] = dec(rb[5 + i]) * 250;
                D.disarm_reason = dec(rb[9]);
                D.temp_c = dec(rb[10]);   // fr0gOS 3.5 FC: core temperature (older FCs: 0 = unknown)
                D.att_ok = true;
            }
            return 0x20;
        }
        return ch;
    }
    if (row != ROW)
        return ch;
    if (col >= STK_COL && col < STK_COL + STK_LEN && rb[STK_COL] == MARK_STK) {
        if (col == STK_COL)
            for (int i = 0; i < 4; i++)
                D.stk[i] = dec(rb[STK_COL + 1 + i]);
        return 0x20;
    }
    if (col >= WRN_COL && col < WRN_COL + WRN_LEN && rb[WRN_COL] == MARK_WRN) {
        if (col == WRN_COL) {
            D.wsev = dec(rb[WRN_COL + 1]);
            char t[16];
            int n = 0;
            for (int i = 0; i < 15; i++) {
                const int c = rb[WRN_COL + 2 + i] & 0xFF;
                t[n++] = (c >= 0x20 && c < 0x7F) ? (char)c : ' ';
            }
            while (n > 0 && t[n - 1] == ' ')
                n--;
            int b0 = 0;
            while (b0 < n && t[b0] == ' ')
                b0++;
            t[n] = '\0';
            memcpy(D.wtxt, t + b0, (size_t)(n - b0 + 1));
        }
        return 0x20;
    }
    if (col >= DAT_COL && col < DAT_COL + DAT_LEN && rb[DAT_COL] == MARK_DAT) {
        if (col == DAT_COL) {
            const uint16_t *p = rb + DAT_COL;
            D.cv = dec(p[1]) * 200 + dec(p[2]);
            fr0g_batt_seen();
            D.da = dec(p[3]) * 200 + dec(p[4]);
            D.mah = dec(p[5]) * 200 + dec(p[6]);
            D.lq = dec(p[7]);
            D.thr = dec(p[8]);
            D.rpm200 = dec(p[9]);
            D.g10 = dec(p[10]);
            D.tenths = dec(p[11]) * 200 + dec(p[12]);
            D.flags = dec(p[13]);
            int n = 0;
            for (int i = 0; i < 6; i++) {
                const int c = p[14 + i] & 0xFF;
                if (c > 0x20 && c < 0x7F)
                    D.name[n++] = (char)c;
                else if (c == 0x20 && n)
                    D.name[n++] = ' ';
            }
            while (n > 0 && D.name[n - 1] == ' ')
                n--;
            D.name[n] = '\0';
            D.analog = false;
            seen_ms = now_ms();
        }
        return 0x20;
    }
    return ch;
}

void fr0g_hud_seen(void) { seen_ms = now_ms(); }
void fr0g_log(uint32_t ms, const char *e, const char *v) { log_push(ms, e, v, C_VAL); }
// armed quad with fresh HUD data in the last 10 s (also covers a brief video/telemetry dropout)
bool fr0g_hud_flying(void) {
    static uint32_t last_armed = 0;
    const uint32_t ms = now_ms();
    if ((D.flags & 1) && (int32_t)(ms - seen_ms) < 3000)
        last_armed = ms ? ms : 1;
    return last_armed && ms - last_armed < 10000;
}

// ---- battery colour ramp (fr0gOS 2.14), shared by every theme
static float batt_cv = -1;
static int batt_lvl = 0;
void fr0g_batt_update(uint32_t ms) {
    static uint32_t last = 0;
    const float dt = (ms - last < 500) ? (ms - last) / 1000.0f : 0;
    last = ms;
    if (D.cv < 250) {   // no pack / USB
        batt_cv = -1;
        batt_lvl = 0;
        return;
    }
    if (batt_cv < 0)
        batt_cv = D.cv;
    // ~1.5 s smoothing going down (sag), faster coming back up
    const float k = D.cv < batt_cv ? dt / 1.5f : dt / 0.4f;
    batt_cv += (D.cv - batt_cv) * (k > 1 ? 1 : k);
    // 3 cV hysteresis so the colour doesn't chatter on a threshold
    static const int TH[3] = {370, 350, 330};
    int lv = 0;
    for (int i = 0; i < 3; i++)
        if (batt_cv < TH[i] - (batt_lvl > i ? -3 : 0))
            lv = i + 1;
    batt_lvl = lv;
}
int fr0g_batt_level(void) { return batt_lvl; }
float fr0g_batt_cv(void) { return batt_cv / 100.0f; }
// 6.9l: battery packet freshness for the centre dot (same clock as now_ms)
static volatile uint32_t batt_seen_ms;
static volatile bool batt_seen_any;
void fr0g_batt_seen(void) { batt_seen_ms = now_ms(), batt_seen_any = true; }
uint32_t fr0g_batt_age_ms(void) { return batt_seen_any ? now_ms() - batt_seen_ms : UINT32_MAX; }
lv_color_t fr0g_batt_col(lv_color_t base, uint32_t ms) {
    switch (batt_lvl) {
    case 1:
        return lv_color_hex(0xFFD21F);
    case 2:
        return lv_color_hex(0xFF8A1F);
    case 3:
        (void)ms;
        return lv_color_hex(0xFF2A2A);   // 4.1: steady, no flashing
    default:
        return base;
    }
}
