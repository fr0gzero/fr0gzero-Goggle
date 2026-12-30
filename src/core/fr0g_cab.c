/*
 * fr0gOS 7.0: the standard HUD on every quad - the Arcade cabinet from Tom's FrogZero Arcade kit (6.6), now with
 * the FlatStrap pilot's current act (fr0g_pilot.c), LAND NOW, the radio link rows, the VTX line and the quad's name.
 *
 * Pixel cabinet panels (chamfered, bevelled, accent stripes), the red-goggle pilot over 8 fps scenery (sunset in
 * flight, night when parked or crashed, a storm on warnings), 10 fps status banners and effects driven by the real
 * state (boot, ready, go, armed, best, low battery, link lost, hot, crash then game over, recovery, disarmed), the
 * kit's three pixel fonts with rolling digits on the timer and mAh, meters from the kit's strips. Fitted in beside
 * the kit's own panels: both sticks (pixel pucks with comet trails, throttle veil, gate flashes), the radio and
 * goggle packs (icon, five pips, volts) and the four little cells that drain and charge.
 *
 * Layout is in 1080 px (a 240 px bar) and scaled to 2/3 at 720p; fonts keep whole-pixel scales. Two canvases
 * over a base (panels and fixed labels); items redraw only when their key changes, clipped to their rectangle.
 */
#include "fr0g_cab.h"
#include "fr0g_pilot.h"
#include "fr0g_ar_show.h"
#include "ui/ui_porting.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t c;
    uint16_t x;
    uint8_t w;
} cab_glyph_t;
typedef struct {
    uint16_t end;
    uint8_t id;
} cab_key_t;
typedef struct {
    const cab_key_t *k;
    uint8_t n;
} cab_clip_t;
#include "cab_assets.inc"

#define C_BG 0x060713
#define C_BORDER 0x424766
#define C_BEVEL 0x1D203B
#define C_FILL 0x0B0C19
#define C_W 0xFFF4CF
#define C_G 0x9BEE42
#define C_T 0x32E4CE
#define C_A 0xFFBF39
#define C_R 0xFF5048
#define C_P 0xBE93FF
#define C_M 0xA3A9CB
#define C_D 0x23233E

static inline float clampf_(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static uint32_t now;

// ---------------------------------------------------------------- surfaces
typedef struct {
    lv_color_t *b, *base;
    int w, h;
    lv_obj_t *cv;
    bool bare;               // nothing lies on top of it at the moment
    int cx0, cy0, cx1, cy1;
} surf_t;
static void clip(surf_t *s, int x0, int y0, int x1, int y1) {
    s->cx0 = x0 < 0 ? 0 : x0, s->cy0 = y0 < 0 ? 0 : y0, s->cx1 = x1 > s->w ? s->w : x1, s->cy1 = y1 > s->h ? s->h : y1;
}
static inline lv_color_t hx(uint32_t c) { return lv_color_make((c >> 16) & 255, (c >> 8) & 255, c & 255); }
static inline uint32_t mixc(uint32_t a, uint32_t b, int t) {   // b weighted t/255
    const int r = ((a >> 16) & 255) + ((((int)(b >> 16) & 255) - (int)((a >> 16) & 255)) * t) / 255;
    const int g = ((a >> 8) & 255) + ((((int)(b >> 8) & 255) - (int)((a >> 8) & 255)) * t) / 255;
    const int l = (a & 255) + ((((int)b & 255) - (int)(a & 255)) * t) / 255;
    return (uint32_t)(r << 16 | g << 8 | l);
}
static void rect(surf_t *s, int x, int y, int w, int h, uint32_t rgb) {
    int x0 = x < s->cx0 ? s->cx0 : x, y0 = y < s->cy0 ? s->cy0 : y, x1 = x + w > s->cx1 ? s->cx1 : x + w, y1 = y + h > s->cy1 ? s->cy1 : y + h;
    const lv_color_t c = hx(rgb);
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++)
            s->b[yy * s->w + xx] = c;
}
static lv_color_t CPAL[CAB_NPAL], PPAL[256];
// nearest-neighbour blit of an indexed image (0 = clear): source rectangle (sx0, sy0, sw, sh) into (dx, dy, dw, dh)
static void blit(surf_t *s, const uint8_t *src, int stride, int sx0, int sy0, int sw, int sh, int dx, int dy, int dw, int dh, const lv_color_t *pal) {
    const int y0 = dy < s->cy0 ? s->cy0 : dy, y1 = dy + dh > s->cy1 ? s->cy1 : dy + dh;
    const int x0 = dx < s->cx0 ? s->cx0 : dx, x1 = dx + dw > s->cx1 ? s->cx1 : dx + dw;
    for (int y = y0; y < y1; y++) {
        const uint8_t *row = src + (sy0 + (y - dy) * sh / dh) * stride + sx0;
        lv_color_t *d = &s->b[y * s->w];
        for (int x = x0; x < x1; x++) {
            const uint8_t v = row[(x - dx) * sw / dw];
            if (v)
                d[x] = pal[v];
        }
    }
}

// ---------------------------------------------------------------- the kit's pixel fonts
typedef struct {
    const uint8_t *bits;
    int aw, h;
    const cab_glyph_t *g;
    int8_t map[128];
} face_t;
static face_t FUI, FMT, FRC;
static void face_init(face_t *f, const uint8_t *bits, int aw, int h, const cab_glyph_t *g, int ng) {
    f->bits = bits, f->aw = aw, f->h = h, f->g = g;
    memset(f->map, -1, sizeof(f->map));
    for (int i = 0; i < ng; i++)
        if (g[i].c < 128)
            f->map[g[i].c] = (int8_t)i;
}
static const cab_glyph_t *glyph(const face_t *f, char c) {
    if (c >= 'a' && c <= 'z')
        c = (char)(c - 32);
    int i = (unsigned char)c < 128 ? f->map[(int)c] : -1;
    if (i < 0)
        i = f->map[' '];
    return i < 0 ? NULL : &f->g[i];
}
static int tsp = 1;   // spacing between glyphs, font pixels (the kit's 1; the status line may close it up)
static int text_w(const face_t *f, const char *t, int k) {
    int w = 0;
    for (; *t; t++) {
        const cab_glyph_t *g = glyph(f, *t);
        w += g ? (g->w + tsp) * k : 0;
    }
    return w ? w - tsp * k : 0;
}
static void glyph_draw(surf_t *s, const face_t *f, const cab_glyph_t *g, int x, int y, int k, uint32_t col) {
    const lv_color_t c = hx(col);
    for (int gy = 0; gy < f->h; gy++)
        for (int gx = 0; gx < g->w; gx++)
            if (f->bits[gy * f->aw + g->x + gx]) {
                const int X = x + gx * k, Y = y + gy * k;
                for (int yy = Y; yy < Y + k; yy++) {
                    if (yy < s->cy0 || yy >= s->cy1)
                        continue;
                    for (int xx = X; xx < X + k; xx++)
                        if (xx >= s->cx0 && xx < s->cx1)
                            s->b[yy * s->w + xx] = c;
                }
            }
}
// align: 0 left at x, 1 centred on x, 2 right at x
static int text(surf_t *s, const face_t *f, const char *t, int x, int y, int k, uint32_t col, int align) {
    const int w = text_w(f, t, k);
    x -= align == 1 ? w / 2 : align == 2 ? w : 0;
    for (; *t; t++) {
        const cab_glyph_t *g = glyph(f, *t);
        if (!g)
            continue;
        glyph_draw(s, f, g, x, y, k, col);
        x += (g->w + tsp) * k;
    }
    return w;
}
// a meter-face number whose digits roll up (the kit's roll strips) when they tick on by one
typedef struct {
    char cur[12], from[12];
    uint32_t t0[12];
} roll_t;
static void roll_set(roll_t *r, const char *t) {
    if (!strcmp(r->cur, t))
        return;
    const bool same = strlen(t) == strlen(r->cur);
    for (int i = 0; i < 11 && t[i]; i++) {
        const char o = same ? r->cur[i] : 0, n = t[i];
        if (o >= '0' && o <= '9' && n >= '0' && n <= '9' && n == '0' + (o - '0' + 1) % 10)
            r->from[i] = o, r->t0[i] = now | 1;
        else if (o != n)
            r->t0[i] = 0;
    }
    snprintf(r->cur, sizeof(r->cur), "%s", t);
}
static bool roll_busy(const roll_t *r) {
    for (int i = 0; r->cur[i]; i++)
        if (r->t0[i] && now - r->t0[i] < 210)
            return true;
    return false;
}
static int roll_frame(uint32_t e) {
    uint32_t acc = 0;
    for (int f = 0; f < 11; f++) {
        acc += CAB_ROLL_MS[f];
        if (e < acc)
            return f;
    }
    return 11;
}
static int roll_draw(surf_t *s, roll_t *r, int x, int y, int k, uint32_t col, int align) {
    const int w = text_w(&FMT, r->cur, k);
    x -= align == 1 ? w / 2 : align == 2 ? w : 0;
    const lv_color_t c = hx(col);
    for (int i = 0; r->cur[i]; i++) {
        const cab_glyph_t *g = glyph(&FMT, r->cur[i]);
        if (!g)
            continue;
        if (r->t0[i] && now - r->t0[i] < 210 && g->w == 8) {   // a rolling digit: the cell from the roll strip
            const int fr = roll_frame(now - r->t0[i]), row = (r->from[i] - '0') * 11;
            for (int gy = 0; gy < 11; gy++)
                for (int gx = 0; gx < 8; gx++)
                    if (CAB_ROLL[row + gy][fr * 8 + gx])
                        for (int yy = y + gy * k; yy < y + gy * k + k; yy++)
                            for (int xx = x + gx * k; xx < x + gx * k + k; xx++)
                                if (xx >= s->cx0 && xx < s->cx1 && yy >= s->cy0 && yy < s->cy1)
                                    s->b[yy * s->w + xx] = c;
        } else
            glyph_draw(s, &FMT, g, x, y, k, col);
        x += (g->w + 1) * k;
    }
    return w;
}

