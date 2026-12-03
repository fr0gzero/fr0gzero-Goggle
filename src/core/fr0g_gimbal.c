/*
 * fr0gOS 3.3 stick gimbals, shared by every theme.
 * Smooth: the stick position eases toward the newest value every goggle frame (about 35 ms time constant),
 * so slow telemetry still moves like a real gimbal; a fading trail shows where the stick has just been.
 * Anti-aliased: dot, glow, trail and crosshair are drawn with coverage blending, the plate is drawn once.
 * 4.0: the glow carries the stick's energy (it swells and brightens with stick speed, settles when still),
 * and full deflection lights the plate's edge where the stick meets the gate, like hitting the stop.
 */
#include <math.h>
#include <string.h>

#include "fr0g_hud_int.h"

#define TRAIL 18
static float gx[2], gy[2];                  // smoothed position, -1..1 (y up = +1)
static float tx[2][TRAIL], ty[2][TRAIL];    // trail, newest last
static float g_vel[2];                      // smoothed stick speed, full-scale units per second
static uint32_t g_last, g_trail;

// Each new stick sample: estimate how fast it is moving and lead it by up to one sample period, so a 20-30 Hz
// stream (HDZero OSD link) or slower (ELRS telemetry) still draws as a fluid, low-latency gimbal.
static float raw[4], vel[4];
static uint32_t raw_t[4], per[4] = {50, 50, 50, 50};
static float st_pred(int i, uint32_t ms) {
    const float v = D.stk[i] / 99.5f - 1.0f;
    if (v != raw[i]) {
        const uint32_t dt = ms - raw_t[i];
        if (raw_t[i] && dt > 5 && dt < 250) {
            vel[i] = (v - raw[i]) / dt;
            per[i] = (per[i] * 3 + dt) / 4;
        } else
            vel[i] = 0;
        raw[i] = v, raw_t[i] = ms;
    }
    (void)vel, (void)per;
    return v;   // 3.5: no lead. Prediction overshot then snapped back to the sample: that was the jitter
}

void fr0g_gimbal_tick(uint32_t ms) {
    const float dt = g_last ? (float)(ms - g_last) : 16.0f;
    g_last = ms;
    const float k = 1.0f - expf(-(dt > 100 ? 100 : dt) / 28.0f);
    const float X[2] = {st_pred(0, ms), st_pred(2, ms)}, Y[2] = {st_pred(1, ms), st_pred(3, ms)};   // left: yaw / throttle, right: roll / pitch
    const float kv = 1.0f - expf(-(dt > 100 ? 100 : dt) / 90.0f);
    for (int i = 0; i < 2; i++) {
        const float ox = gx[i], oy = gy[i];
        gx[i] += (X[i] - gx[i]) * k;
        gy[i] += (Y[i] - gy[i]) * k;
        const float v = dt > 0.5f ? hypotf(gx[i] - ox, gy[i] - oy) * 1000.0f / dt : 0;
        g_vel[i] += (v - g_vel[i]) * kv;
    }
    if (ms - g_trail >= 16) {
        g_trail = ms;
        for (int i = 0; i < 2; i++) {
            memmove(tx[i], tx[i] + 1, sizeof(float) * (TRAIL - 1));
            memmove(ty[i], ty[i] + 1, sizeof(float) * (TRAIL - 1));
            tx[i][TRAIL - 1] = gx[i], ty[i][TRAIL - 1] = gy[i];
        }
    }
}
float fr0g_gimbal_x(int stick) { return gx[stick & 1]; }
float fr0g_gimbal_y(int stick) { return gy[stick & 1]; }

