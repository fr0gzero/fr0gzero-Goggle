/*
 * fr0gOS stick gimbals, shared by every theme.
 * Smooth: the stick position eases toward the newest value every goggle frame, so slow telemetry still moves like a real gimbal.
 * 7.4: the two stick boxes were half of all the HUD's drawing. The trail, the ripples and the glows that swelled with speed are gone, and
 * only what the puck and its crosshair leave behind or move onto is drawn again: a few hundred pixels instead of 23 000.
 */
#include <math.h>
#include <string.h>

#include "fr0g_hud_int.h"

static float gx[2], gy[2];                  // smoothed position, -1..1 (y up = +1)
static uint32_t g_last;

// 4.2: two sources. The radio's own sticks (fr0g ELRS TX build, ~66 Hz, straight from the handset) win
// whenever they are fresh; otherwise the quad's (HDZero OSD stream or ELRS telemetry, 15-60 Hz). The easing
// time follows how often samples really arrive (about half a sample period), so a fast source is snappy and
// a slow one still glides instead of stepping.
int fr0g_stick(int k) {
    if (fr0g_rs_fresh()) {
        const int v = (int)lrintf((fr0g_rs(k) + 1) * 99.5f);
        return v < 0 ? 0 : v > 199 ? 199 : v;
    }
    return D.stk[k & 3];
}
static float src_val(int i) { return fr0g_rs_fresh() ? fr0g_rs(i) : D.stk[i] / 99.5f - 1.0f; }
static float period_ms = 33;   // measured time between samples of the source in use

void fr0g_gimbal_tick(uint32_t ms) {
    const float dt = g_last ? (float)(ms - g_last) : 16.0f;
    g_last = ms;
    {   // sample period: a new radio frame, or a change in the quad's stick values
        static uint32_t last_stamp, last_ms;
        static int last_stk[4];
        bool fresh_sample = false;
        if (fr0g_rs_fresh()) {
            const uint32_t st = fr0g_rs_stamp();
            if (st != last_stamp) {
                if (last_stamp && st - last_stamp < 200)
                    period_ms += ((float)(st - last_stamp) - period_ms) * 0.2f;
                last_stamp = st;
            }
        } else {
            for (int k = 0; k < 4; k++)
                fresh_sample |= D.stk[k] != last_stk[k], last_stk[k] = D.stk[k];
            if (fresh_sample) {
                if (last_ms && ms - last_ms < 200)
                    period_ms += ((float)(ms - last_ms) - period_ms) * 0.2f;
                last_ms = ms;
            }
        }
        fr0g_rs_map_check();
    }
    float tau = period_ms * 0.5f;
    tau = tau < 6 ? 6 : tau > 28 ? 28 : tau;
    const float k = 1.0f - expf(-(dt > 100 ? 100 : dt) / tau);
    const float X[2] = {src_val(0), src_val(2)}, Y[2] = {src_val(1), src_val(3)};   // left: yaw / throttle, right: roll / pitch
    for (int i = 0; i < 2; i++)
        gx[i] += (X[i] - gx[i]) * k, gy[i] += (Y[i] - gy[i]) * k;
}
float fr0g_gimbal_x(int stick) { return gx[stick & 1]; }
float fr0g_gimbal_y(int stick) { return gy[stick & 1]; }

// ---- anti-aliased primitives (blend over what is there), inside the part that is being redrawn
static int cx0, cy0, cx1 = 1 << 15, cy1 = 1 << 15;
static void px(f3cv_t *c, int x, int y, lv_color_t col, float a) {
    if (x < 0 || y < 0 || x >= c->w || y >= c->h || x < cx0 || y < cy0 || x >= cx1 || y >= cy1 || a <= 0.004f)
        return;
    lv_color_t *p = &c->b[y * c->w + x];
    *p = lv_color_mix(col, *p, (lv_opa_t)(a >= 1 ? 255 : a * 255));
}
static void disc(f3cv_t *c, float x, float y, float r, lv_color_t col, float a) {
    const int x0 = (int)floorf(x - r - 1), x1 = (int)ceilf(x + r + 1), y0 = (int)floorf(y - r - 1), y1 = (int)ceilf(y + r + 1);
    for (int yy = y0; yy <= y1; yy++)
        for (int xx = x0; xx <= x1; xx++) {
            const float d = hypotf(xx + 0.5f - x, yy + 0.5f - y), cov = r + 0.5f - d;
            if (cov > 0)
                px(c, xx, yy, col, a * (cov > 1 ? 1 : cov));
        }
}
static void ring(f3cv_t *c, float cx, float cy, float r, float w, lv_color_t col, float a) {
    const int x0 = (int)floorf(cx - r - w), x1 = (int)ceilf(cx + r + w), y0 = (int)floorf(cy - r - w), y1 = (int)ceilf(cy + r + w);
    for (int yy = y0; yy <= y1; yy++)
        for (int xx = x0; xx <= x1; xx++) {
            const float d = fabsf(hypotf(xx + 0.5f - cx, yy + 0.5f - cy) - r), cov = w * 0.5f + 0.5f - d;
            if (cov > 0)
                px(c, xx, yy, col, a * (cov > 1 ? 1 : cov));
        }
}
static void hline(f3cv_t *c, float y, float x0, float x1, lv_color_t col, float a) {
    const int yi = (int)floorf(y);
    const float f = y - yi;
    for (int x = (int)x0; x <= (int)x1; x++)
        px(c, x, yi, col, a * (1 - f)), px(c, x, yi + 1, col, a * f);
}
static void vline(f3cv_t *c, float x, float y0, float y1, lv_color_t col, float a) {
    const int xi = (int)floorf(x);
    const float f = x - xi;
    for (int y = (int)y0; y <= (int)y1; y++)
        px(c, xi, y, col, a * (1 - f)), px(c, xi + 1, y, col, a * f);
}