// ---------------------------------------------------------------- layout (1080 px; S() scales to the bar)
typedef struct {
    uint8_t side;
    int16_t x0, y0, x1, y1;
    int key[8];
    bool valid, need;
} item_t;
enum {
    I_PORT, I_BAN, I_THR_M, I_THR_V, I_G, I_GPK, I_SLH, I_STL, I_QICO, I_MOT,
    I_REC, I_WATCH, I_TIME, I_BOLT, I_CELL, I_CELLS, I_MAH, I_PK0, I_PK1, I_LICO, I_LQ, I_SIG, I_SRH, I_STR,
    I_MICO, I_TEMP, I_MODE, I_MSUB, I_LNK,
    I_N
};
typedef struct {
    surf_t sf[2];
    float s;
    int BAR, SH;
    bool made, on;
    item_t it[I_N];
    lv_obj_t *seam;
    int gap;
    const cab_in_t *in;
    // the show
    int scn, ban, fx, clip_a, clip_b;   // scenery, banner, effect (-1 none); pilot clip (a once, then b looping)
    uint32_t ban_t, fx_t, clip_t, show_t, arm_t, disarm_t, pop_t, punch_t, rec_t, crash_t;
    bool blown;              // the pilot is blown back (throttle or G)
    int pop_kind, pop_seen;
    bool was_armed, was_rec;
    int sprite, bob, shake;
    // the sticks: when they hit an edge, and where they were drawn
    uint32_t hit[2][4];
    int spx[2], spy[2];
    int lamp;                // the quad's front lights: 0 off, 1 high beams, 2 police
    int seg[4];              // the motors' bars, in lit pieces
    bool fight, bare;        // live AR: the motors are out of sight while he shoots; and the sticks too
    // the four little cells
    float amt;
    bool chg;
    roll_t r_time, r_mah;
} cab_t;
static cab_t CB[2];
#define MSEG 12
#define S(v) ((int)lrintf((v) * u->s))
static int FK(const cab_t *u, int k) { return u->s > 0.9f ? k : (int)fmaxf(1, lrintf(k * 2 / 3.0f)); }

static void item(cab_t *u, int id, int side, int x, int y, int w, int h) {
    item_t *it = &u->it[id];
    it->side = (uint8_t)side, it->x0 = (int16_t)S(x), it->y0 = (int16_t)S(y), it->x1 = (int16_t)S(x + w), it->y1 = (int16_t)S(y + h);
}

// a cabinet panel: chamfered, a 2 px border, a 3 px bevel, accent stripes top left and a bar bottom right
static void panel(cab_t *u, int side, int py0, int py1, uint32_t accent) {
    surf_t *s = &u->sf[side];
    const int x0 = S(6), x1 = S(233), y0 = S(py0), y1 = S(py1), c = S(10);
    const int dB = S(2), dF = S(5);
    for (int y = y0; y <= y1 && y < s->h; y++)
        for (int x = x0; x <= x1; x++) {
            const int l = x - x0, r = x1 - x, t = y - y0, b = y1 - y;
            int d = 99;   // how deep inside the chamfered outline
            const int e[4] = {l + t - c, r + t - c, l + b - c, r + b - c};
            const int m = l < r ? l : r, n = t < b ? t : b;
            d = m < n ? m : n;
            for (int k = 0; k < 4; k++)
                if (e[k] / 2 < d)
                    d = e[k] / 2;
            if (d < 0)
                continue;
            s->base[y * s->w + x] = hx(d < dB ? C_BORDER : d < dF ? C_BEVEL : C_FILL);
        }
    for (int y = 0; y < S(6); y++)   // three stripes, slanted
        for (int i = 0; i < 3; i++)
            for (int x = x0 + S(17) + S(10) * i - y; x < x0 + S(17) + S(10) * i - y + S(7); x++)
                if (y0 + y < s->h)
                    s->base[(y0 + y) * s->w + x] = hx(accent);
    for (int y = y1 - S(3); y < y1; y++)
        for (int x = x1 - S(47); x <= x1 - S(16); x++)
            s->base[y * s->w + x] = hx(accent);
}
// fixed words go into the base
static void label(cab_t *u, int side, const face_t *f, const char *t, int x, int y, int k, uint32_t col, int align) {
    surf_t *s = &u->sf[side];
    lv_color_t *keep = s->b;
    s->b = s->base, clip(s, 0, 0, s->w, s->h);
    text(s, f, t, S(x), S(y), FK(u, k), col, align);
    s->b = keep;
}