// ---- anti-aliased primitives (blend over what is there)
static void px(f3cv_t *c, int x, int y, lv_color_t col, float a) {
    if (x < 0 || y < 0 || x >= c->w || y >= c->h || a <= 0.004f)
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
static void glow(f3cv_t *c, float x, float y, float r, lv_color_t col, float a) {   // soft radial falloff
    const int x0 = (int)floorf(x - r), x1 = (int)ceilf(x + r), y0 = (int)floorf(y - r), y1 = (int)ceilf(y + r);
    for (int yy = y0; yy <= y1; yy++)
        for (int xx = x0; xx <= x1; xx++) {
            const float d = hypotf(xx + 0.5f - x, yy + 0.5f - y) / r;
            if (d < 1)
                px(c, xx, yy, col, a * (1 - d) * (1 - d));
        }
}
static void seg(f3cv_t *c, float x0, float y0, float x1, float y1, float w, lv_color_t col, float a) {
    const float len = hypotf(x1 - x0, y1 - y0);
    const int n = (int)(len / 0.7f) + 1;
    for (int i = 0; i <= n; i++) {   // stamp light discs; overlapping alpha stays modest
        const float t = (float)i / n;
        disc(c, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, w * 0.5f, col, a * 0.35f);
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

void gimbal_draw(gimbal_t *g) {
    const int k0 = g->stick & 1;
    float en = g_vel[k0] / 6.0f;   // energy 0..1: a full-range flick in about a third of a second is 1
    en = en < 0.02f ? 0 : en > 1 ? 1 : en;
    const float tsum = tx[k0][0] + ty[k0][0] + tx[k0][TRAIL / 2] + ty[k0][TRAIL / 2] + en * 0.5f;
    if (g->bg_ok && fabsf(gx[k0] - g->lx) < 0.002f && fabsf(gy[k0] - g->ly) < 0.002f && fabsf(tsum - g->lt) < 0.002f)
        return;   // nothing moved: no redraw, no invalidate (keeps the goggle's frame time down)
    g->lx = gx[k0], g->ly = gy[k0], g->lt = tsum;
    if (!g->bg_ok)
        plate(g);
    f3cv_t *c = &g->c;
    const gimbal_style_t *S = &g->st;
    memcpy(c->b, g->bg, sizeof(lv_color_t) * c->w * c->h);
    const float W = (float)c->w, s = g->s, dr = fmaxf(W * 0.055f, 3.2f * s), m = dr + 3 * s, half = W / 2 - m;
    const int k = g->stick & 1;
    float X = W / 2 + gx[k] * half, Y = W / 2 - gy[k] * half;
    if (S->round) {   // keep the dot inside the circle
        const float dx = X - W / 2, dy = Y - W / 2, d = hypotf(dx, dy);
        if (d > half)
            X = W / 2 + dx * half / d, Y = W / 2 + dy * half / d;
    }
    // crosshair that follows the stick
    hline(c, Y - 0.5f, 3 * s, W - 3 * s, S->axis, 0.45f);
    vline(c, X - 0.5f, 3 * s, W - 3 * s, S->axis, 0.45f);
    // trail
    float px0 = 0, py0 = 0;
    for (int i = 0; i < TRAIL; i++) {
        float x = W / 2 + tx[k][i] * half, y = W / 2 - ty[k][i] * half;
        if (S->round) {
            const float dx = x - W / 2, dy = y - W / 2, d = hypotf(dx, dy);
            if (d > half)
                x = W / 2 + dx * half / d, y = W / 2 + dy * half / d;
        }
        if (i)
            seg(c, px0, py0, x, y, (1.0f + 2.0f * i / TRAIL) * s, S->trail, (float)i / TRAIL);
        px0 = x, py0 = y;
    }
    // the stop: full deflection lights the edge of the plate where the stick meets the gate (throttle: only
    // the top, zero throttle is where it lives)
    {
        const float ex = fabsf(gx[k]), ey = fabsf(gy[k]), L = W * 0.2f, e0 = 0.9f;
        if (ex > e0) {
            const float a = (ex - e0) / (1 - e0), x = gx[k] > 0 ? W - 2.2f * s : 1.2f * s;
            for (int i = 0; i < 2; i++)
                vline(c, x + (gx[k] > 0 ? -i : i) * s, Y - L * (1 - 0.3f * i), Y + L * (1 - 0.3f * i), S->dot, a * (i ? 0.35f : 0.95f));
            glow(c, gx[k] > 0 ? W : 0, Y, L * 0.9f, S->glow, 0.35f * a);
        }
        if (ey > e0 && (k == 1 || gy[k] > 0)) {
            const float a = (ey - e0) / (1 - e0), y = gy[k] > 0 ? 1.2f * s : W - 2.2f * s;
            for (int i = 0; i < 2; i++)
                hline(c, y + (gy[k] > 0 ? i : -i) * s, X - L * (1 - 0.3f * i), X + L * (1 - 0.3f * i), S->dot, a * (i ? 0.35f : 0.95f));
            glow(c, X, gy[k] > 0 ? 0 : W, L * 0.9f, S->glow, 0.35f * a);
        }
    }
    glow(c, X, Y, dr * (2.8f + 1.4f * en), S->glow, 0.42f + 0.4f * en);
    disc(c, X, Y, dr, S->dot, 1);
    disc(c, X - dr * 0.3f, Y - dr * 0.3f, dr * 0.35f, lv_color_hex(0xFFFFFF), 0.7f);
    lv_obj_invalidate(g->cv);
}