void gimbal_make(gimbal_t *g, lv_obj_t *parent, lv_color_t *buf, lv_color_t *bgbuf, int x, int y, int size, int stick, const gimbal_style_t *st_, float s) {
    g->c.b = buf, g->c.w = size, g->c.h = size;
    g->bg = bgbuf, g->bg_ok = false, g->stick = stick, g->st = *st_, g->s = s;
    g->cv = lv_canvas_create(parent);
    lv_canvas_set_buffer(g->cv, buf, size, size, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(g->cv, x, y);
    f3_clear(&g->c, st_->bg);
    g->lx = g->ly = 9;
}

static void plate(gimbal_t *g) {
    f3cv_t b = {g->bg, g->c.w, g->c.h};
    const gimbal_style_t *S = &g->st;
    const float W = (float)b.w, cx = W / 2, s = g->s;
    f3_clear(&b, S->bg);
    if (S->round) {
        disc(&b, cx, cx, cx - 1, S->plate, 1);
        for (int i = 1; i <= 3; i++)
            ring(&b, cx, cx, (cx - 2) * i / 3.0f, i == 3 ? 1.2f * s : 0.8f * s, i == 3 ? S->ring : S->grid, 1);
    } else {
        const float r = W * 0.1f;   // rounded square
        for (int yy = 0; yy < b.h; yy++)
            for (int xx = 0; xx < b.w; xx++) {
                const float qx = fmaxf(fabsf(xx + 0.5f - cx) - (cx - r - 0.5f), 0), qy = fmaxf(fabsf(yy + 0.5f - cx) - (cx - r - 0.5f), 0);
                const float cov = r - hypotf(qx, qy) + 0.5f;
                if (cov > 0)
                    px(&b, xx, yy, S->plate, cov > 1 ? 1 : cov);
            }
        for (int i = 1; i < 4; i++) {
            hline(&b, W * i / 4, 3 * s, W - 3 * s, S->grid, 0.8f);
            vline(&b, W * i / 4, 3 * s, W - 3 * s, S->grid, 0.8f);
        }
        const float L = W * 0.16f, m = 1.5f * s;   // corner brackets
        hline(&b, m, m, m + L, S->ring, 1), vline(&b, m, m, m + L, S->ring, 1);
        hline(&b, m, W - m - L, W - m, S->ring, 1), vline(&b, W - m - 1, m, m + L, S->ring, 1);
        hline(&b, W - m - 1, m, m + L, S->ring, 1), vline(&b, m, W - m - L, W - m, S->ring, 1);
        hline(&b, W - m - 1, W - m - L, W - m, S->ring, 1), vline(&b, W - m - 1, W - m - L, W - m, S->ring, 1);
    }
    hline(&b, cx - 0.5f, cx - 5 * s, cx + 5 * s, S->ring, 0.9f);   // centre mark
    vline(&b, cx - 0.5f, cx - 5 * s, cx + 5 * s, S->ring, 0.9f);
    g->bg_ok = true;
}

// one stretch of the box: the plate, the throttle's veil, the crosshair, the puck, the gate lights
static void part(gimbal_t *g, int x0, int y0, int x1, int y1, float X, float Y) {
    f3cv_t *c = &g->c;
    const gimbal_style_t *S = &g->st;
    const float s = g->s, W = (float)c->w, dr = fmaxf(W * 0.05f, 3.2f * s);
    x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0, x1 = x1 > c->w ? c->w : x1, y1 = y1 > c->h ? c->h : y1;
    if (x1 <= x0 || y1 <= y0)
        return;
    cx0 = x0, cy0 = y0, cx1 = x1, cy1 = y1;
    const int in = (int)(3 * s), Xi = (int)lrintf(X), Yi = (int)lrintf(Y), veil = g->stick & 1 ? c->h : Yi;
    for (int y = y0; y < y1; y++) {
        lv_color_t *to = &c->b[y * c->w];
        memcpy(to + x0, g->bg + y * c->w + x0, sizeof(lv_color_t) * (size_t)(x1 - x0));
        if (y >= veil && y < c->h - in)
            for (int x = x0 > in ? x0 : in; x < x1 && x < c->w - in; x++)
                to[x] = lv_color_mix(S->axis, to[x], 26);
        if (y >= in && y < c->h - in && Xi >= x0 && Xi < x1)
            to[Xi] = lv_color_mix(S->axis, to[Xi], 130);
        if (y == Yi)
            for (int x = x0 > in ? x0 : in; x < x1 && x < c->w - in; x++)
                to[x] = lv_color_mix(S->axis, to[x], 130);
    }
    for (int k = 0; k < 4; k++) {   // full deflection lights the edge the stick is against
        if (!(g->gate >> k & 1))
            continue;
        const int t = (int)fmaxf(2, 2.4f * s), L = c->w;
        const int q[4][4] = {{L - t, 0, L, L}, {0, 0, t, L}, {0, 0, L, t}, {0, L - t, L, L}};
        for (int y = q[k][1] > y0 ? q[k][1] : y0; y < q[k][3] && y < y1; y++)
            for (int x = q[k][0] > x0 ? q[k][0] : x0; x < q[k][2] && x < x1; x++)
                c->b[y * c->w + x] = S->dot;
    }
    if (X + dr * 2.1f >= (float)x0 && X - dr * 2.1f <= (float)x1 && Y + dr * 2.1f >= (float)y0 && Y - dr * 2.1f <= (float)y1) {
        ring(c, X, Y, dr * 1.75f, 1.2f * s, S->dot, 0.45f);
        disc(c, X, Y, dr, S->dot, 1);
        ring(c, X, Y, dr * 0.62f, 0.9f * s, S->bg, 0.35f);
        disc(c, X - dr * 0.3f, Y - dr * 0.3f, dr * 0.32f, lv_color_hex(0xFFFFFF), 0.7f);
    }
    cx0 = cy0 = 0, cx1 = cy1 = 1 << 15;
    lv_area_t a;
    lv_obj_get_coords(g->cv, &a);
    const lv_area_t r = {a.x1 + x0, a.y1 + y0, a.x1 + x1 - 1, a.y1 + y1 - 1};
    lv_obj_invalidate_area(g->cv, &r);
}
void gimbal_draw(gimbal_t *g) {
    const int k = g->stick & 1;
    const float W = (float)g->c.w, s = g->s, dr = fmaxf(W * 0.05f, 3.2f * s), m = dr + 4 * s, half = W / 2 - m;
    float X = W / 2 + gx[k] * half, Y = W / 2 - gy[k] * half;
    if (g->st.round) {   // keep the dot inside the circle
        const float dx = X - W / 2, dy = Y - W / 2, d = hypotf(dx, dy);
        if (d > half)
            X = W / 2 + dx * half / d, Y = W / 2 + dy * half / d;
    }
    X = roundf(X * 2) * .5f, Y = roundf(Y * 2) * .5f;   // half a pixel is as fine as anyone can see: a stick held still draws nothing
    int gate = 0;
    const float e[4] = {gx[k], -gx[k], gy[k], k ? -gy[k] : 0};   // right, left, up, down. The throttle rests at the bottom: that's no news
    for (int j = 0; j < 4; j++)
        gate |= (e[j] > (g->gate >> j & 1 ? 0.93f : 0.97f)) << j;
#ifdef FR0G_TEST_FULL
    extern int fr0g_test_full;   // the test rig: draw it all, to compare with
    if (fr0g_test_full)
        g->lx = 9;
#endif
    const bool all = !g->bg_ok || g->lx > 8 || gate != g->gate;
    if (!all && X == g->px && Y == g->py)
        return;
    if (!g->bg_ok)
        plate(g);
    g->gate = gate, g->lx = 0;
    const float ox = g->px, oy = g->py;
    g->px = X, g->py = Y;
    if (all) {
        part(g, 0, 0, g->c.w, g->c.h, X, Y);
        return;
    }
    const float R = dr * 1.75f + 1.2f * s + 1.5f;
    const int xa = (int)fminf(X, ox) - 1, xb = (int)fmaxf(X, ox) + 2, ya = (int)fminf(Y, oy) - 1, yb = (int)fmaxf(Y, oy) + 2;
    const int bx0 = (int)(fminf(X, ox) - R), bx1 = (int)(fmaxf(X, ox) + R) + 1, by0 = (int)(fminf(Y, oy) - R), by1 = (int)(fmaxf(Y, oy) + R) + 1;
    part(g, bx0, by0, bx1, by1, X, Y);                                              // round the puck, where it was and where it is
    part(g, xa, 0, xb, by0, X, Y), part(g, xa, by1, xb, g->c.h, X, Y);              // the crosshair above and below it
    part(g, 0, ya, bx0, yb, X, Y), part(g, bx1, ya, g->c.w, yb, X, Y);              // and either side, with the edge of the veil
}