void cab_create(int f, lv_obj_t *root) {
    f = FR0G_ONLY_720 ? 0 : f;
    cab_t *u = &CB[f];
    memset(u, 0, sizeof(*u));
    u->s = f ? 1.0f : 2 / 3.0f, u->BAR = f ? 240 : 160, u->SH = f ? 1080 : 720;
    if (!FUI.bits) {
        face_init(&FUI, &CAB_FUI[0][0], sizeof(CAB_FUI[0]), CAB_HUI, CAB_GUI, sizeof(CAB_GUI) / sizeof(CAB_GUI[0]));
        face_init(&FMT, &CAB_FMT[0][0], sizeof(CAB_FMT[0]), CAB_HMT, CAB_GMT, sizeof(CAB_GMT) / sizeof(CAB_GMT[0]));
        face_init(&FRC, &CAB_FRC[0][0], sizeof(CAB_FRC[0]), CAB_HRC, CAB_GRC, sizeof(CAB_GRC) / sizeof(CAB_GRC[0]));
        for (int i = 0; i < CAB_NPAL; i++)
            CPAL[i] = hx(CAB_PAL[i]);
        for (int i = 0; i < 256; i++)
            PPAL[i] = hx(pilot_rgb()[i] & 0xFFFFFF);
    }
    u->seam = lv_obj_create(root);
    lv_obj_remove_style_all(u->seam);
    lv_obj_set_style_bg_color(u->seam, hx(C_BG), 0);
    lv_obj_set_style_bg_opa(u->seam, 255, 0);
    lv_obj_add_flag(u->seam, LV_OBJ_FLAG_HIDDEN);
    for (int side = 0; side < 2; side++) {
        surf_t *s = &u->sf[side];
        s->w = u->BAR, s->h = u->SH;
        s->b = calloc((size_t)s->w * s->h, sizeof(lv_color_t)), s->base = calloc((size_t)s->w * s->h, sizeof(lv_color_t));
        if (!s->b || !s->base)
            return;
        for (int i = 0; i < s->w * s->h; i++)
            s->base[i] = hx(C_BG);
        clip(s, 0, 0, s->w, s->h);
        s->cv = lv_canvas_create(root);
        lv_canvas_set_buffer(s->cv, s->b, s->w, s->h, LV_IMG_CF_TRUE_COLOR);
        lv_obj_set_pos(s->cv, side ? (f ? 1680 : 1120) : 0, 0);
        lv_obj_add_flag(s->cv, LV_OBJ_FLAG_HIDDEN);
    }
    // ---- left
    panel(u, 0, 8, 250, C_G);
    item(u, I_PORT, 0, 12, 14, 216, 176);
    {   // the name plate
        surf_t *s = &u->sf[0];
        lv_color_t *keep = s->b;
        s->b = s->base;
        blit(s, CAB_NAME[0][0], 216, 0, 0, 216, 44, S(12), S(196), S(216), S(44), CPAL);
        s->b = keep;
    }
    panel(u, 0, 256, 322, C_W);
    item(u, I_BAN, 0, 10, 257, 220, 64);
    panel(u, 0, 330, 470, C_G);
    label(u, 0, &FUI, "THROTTLE", 120, 344, 3, C_M, 1);
    item(u, I_THR_M, 0, 16, 368, 208, 34);
    item(u, I_THR_V, 0, 16, 406, 208, 58);
    panel(u, 0, 478, 538, C_P);
    label(u, 0, &FRC, "G", 22, 489, 3, C_P, 0);
    item(u, I_G, 0, 62, 488, 100, 46);
    item(u, I_GPK, 0, 150, 488, 76, 16);
    panel(u, 0, 546, 796, C_G);
    item(u, I_SLH, 0, 14, 556, 212, 16);
    item(u, I_STL, 0, 16, 578, 208, 210);
    panel(u, 0, 804, 1072, C_T);
    item(u, I_QICO, 0, 18, 812, 34, 34);
    label(u, 0, &FUI, "MOTORS", 141, 820, 3, C_T, 1);
    for (int i = 0; i < 4; i++) {
        char m[4];
        snprintf(m, sizeof(m), "M%d", i + 1);
        label(u, 0, &FUI, m, 25, 859 + i * 52, 3, C_M, 0);
    }
    item(u, I_MOT, 0, 20, 854, 204, 210);
    // ---- right
    panel(u, 1, 8, 148, C_A);
    item(u, I_REC, 1, 36, 28, 110, 26);
    item(u, I_WATCH, 1, 158, 20, 42, 42);
    item(u, I_TIME, 1, 12, 68, 216, 70);
    panel(u, 1, 156, 460, C_G);
    label(u, 1, &FUI, "CELL", 67, 174, 3, C_M, 1);
    item(u, I_BOLT, 1, 168, 164, 44, 44);
    item(u, I_CELL, 1, 12, 210, 216, 58);
    item(u, I_CELLS, 1, 14, 274, 212, 32);
    item(u, I_MAH, 1, 14, 312, 160, 48);
    label(u, 1, &FUI, "MAH", 216, 336, 3, C_M, 2);
    item(u, I_PK0, 1, 14, 368, 212, 36);
    item(u, I_PK1, 1, 14, 410, 212, 36);
    panel(u, 1, 468, 648, C_T);
    item(u, I_LICO, 1, 22, 478, 50, 50);
    label(u, 1, &FUI, "LQ", 78, 494, 3, C_T, 0);   // 7.0: tightened, to fit the radio link rows
    item(u, I_LQ, 1, 114, 480, 112, 50);
    item(u, I_SIG, 1, 16, 536, 208, 42);
    item(u, I_LNK, 1, 14, 584, 212, 56);
    panel(u, 1, 656, 906, C_P);
    item(u, I_SRH, 1, 14, 668, 212, 16);
    item(u, I_STR, 1, 16, 690, 208, 208);
    panel(u, 1, 914, 1072, C_G);
    item(u, I_MICO, 1, 22, 922, 50, 50);
    item(u, I_TEMP, 1, 76, 928, 150, 40);
    item(u, I_MODE, 1, 12, 974, 216, 44);
    item(u, I_MSUB, 1, 12, 1028, 216, 26);
    u->ban = u->fx = -1, u->scn = CS_SUNSET, u->clip_a = -1, u->clip_b = CC_REST;
    u->made = true;
}

void cab_show(int f, bool on) {
    cab_t *u = &CB[f];
    if (!u->made)
        return;
    for (int i = 0; i < 2; i++)
        if (lv_obj_has_flag(u->sf[i].cv, LV_OBJ_FLAG_HIDDEN) == on) {
            if (on)
                lv_obj_clear_flag(u->sf[i].cv, LV_OBJ_FLAG_HIDDEN);
            else
                lv_obj_add_flag(u->sf[i].cv, LV_OBJ_FLAG_HIDDEN);
        }
    if (lv_obj_has_flag(u->seam, LV_OBJ_FLAG_HIDDEN) == on) {
        if (on)
            lv_obj_clear_flag(u->seam, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(u->seam, LV_OBJ_FLAG_HIDDEN);
    }
    if (on && !u->on) {   // shown again: everything redraws, and the boot plays
        u->show_t = 0;
        for (int i = 0; i < I_N; i++)
            u->it[i].valid = false;
        for (int side = 0; side < 2; side++)
            memcpy(u->sf[side].b, u->sf[side].base, sizeof(lv_color_t) * u->sf[side].w * u->sf[side].h), lv_obj_invalidate(u->sf[side].cv);
    }
    u->on = on;
}

// ---------------------------------------------------------------- the pilot, the banner and the scenery
static uint32_t clip_len(int c) { return CAB_CLIP[c].k[CAB_CLIP[c].n - 1].end; }
static void want(cab_t *u, int a, int b, int ban, int fx, int scn) {   // pilot clip a once then b; banner; effect
    if (a != u->clip_a || b != u->clip_b)
        u->clip_a = a, u->clip_b = b, u->clip_t = now;
    if (ban != u->ban)
        u->ban = ban, u->ban_t = now;
    if (fx < 0 && u->blown && u->fx == CF_SPEED)
        fx = CF_SPEED;   // still blown back: the speed lines stay
    if (fx != u->fx)
        u->fx = fx, u->fx_t = now;
    u->scn = scn;
}
enum { CB_KILL = CB_N, CB_AMMO, CB_OUCH, CB_CHAINGUN, CB_ALL };   // live AR
static void show_tick(cab_t *u, const cab_in_t *in) {
    const fr0g_mood_t game = fr0g_ar_mood();
    const uint32_t kill = game.kill, got = game.got;
    if (!u->show_t)
        u->show_t = now | 1;
    if (in->armed && !u->was_armed)
        u->arm_t = now | 1;
    if (!in->armed && u->was_armed)
        u->disarm_t = now | 1;
    u->was_armed = in->armed;
    if (in->rec && !u->was_rec)
        u->rec_t = now | 1;
    u->was_rec = in->rec;
    if (in->pop_seq != u->pop_seen) {
        if (u->pop_seen && (in->pop_kind == F3_POP_PB || in->pop_kind == F3_POP_TRICK))
            u->pop_t = now | 1, u->pop_kind = in->pop_kind;
        u->pop_seen = in->pop_seq;
    }
    if (in->punch)
        u->punch_t = now | 1;
    if (in->crash && !u->crash_t)
        u->crash_t = now | 1;
    if (!in->crash)
        u->crash_t = 0;
    const uint32_t since_show = now - u->show_t;
    // in order of what matters most: warnings sit above every celebration
    if (in->crash) {
        const bool over = now - u->crash_t > clip_len(CC_IMPACT);
        want(u, CC_IMPACT, CC_CRASH_LOOP, over ? CB_GAME_OVER : CB_CRASH, over ? CF_SMOKE : CF_IMPACT, CS_NIGHT);
    } else if (in->link_lost)
        want(u, -1, CC_LINK_LOST, CB_LINK_LOST, -1, CS_STORM);
    else if (in->hot)
        want(u, -1, CC_OVERHEAT, CB_HOT, CF_SMOKE, CS_STORM);
    else if (in->bat_lvl >= 2)
        want(u, -1, CC_WARNING, in->armed ? CB_LAND : CB_LOW_BATTERY, -1, CS_STORM);
    else if (in->bat_lvl == 1 && !in->armed)
        want(u, -1, CC_CAUTION, CB_LOW_BATTERY, -1, CS_STORM);
    else if (in->recovered && now - in->recovered < clip_len(CC_RECOVER))
        want(u, -1, CC_RECOVER, CB_RECOVERY, CF_CHARGE, CS_NIGHT);
    else if (game.hurt < 1000 && game.hurt <= kill)
        want(u, -1, CC_WIN, CB_OUCH, CF_IMPACT, CS_SUNSET);
    else if (kill < 1200 && kill <= got)   // the game: a kill, then ammo
        want(u, -1, CC_WIN, CB_KILL, CF_STARS, CS_SUNSET);
    else if (got < 1300)
        want(u, -1, CC_WIN, game.gun ? CB_CHAINGUN : CB_AMMO, CF_CHARGE, CS_SUNSET);
    else if (in->armed) {
        if (u->arm_t && now - u->arm_t < 1300)
            want(u, CC_LAUNCH, CC_FLIGHT, CB_GO, CF_SPEED, CS_SUNSET);
        else if (u->pop_t && now - u->pop_t < (u->pop_kind == F3_POP_PB ? 3000u : 1900u))
            want(u, -1, u->pop_kind == F3_POP_PB ? CC_PODIUM : CC_WIN, u->pop_kind == F3_POP_PB ? CB_BEST : CB_ARMED,
                 u->pop_kind == F3_POP_PB ? CF_CONFETTI : CF_STARS, CS_SUNSET);
        else if (u->punch_t && now - u->punch_t < clip_len(CC_BOOST))
            want(u, -1, CC_BOOST, CB_ARMED, CF_SPEED, CS_SUNSET);
        else if (u->rec_t && now - u->rec_t < 1500)
            want(u, -1, CC_FLIGHT, CB_RECORD, -1, CS_SUNSET);
        else
            want(u, u->clip_b == CC_FLIGHT ? u->clip_a : -1, CC_FLIGHT, CB_ARMED, -1, CS_SUNSET);
    } else {
        if (since_show < 2200)
            want(u, CC_WAKE, CC_REST, CB_BOOT, CF_BURST, CS_SUNSET);
        else if (u->disarm_t && now - u->disarm_t < 2500)
            want(u, CC_PARK, CC_REST, CB_DISARMED, -1, CS_NIGHT);
        else
            want(u, u->clip_b == CC_REST ? u->clip_a : -1, CC_REST, CB_READY, -1, CS_NIGHT);
    }
    bool wind;
    u->sprite = pilot_frame(u == &CB[1], &wind);
    if (wind && u->ban == CB_ARMED && u->fx < 0)   // 7.0: blown back, with the speed lines
        u->fx = CF_SPEED, u->fx_t = now;
    u->blown = wind;
    u->bob = fr0g_ar_fighting() ? 0 : (int)lrintf(sinf(now / 1000.0f * 3) * 2);   // he stands still while he shoots: it saves drawing him 30 times a second
    u->shake = in->crash && now - u->crash_t < 600 ? (int)lrintf(sinf(now / 1000.0f * 70) * 5) : pilot_kick();
}
// 6.6d: the status line is plain pixel text now (Tom: no frames, chevrons or glow round it), wiped on from the left
static const struct {
    const char *t;
    uint32_t c;
    bool warn;
} BAN_TXT[CB_ALL] = {
    [CB_READY] = {"READY", C_W, false},        [CB_GO] = {"GO!", C_G, false},          [CB_ARMED] = {"ARMED", C_G, false},
    [CB_DISARMED] = {"DISARMED", C_M, false},  [CB_WARNING] = {"WARNING", C_A, true},  [CB_CRASH] = {"CRASH!", C_R, false},
    [CB_GAME_OVER] = {"GAME OVER", C_R, false}, [CB_RECOVERY] = {"RECOVERY", C_T, false}, [CB_LOW_BATTERY] = {"LOW BATT", C_R, true},
    [CB_LINK_LOST] = {"LINK LOST", C_R, true}, [CB_LAP] = {"LAP", C_A, false},          [CB_BEST] = {"NEW BEST", C_P, false},
    [CB_BOOT] = {"BOOT", C_A, false},          [CB_CONTINUE] = {"CONTINUE?", C_A, false}, [CB_FAILSAFE] = {"FAILSAFE", C_R, true},
    [CB_FINISH] = {"FINISH", C_G, false},      [CB_IDLE] = {"IDLE", C_M, false},       [CB_HOT] = {"OVERHEAT", C_R, true},
    [CB_RECORD] = {"REC", C_R, false},         [CB_TURTLE] = {"CRASH MODE", C_A, true}, [CB_NO_VIDEO] = {"NO VIDEO", C_R, true},
    [CB_LAND] = {"LAND NOW", C_R, true},           [CB_PAUSED] = {"PAUSED", C_M, false},   [CB_LINK_OK] = {"LINK OK", C_T, false},
    [CB_KILL] = {"KILL!", C_R, false},          [CB_AMMO] = {"AMMO UP", C_A, false},
    [CB_OUCH] = {"OUCH!", C_R, false},         [CB_CHAINGUN] = {"CHAINGUN", C_A, false},
};
static int ban_frame(const cab_t *u) {   // the wipe (0..8 while it runs), then a slow pulse on warnings
    const uint32_t e = now - u->ban_t;
    if (u->ban < 0)
        return 0;
    if (e < 180)
        return (int)(e / 20);
    return BAN_TXT[u->ban].warn ? 9 + (int)((now / 70) % 12) : 9;
}
static int fx_frame(const cab_t *u) {
    const int f = (int)((now - u->fx_t) / 100);
    return u->fx < 0 ? 0 : CF_LOOP[u->fx] ? f % 12 : f > 11 ? -1 : f;   // one-shot effects end
}

// ---------------------------------------------------------------- renderers
static void r_port(cab_t *u, surf_t *s, item_t *it) {
    const int W = it->x1 - it->x0, H = it->y1 - it->y0;
    // the scenery: 108 x 100 native, 2x at 1080; the panel shows 88 rows of it (the top 8 and bottom 4 cut)
    const int sf = (int)((now / 125) % 16);
    blit(s, CAB_SCN[u->scn][sf], 108, 0, 8, 108, 88, it->x0, it->y0, W, H, CPAL);
    // the pilot: 144 x 150 at 1.15x, standing on the bottom edge, bobbing; shaken in a crash
    const int pw = S(166), ph = S(173), px = it->x0 + (W - pw) / 2 + S(u->shake), py = it->y1 - ph + S(u->bob) + S(2);
    const lv_color_t *lit = pilot_pal(u->sprite);   // the muzzle flash on his face
    blit(s, pilot_art(u->sprite), 144, 0, 0, 144, 150, px, py, pw, ph, lit ? lit : PPAL);
    const int ff = fx_frame(u);
    if (u->fx >= 0 && ff >= 0)   // the effect over the portrait
        blit(s, CAB_FX[u->fx][ff], 110, 0, 0, 110, 48, it->x0 - S(2), it->y0 + S(18), S(220), S(96), CPAL);
}
static void r_ban(cab_t *u, surf_t *s, item_t *it) {
    if (u->ban < 0 || !BAN_TXT[u->ban].t)
        return;
    const char *t = BAN_TXT[u->ban].t;
    const int room = it->x1 - it->x0 - S(12);
    int k = FK(u, 3);
    tsp = 1;
    if (text_w(&FRC, t, k) > room)
        k = FK(u, 2);
    if (text_w(&FRC, t, k) > room)
        tsp = 0;
    uint32_t c = BAN_TXT[u->ban].c;
    const int f = ban_frame(u);
    if (f > 9)   // warnings breathe between full and a deeper red
        c = mixc(c, mixc(c, C_FILL, 100), (int)(127.5f * (1 + cosf((f - 9) * 6.2831853f / 12))));
    const int w = text_w(&FRC, t, k), h = CAB_HRC * k, x = (it->x0 + it->x1 - w) / 2, y = (it->y0 + it->y1 - h) / 2;
    const int cx1 = s->cx1;
    if (f < 9)   // the wipe: the word comes on from the left
        s->cx1 = s->cx1 < x + w * (f + 1) / 9 ? s->cx1 : x + w * (f + 1) / 9;
    text(s, &FRC, t, x, y, k, c, 0);
    s->cx1 = cx1, tsp = 1;
}
static void r_icon(cab_t *u, surf_t *s, item_t *it, int icon, int frame) {
    (void)u;
    blit(s, CAB_ICO[icon][frame & 7], 24, 0, 0, 24, 24, it->x0, it->y0, it->x1 - it->x0, it->y1 - it->y0, CPAL);
}
static void r_meter(cab_t *u, surf_t *s, int m, int pct, int x, int y) {
    if (pct < 0)
        return;
    const int lv = pct >= 100 ? 20 : (pct + 2) / 5;
    blit(s, CAB_MTR[m][lv], 104, 0, 0, 104, 20, S(x), S(y), S(208), S(40), CPAL);
}
// throttle: twelve segments across (red over 10, amber over 8), a white lip when lit, the peak in cream, a punch flash
static void r_thr(cab_t *u, surf_t *s, item_t *it) {
    const cab_in_t *in = u->in;
    const int n = 12, pitch = S(17), w = S(15), y = it->y0 + S(4), h = S(26);
    const int lit = (in->thr * n + 99) / 100, pk = (in->thr_pk * n + 50) / 100 - 1;
    const bool flash = u->punch_t && now - u->punch_t < 220;
    for (int j = 0; j < n; j++) {
        const int x = it->x0 + S(3) + j * pitch;
        const uint32_t c = j >= 10 ? C_R : j >= 8 ? C_A : C_G;
        if (j < lit) {
            rect(s, x, y, w, h, flash ? mixc(c, C_W, 150) : c);
            rect(s, x, y, w, S(3), C_W);
            rect(s, x, y + h - S(3), w, S(3), mixc(c, 0, 90));
        } else
            rect(s, x, y, w, h, j == pk ? mixc(C_D, C_W, 170) : C_D);
    }
    for (int j = 0; j <= n; j += 3)   // ticks under
        rect(s, it->x0 + S(3) + j * pitch - (j == n ? S(2) : 0), y + h + S(3), S(2), S(3), C_M);
}
// a pixel puck, a dotted crosshair, a veil under the throttle, the gate flashing when it's hit. 7.4: no trail
static void puck(const cab_t *u, const item_t *it, int k, int *X, int *Y) {   // where it goes
    const int P = S(3) < 2 ? 2 : S(3), W = it->x1 - it->x0, H = it->y1 - it->y0;
    *X = (int)lrintf(it->x0 + W / 2.0f + u->in->st[k * 2] * (W / 2.0f - P * 5)), *Y = (int)lrintf(it->y0 + H / 2.0f - u->in->st[k * 2 + 1] * (H / 2.0f - P * 5));
}
static void r_stick(cab_t *u, surf_t *s, item_t *it, int k) {
    const uint32_t col = k ? C_P : C_G;
    const int P = S(3) < 2 ? 2 : S(3);
    const int x0 = it->x0, y0 = it->y0, W = it->x1 - x0, H = it->y1 - y0;
    rect(s, x0, y0, W, H, C_FILL);
    // frame and grid
    rect(s, x0, y0, W, S(2), C_BEVEL), rect(s, x0, it->y1 - S(2), W, S(2), C_BEVEL);
    rect(s, x0, y0, S(2), H, C_BEVEL), rect(s, it->x1 - S(2), y0, S(2), H, C_BEVEL);
    for (int g = 1; g < 4; g++) {
        const int gx = x0 + W * g / 4, gy = y0 + H * g / 4;
        for (int t = y0 + P * 2; t < it->y1 - P; t += P * 3)
            rect(s, gx, t, P / 2 + 1, P / 2 + 1, g == 2 ? C_BORDER : C_D);
        for (int t = x0 + P * 2; t < it->x1 - P; t += P * 3)
            rect(s, t, gy, P / 2 + 1, P / 2 + 1, g == 2 ? C_BORDER : C_D);
    }
    int X, Y;
    puck(u, it, k, &X, &Y);
    if (k == 0)   // throttle veil: bands from the floor up to the stick
        for (int y = it->y1 - S(2) - P; y > Y; y -= P * 2)   // counted from the floor, so that they stand still
            rect(s, x0 + S(2), y, W - S(4), P, mixc(C_FILL, col, 34));
    // gate flashes: the edge lights where the stick hits it
    for (int j = 0; j < 4; j++) {
        if (!u->hit[k][j] || now - u->hit[k][j] >= 400)
            continue;
        const float q = (now - u->hit[k][j]) / 400.0f;
        const uint32_t c = mixc(col, C_BEVEL, (int)(255 * q));
        if (j == 0)
            rect(s, it->x1 - P, y0, P, H, c);
        else if (j == 1)
            rect(s, x0, y0, P, H, c);
        else if (j == 2)
            rect(s, x0, y0, W, P, c);
        else
            rect(s, x0, it->y1 - P, W, P, c);
    }
    // crosshair through the puck
    for (int t = x0 + P; t < it->x1 - P; t += P * 2)
        rect(s, t, Y, P / 2 + 1, P / 2 + 1, C_M);
    for (int t = y0 + P; t < it->y1 - P; t += P * 2)
        rect(s, X, t, P / 2 + 1, P / 2 + 1, C_M);
    const int R = P * 5;   // a pixel disc, dark rim, a cream glint
    for (int dy = -R - P; dy <= R + P; dy += P)
        for (int dx = -R - P; dx <= R + P; dx += P) {
            const int d2 = dx * dx + dy * dy;
            if (d2 <= R * R)
                rect(s, X + dx - P / 2, Y + dy - P / 2, P, P, col);
            else if (d2 <= (R + P) * (R + P))
                rect(s, X + dx - P / 2, Y + dy - P / 2, P, P, 0x000000);
        }
    rect(s, X - R / 2 - P / 2, Y - R / 2 - P / 2, P * 2, P * 2, C_W);
}
// a little cell: outline, nub, filled to its charge; a bright column runs at the edge while it charges
static void r_cells(cab_t *u, surf_t *s, item_t *it) {
    const cab_in_t *in = u->in;
    const uint32_t col = in->bat_lvl >= 2 ? C_R : in->bat_lvl == 1 || u->amt < 1 ? C_A : C_G;
    const uint32_t rim = in->beat > 0.3f ? mixc(C_M, C_R, (int)(255 * clampf_(in->beat))) : C_M;
    for (int i = 0; i < 4; i++) {
        const int x = it->x0 + S(4) + i * S(52), y = it->y0 + S(3), w = S(42), h = S(26), b = S(3) < 2 ? 2 : S(3);
        rect(s, x, y, w, h, rim);
        rect(s, x + b, y + b, w - 2 * b, h - 2 * b, C_FILL);
        rect(s, x + w, y + h / 2 - S(6), S(4), S(12), rim);
        const float lv = clampf_(u->amt - i);
        const int iw = w - 4 * b, fw = (int)lrintf(iw * lv);
        if (fw > 0) {
            rect(s, x + 2 * b, y + 2 * b, fw, h - 4 * b, col);
            rect(s, x + 2 * b, y + 2 * b, fw, b, mixc(col, C_W, 140));
        }
        if (u->chg && lv > 0.02f && lv < 0.98f)
            rect(s, x + 2 * b + fw - b, y + 2 * b, b, h - 4 * b, C_W);
    }
}
static void r_pack(cab_t *u, surf_t *s, item_t *it, int k) {
    const fr0g_pack_t *p = k ? &u->in->gog : &u->in->radio;
    const bool low = p->have && p->low;
    const int y = it->y0;
    blit(s, CAB_ICO[k ? CI_GOGGLES : CI_RADIO][low ? (now / 125) % 8 : 0], 24, 0, 0, 24, 24, it->x0 + S(2), y, S(34), S(34), CPAL);
    text(s, &FUI, low ? "LOW" : k ? "GOG" : "RAD", it->x0 + S(42), y + S(10), FK(u, 2), low ? C_R : C_M, 0);
    const int lit = p->have && !low ? (int)(p->pct * 5 + 0.5f) : 0;
    const uint32_t c = p->plugged ? C_T : p->pct <= 0.25f ? C_A : C_G;
    for (int i = 0; i < 5; i++) {
        const int x = it->x0 + S(82) + i * S(13);
        rect(s, x, y + S(10), S(10), S(12), i < lit ? c : C_D);
        if (i < lit)
            rect(s, x, y + S(10), S(10), S(2) < 1 ? 1 : S(2), mixc(c, C_W, 140));
    }
    char b[12];
    if (p->plugged)
        snprintf(b, sizeof(b), "PLUG");
    else if (p->have)
        snprintf(b, sizeof(b), "%.1f", p->v);
    else
        snprintf(b, sizeof(b), "-");
    text(s, &FMT, b, it->x1 - S(4), y + S(7), FK(u, 2), low ? C_R : C_W, 2);
}
static void render(cab_t *u, int id) {
    item_t *it = &u->it[id];
    surf_t *s = &u->sf[it->side];
    const cab_in_t *in = u->in;
    char b[24];
    switch (id) {
    case I_PORT: r_port(u, s, it); break;
    case I_BAN: r_ban(u, s, it); break;
    case I_THR_M: r_thr(u, s, it); break;
    case I_THR_V:
        snprintf(b, sizeof(b), "%d%%", in->thr);
        text(s, &FMT, b, (it->x0 + it->x1) / 2, it->y0 + S(2), FK(u, 5), C_W, 1);
        break;
    case I_G:
        snprintf(b, sizeof(b), "%d.%d", in->g10 / 10, in->g10 % 10);
        text(s, &FMT, b, it->x0 + S(4), it->y0, FK(u, 4), C_W, 0);
        break;
    case I_GPK:
        if (in->gpk10 > 12) {
            snprintf(b, sizeof(b), "PK %d.%d", in->gpk10 / 10, in->gpk10 % 10);
            text(s, &FUI, b, it->x1 - S(4), it->y0 + S(2), FK(u, 2), C_P, 2);
        }
        break;
    case I_SLH:
    case I_SRH: {
        const int k = id == I_SRH, a = (int)lrintf(in->st[k ? 2 : 1] * (k ? 100 : 50) + (k ? 0 : 50)), c = (int)lrintf(in->st[k ? 3 : 0] * 100);
        if (k)
            snprintf(b, sizeof(b), a ? "ROL %+d" : "ROL 0", a);
        else
            snprintf(b, sizeof(b), "THR %d", a);
        text(s, &FUI, b, it->x0 + S(6), it->y0 + S(1), FK(u, 2), C_M, 0);
        if (k)
            snprintf(b, sizeof(b), c ? "PIT %+d" : "PIT 0", c);
        else
            snprintf(b, sizeof(b), c ? "YAW %+d" : "YAW 0", c);
        text(s, &FUI, b, it->x1 - S(6), it->y0 + S(1), FK(u, 2), C_M, 2);
        break;
    }
    case I_STL: r_stick(u, s, it, 0); break;
    case I_STR: r_stick(u, s, it, 1); break;
    case I_QICO: r_icon(u, s, it, CI_QUAD, in->armed ? (int)(now / 125) : 0); break;
    case I_MOT:
        for (int i = 0; i < 4; i++) {   // 7.4: bars, no numbers
            const int y = it->y0 + i * S(52) + S(3), seg = u->seg[i];
            for (int j = 0; j < MSEG; j++) {
                const int x = it->x0 + S(46) + j * S(13);
                const uint32_t c = j >= 10 ? C_A : C_T;
                rect(s, x, y, S(11), S(34), j < seg ? c : C_D);
                if (j < seg)
                    rect(s, x, y, S(11), S(3), mixc(c, C_W, 140));
            }
        }
        break;
    case I_REC:
        if (in->rec) {
            rect(s, it->x0 + S(7), it->y0 + S(5), S(15), S(15), (now / 500) % 2 ? C_R : 0x852235);
            text(s, &FUI, "REC", it->x0 + S(58), it->y0 + S(3), FK(u, 3), C_R, 1);
        } else
            text(s, &FUI, "TIME", it->x0 + S(45), it->y0 + S(3), FK(u, 3), C_M, 1);
        break;
    case I_WATCH: r_icon(u, s, it, CI_STOPWATCH, in->armed ? (int)(now / 125) : 0); break;
    case I_TIME: {
        int k = 6;
        while (k > 3 && text_w(&FMT, u->r_time.cur, k) > 212)
            k--;
        roll_draw(s, &u->r_time, (it->x0 + it->x1) / 2, it->y0 + S(2), FK(u, k), C_W, 1);
        break;
    }
    case I_BOLT: r_icon(u, s, it, CI_BOLT, (int)(now / 125)); break;
    case I_CELL: {
        if (in->cv > 0)
            snprintf(b, sizeof(b), "%.2fV", in->cv);
        else
            snprintf(b, sizeof(b), "-.--V");
        const uint32_t base = in->bat_lvl >= 2 ? C_R : in->bat_lvl == 1 ? C_A : C_G;
        text(s, &FMT, b, (it->x0 + it->x1) / 2, it->y0 + S(2), FK(u, 5), in->beat > 0.3f ? mixc(base, C_R, (int)(255 * clampf_(in->beat))) : base, 1);
        break;
    }
    case I_CELLS: r_cells(u, s, it); break;
    case I_MAH: {
        int k = 4;
        while (k > 2 && text_w(&FMT, u->r_mah.cur, k) > S(140) / (u->s > 0.9f ? 1 : 1))
            k--;
        roll_draw(s, &u->r_mah, it->x0 + S(14), it->y0 + S(2), FK(u, k), C_W, 0);
        break;
    }
    case I_PK0: r_pack(u, s, it, 0); break;
    case I_PK1: r_pack(u, s, it, 1); break;
    case I_LICO: r_icon(u, s, it, CI_SIGNAL, in->link_lost || in->lq < 50 ? (int)(now / 125) : 7); break;
    case I_LQ:
        snprintf(b, sizeof(b), "%d", in->link_lost ? 0 : in->lq);
        text(s, &FMT, b, it->x1 - S(6), it->y0 + S(2), FK(u, 4), in->link_lost || in->lq < 50 ? C_R : in->lq < 70 ? C_A : C_W, 2);
        break;
    case I_SIG: r_meter(u, s, CM_SIGNAL, in->link_lost ? 0 : in->lq, 16, 536); break;
    case I_MICO: {
        const bool warn = in->crash || in->link_lost || in->hot || in->bat_lvl;
        r_icon(u, s, it, warn ? CI_WARNING : CI_GOGGLES, warn ? (int)(now / 125) : 0);
        break;
    }
    case I_TEMP:
        if (in->core > 0) {
            snprintf(b, sizeof(b), "FC %d~C", in->core);
            text(s, &FUI, b, it->x1 - S(4), it->y0 + S(2), FK(u, 2), in->hot ? C_R : C_W, 2);
        }
        text(s, &FUI, in->vtx, it->x1 - S(4), it->y0 + S(22), FK(u, 2), C_M, 2);
        break;
    case I_LNK:   // 7.0: the radio link, small
        for (int i = 0; i < 3; i++) {
            text(s, &FUI, in->lnk[i][0], it->x0 + S(6), it->y0 + S(2 + i * 18), FK(u, 2), i == 2 && in->old ? C_R : i ? C_M : C_W, 0);
            text(s, &FUI, in->lnk[i][1], it->x1 - S(6), it->y0 + S(2 + i * 18), FK(u, 2), i == 2 && in->old ? C_R : i ? C_M : C_W, 2);
        }
        break;
    case I_MODE: {
        const bool warn = in->crash || in->link_lost || in->hot || in->bat_lvl >= 2;
        const char *t = in->crash ? "CRASH" : !in->armed ? "IDLE" : in->angle ? "ANGLE" : in->horizon ? "HORZ" : "ACRO";
        text(s, &FRC, t, (it->x0 + it->x1) / 2, it->y0 + S(2), FK(u, 3), warn ? C_R : C_G, 1);
        break;
    }
    case I_MSUB:
        if (u->lamp) {   // 7.4: the quad's front lights are on
            text(s, &FUI, u->lamp == 1 ? "HIGH BEAMS" : "POLICE", (it->x0 + it->x1) / 2, it->y0 + S(2), FK(u, 3), u->lamp == 1 ? 0xFFF2C0 : now / 500 & 1 ? C_R : 0x5C8CFF, 1);
            break;
        }
        if (in->armed && in->air)
            snprintf(b, sizeof(b), "AIR MODE");
        else if (!in->armed && in->wheel)
            snprintf(b, sizeof(b), "%s", in->wheel);
        else
            snprintf(b, sizeof(b), in->name && in->name[0] ? "MK %s" : "STANDBY", in->name);
        text(s, &FUI, b, (it->x0 + it->x1) / 2, it->y0 + S(2), FK(u, 3), C_T, 1);
        break;
    default: break;
    }
}

// 7.6: does anything lie on top of a bar right now? If not, what changes in it goes straight to the screen; LVGL would look at every object of the HUD
// for each little piece
static bool covers(const lv_obj_t *o, const lv_area_t *a, int deep) {
    lv_area_t both;
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) || (!_lv_area_intersect(&both, &o->coords, a) && !lv_obj_has_flag(o, LV_OBJ_FLAG_OVERFLOW_VISIBLE)))
        return false;
    if (!deep || lv_obj_get_style_bg_opa(o, 0) || lv_obj_get_style_border_width(o, 0) || !lv_obj_check_type(o, &lv_obj_class))
        return true;
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++)   // an empty frame: it depends on what is in it
        if (covers(lv_obj_get_child(o, (int32_t)i), a, deep - 1))
            return true;
    return false;
}
static bool is_bare(lv_obj_t *cv) {
    lv_area_t a;
    lv_obj_get_coords(cv, &a);
    for (lv_obj_t *o = cv, *p; (p = lv_obj_get_parent(o)); o = p) {
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
            return false;
        for (uint32_t i = lv_obj_get_index(o) + 1, n = lv_obj_get_child_cnt(p); i < n; i++)
            if (covers(lv_obj_get_child(p, (int32_t)i), &a, 6))
                return false;
    }
    return !covers(lv_layer_top(), &a, 6) && !covers(lv_layer_sys(), &a, 6);
}
static void look_for_covers(cab_t *u) {
    for (int k = 0; k < 2; k++)
        u->sf[k].bare = lvgl_is_partial() && is_bare(u->sf[k].cv);
}

// redraw what changed: put each changed rectangle back from the base, then draw everything that reaches into it
static void part(cab_t *u, int i, int x0, int y0, int x1, int y1) {   // one stretch of an item
    const item_t *d = &u->it[i];
    surf_t *s = &u->sf[d->side];
    x0 = x0 < d->x0 ? d->x0 : x0, y0 = y0 < d->y0 ? d->y0 : y0, x1 = x1 > d->x1 ? d->x1 : x1, y1 = y1 > d->y1 ? d->y1 : y1;
    if (x1 <= x0 || y1 <= y0)
        return;
    clip(s, x0, y0, x1, y1);
    for (int y = s->cy0; y < s->cy1; y++)
        memcpy(&s->b[y * s->w + s->cx0], &s->base[y * s->w + s->cx0], sizeof(lv_color_t) * (s->cx1 - s->cx0));
    for (int j = 0; j < I_N; j++) {
        const item_t *o = &u->it[j];
        if (o->side == d->side && o->x0 < s->cx1 && o->x1 > s->cx0 && o->y0 < s->cy1 && o->y1 > s->cy0)
            render(u, j);
    }
    lv_area_t a;
    lv_obj_get_coords(s->cv, &a);
    const lv_area_t r = {a.x1 + s->cx0, a.y1 + s->cy0, a.x1 + s->cx1 - 1, a.y1 + s->cy1 - 1};
    if (!s->bare || !lvgl_direct(&s->b[s->cy0 * s->w + s->cx0], &r, s->w))
        lv_obj_invalidate_area(s->cv, &r);
    clip(s, 0, 0, s->w, s->h);
}
static void composite(cab_t *u) {
    for (int i = 0; i < I_N; i++)
        if (u->it[i].need)
            part(u, i, u->it[i].x0, u->it[i].y0, u->it[i].x1, u->it[i].y1), u->it[i].need = false;
}
#define KEY(id, ...)                                                                                                       \
    do {                                                                                                                   \
        const int k_[8] = {__VA_ARGS__};                                                                                   \
        item_t *it_ = &u->it[id];                                                                                          \
        if (!it_->valid || memcmp(it_->key, k_, sizeof(k_)))                                                               \
            memcpy(it_->key, k_, sizeof(k_)), it_->valid = true, it_->need = true;                                         \
    } while (0)
static uint32_t hash(const char *t) {
    uint32_t h = 2166136261u;
    while (*t)
        h = (h ^ (uint8_t)*t++) * 16777619u;
    return h;
}
static int q100(float v) { return (int)lrintf(v * 100); }

// 7.4: only what the puck and its crosshair leave or move onto
static void sticks(cab_t *u) {
    for (int k = 0; k < 2; k++) {
        const int id = k ? I_STR : I_STL;
        item_t *it = &u->it[id];
        const float *st = &u->in->st[k * 2];
        const float e[4] = {st[0], -st[0], st[1], -st[1]};
        bool hits = false;
        for (int j = 0; j < 4; j++) {
            if (e[j] > 0.97f && !u->hit[k][j])
                u->hit[k][j] = now | 1;
            if (e[j] < 0.9f && u->hit[k][j] && now - u->hit[k][j] > 400)
                u->hit[k][j] = 0;
            hits |= u->hit[k][j] && now - u->hit[k][j] < 420;
        }
        int X, Y;
        puck(u, it, k, &X, &Y);
        const int ox = u->spx[k], oy = u->spy[k], P = S(3) < 2 ? 2 : S(3), R = P * 6 + P;
#ifdef FR0G_TEST_FULL
        extern int fr0g_test_full;
        if (fr0g_test_full)
            it->valid = false, u->it[I_MOT].valid = false;
#endif
        KEY(id, hits ? (int)(now / 50) : 0, 0, 0, 0, 0, 0, 0, 0);
        if (it->need) {
            part(u, id, it->x0, it->y0, it->x1, it->y1), it->need = false;
        } else if (X != ox || Y != oy) {
            const int xa = X < ox ? X : ox, xb = (X > ox ? X : ox) + P, ya = Y < oy ? Y : oy, yb = (Y > oy ? Y : oy) + P, bx0 = xa - R, bx1 = xb + R, by0 = ya - R, by1 = yb + R;
            part(u, id, bx0, by0, bx1, by1);
            part(u, id, xa, it->y0, xb, by0), part(u, id, xa, by1, xb, it->y1);
            part(u, id, it->x0, ya, bx0, yb), part(u, id, bx1, ya, it->x1, yb);
        }
        u->spx[k] = X, u->spy[k] = Y;
    }
}
void cab_sticks(int f, uint32_t ms) {
    cab_t *u = &CB[f];
    if (!u->made || !u->on || !u->in || u->bare)
        return;
    now = ms;
    float *st = ((cab_in_t *)u->in)->st;
    st[0] = fr0g_gimbal_x(0), st[1] = fr0g_gimbal_y(0), st[2] = fr0g_gimbal_x(1), st[3] = fr0g_gimbal_y(1);
    look_for_covers(u);
    sticks(u);
}
// while he fights, between two whole pictures: just the light on the frog's face
bool cab_light(int f) {
    cab_t *u = &CB[f];
    item_t *it = &u->it[I_PORT];
    if (!u->made || !u->on || !u->in || !it->valid || !pilot_relight(f))
        return false;
    bool wind;
    look_for_covers(u);
    u->sprite = pilot_frame(f, &wind), it->key[2] = u->sprite;
    part(u, I_PORT, it->x0, it->y0, it->x1, it->y1);
    return true;
}
// a stretch of a bar goes dark, or gets its empty panel back
static void veil(cab_t *u, int side, int y0, int y1, bool dark) {
    surf_t *s = &u->sf[side];
    y1 = y1 > s->h ? s->h : y1;
    if (dark) {
        clip(s, 0, y0, s->w, y1), rect(s, 0, y0, s->w, y1 - y0, C_BG), clip(s, 0, 0, s->w, s->h);
    } else
        memcpy(s->b + y0 * s->w, s->base + y0 * s->w, sizeof(lv_color_t) * (size_t)(s->w * (y1 - y0)));
    lv_area_t a;
    lv_obj_get_coords(s->cv, &a);
    const lv_area_t r = {a.x1, a.y1 + y0, a.x2, a.y1 + y1 - 1};
    lv_obj_invalidate_area(s->cv, &r);
}

void cab_tick(int f, uint32_t ms, const cab_in_t *in) {
    cab_t *u = &CB[f];
    if (!u->made || !u->on)
        return;
    static cab_in_t kept[2];   // the sticks are drawn between two of these
    kept[f] = *in, in = &kept[f];
    now = ms, u->in = in;
    look_for_covers(u);
    static uint32_t last[2];
    const float dt = last[f] && ms > last[f] ? fminf((ms - last[f]) / 1000.0f, 0.1f) : 0.016f;
    last[f] = ms;
    {   // the seam between the bars and an analog picture
        const int gap = f ? (D.analog ? 15 : 8) : (D.analog ? 10 : 5);
        if (gap != u->gap) {
            u->gap = gap;
            lv_obj_set_size(u->seam, gap, u->SH);
            lv_obj_set_pos(u->seam, (f ? 1680 : 1120) - gap, 0);
        }
    }
    show_tick(u, in);
    // the four little cells: ease toward the charge, sweep up from empty when the pack goes in
    {
        const float tgt = in->cv > 0 ? clampf_((in->cv - 3.30f) / 0.90f) * 4 : 0;
        if (now - u->show_t < 600)
            u->amt = 0;
        u->chg = u->amt < tgt - 0.01f;
        if (u->chg)
            u->amt = fminf(tgt, u->amt + 1.8f * dt);
        else
            u->amt += (tgt - u->amt) * (1 - expf(-dt / 0.6f));
    }
    {   // rolling numbers
        char b[16];
        const int sec = in->tenths / 10;
        snprintf(b, sizeof(b), "%d:%02d", sec / 60, sec % 60);
        roll_set(&u->r_time, b);
        snprintf(b, sizeof(b), "%d", in->mah < 0 ? 0 : in->mah);
        roll_set(&u->r_mah, b);
    }
    const int scnf = (int)((ms / 125) % 16), anim8 = (int)(ms / 125);
    const bool fight = fr0g_ar_fighting();
    if (fight != u->fight) {   // the motors' panel goes dark, or comes back whole. The sticks stay (8.3)
        u->fight = fight;
        veil(u, 0, S(800), S(1080), fight);
        u->it[I_MOT].valid = u->it[I_QICO].valid = false;
    }
    const bool bare = false;   // 11.5: the sticks are always there, in a fight too
    if (bare != u->bare) {
        u->bare = bare;
        for (int k = 0; k < 2; k++) {
            const item_t *a = &u->it[k ? I_SRH : I_SLH], *b = &u->it[k ? I_STR : I_STL];
            veil(u, k, a->y0, b->y1, bare);
            u->it[k ? I_SRH : I_SLH].valid = u->it[k ? I_STR : I_STL].valid = false;
        }
    }
    KEY(I_PORT, u->scn, scnf, u->sprite, u->bob, u->shake, u->fx, fx_frame(u), 0);
    KEY(I_BAN, u->ban, ban_frame(u), 0, 0, 0, 0, 0, 0);
    KEY(I_THR_M, in->thr, in->thr_pk, u->punch_t && ms - u->punch_t < 220, 0, 0, 0, 0, 0);
    KEY(I_THR_V, in->thr, 0, 0, 0, 0, 0, 0, 0);
    KEY(I_G, in->g10, 0, 0, 0, 0, 0, 0, 0);
    KEY(I_GPK, in->gpk10, 0, 0, 0, 0, 0, 0, 0);
    if (!bare) {
        KEY(I_SLH, q100(in->st[1]), q100(in->st[0]), 0, 0, 0, 0, 0, 0);
        KEY(I_SRH, q100(in->st[2]), q100(in->st[3]), 0, 0, 0, 0, 0, 0);
        sticks(u);
    }
    if (!fight) {
        KEY(I_QICO, in->armed ? anim8 % 8 : 0, 0, 0, 0, 0, 0, 0, 0);
        const item_t *mo = &u->it[I_MOT];
        for (int i = 0; i < 4; i++) {
            const int v = in->rpm[i] > 0 ? in->rpm[i] : 0, was = u->seg[i];
            const float at = in->rpm_full > 0 ? (float)v * MSEG / (float)in->rpm_full : 0;
            const int seg = clampi(fabsf(at - (float)was) < 0.7f ? was : (int)lrintf(at), 0, MSEG);   // doesn't flicker between two
            if (seg == was)
                continue;
            u->seg[i] = seg;
            if (mo->valid)   // just the pieces that change
                part(u, I_MOT, mo->x0 + S(46) + (seg < was ? seg : was) * S(13), mo->y0 + i * S(52), mo->x0 + S(46) + (seg > was ? seg : was) * S(13), mo->y0 + i * S(52) + S(40));
        }
        KEY(I_MOT, 1, 0, 0, 0, 0, 0, 0, 0);
    }
    KEY(I_REC, in->rec, in->rec ? (int)((ms / 500) % 2) : 0, 0, 0, 0, 0, 0, 0);
    KEY(I_WATCH, in->armed ? anim8 % 8 : 0, 0, 0, 0, 0, 0, 0, 0);
    KEY(I_TIME, in->tenths / 10, roll_busy(&u->r_time) ? (int)(ms / 16) : 0, 0, 0, 0, 0, 0, 0);
    KEY(I_BOLT, anim8 % 8, 0, 0, 0, 0, 0, 0, 0);
    KEY(I_CELL, (int)lrintf(in->cv * 100), in->bat_lvl, (int)(in->beat * 8), 0, 0, 0, 0, 0);
    KEY(I_CELLS, (int)(u->amt * 200), u->chg, in->bat_lvl, (int)(in->beat * 8), 0, 0, 0, 0);
    KEY(I_MAH, in->mah, roll_busy(&u->r_mah) ? (int)(ms / 16) : 0, 0, 0, 0, 0, 0, 0);
    for (int k = 0; k < 2; k++) {
        const fr0g_pack_t *p = k ? &in->gog : &in->radio;
        KEY(k ? I_PK1 : I_PK0, p->have + 2 * p->plugged, p->low, p->have ? (int)lrintf(p->v * 10) : 0, (int)(p->pct * 5 + 0.5f), p->low ? anim8 % 8 : 0, p->pct <= 0.25f, 0, 0);
    }
    KEY(I_LICO, in->link_lost || in->lq < 50 ? anim8 % 8 : 7, 0, 0, 0, 0, 0, 0, 0);
    KEY(I_LQ, in->lq, in->link_lost, 0, 0, 0, 0, 0, 0);
    KEY(I_SIG, in->link_lost ? 0 : (in->lq + 2) / 5, 0, 0, 0, 0, 0, 0, 0);
    {
        const bool warn = in->crash || in->link_lost || in->hot || in->bat_lvl;
        KEY(I_MICO, warn, warn ? anim8 % 8 : 0, 0, 0, 0, 0, 0, 0);
    }
    KEY(I_TEMP, in->core, in->hot, (int)hash(in->vtx), 0, 0, 0, 0, 0);
    KEY(I_MODE, in->crash, in->armed, in->angle, in->horizon, in->link_lost || in->hot || in->bat_lvl >= 2, 0, 0, 0);
    {
        const uint32_t h = hash(in->lnk[0][0]) ^ hash(in->lnk[1][0]) * 3 ^ hash(in->lnk[2][0]) * 5;
        const uint32_t g = hash(in->lnk[0][1]) ^ hash(in->lnk[1][1]) * 3 ^ hash(in->lnk[2][1]) * 5;
        KEY(I_LNK, (int)h, (int)g, 0, 0, 0, 0, 0, 0);
    }
    u->lamp = fr0g_lights();
    KEY(I_MSUB, in->armed, in->air, (int)hash(in->name ? in->name : ""), u->lamp, u->lamp == 2 ? (int)(ms / 500 & 1) : 0, (int)hash(in->wheel ? in->wheel : ""), 0, 0);
    composite(u);
}
