/*
 * fr0gOS 3.3 stick gimbals, shared by every theme.
 * Smooth: the stick position eases toward the newest value every goggle frame (about 35 ms time constant),
 * so slow telemetry still moves like a real gimbal; a fading trail shows where the stick has just been.
 * Anti-aliased: dot, glow, trail and crosshair are drawn with coverage blending, the plate is drawn once.
 * 4.0: the glow carries the stick's energy (it swells and brightens with stick speed, settles when still),
 * and full deflection lights the plate's edge where the stick meets the gate, like hitting the stop.
 * 6.5: bigger and more alive. A longer comet trail that warms toward the puck, afterimages on fast flicks,
 * motion blur on the puck, a dashed outer ring that spins with the stick's energy, a ripple where the stick
 * snaps back, a pulse when it settles home, rulers that track the stick along the edges, a crosshair that
 * fades away from the puck, a throttle fill rising from the floor, and a slow breath when the sticks rest.
 */
#include <math.h>
#include <string.h>

#include "fr0g_hud_int.h"

#define TRAIL 30
static float gx[2], gy[2];                  // smoothed position, -1..1 (y up = +1)
static float tx[2][TRAIL], ty[2][TRAIL];    // trail, newest last
static float g_vel[2];                      // smoothed stick speed, full-scale units per second
static uint32_t g_last, g_trail;
// 6.5 events, per stick: ripples where it snaps back, a pulse when it comes home, gate hits per side
#define NRIP 3
static float rip_x[2][NRIP], rip_y[2][NRIP];
static uint32_t rip_t[2][NRIP], home_t[2], gate_t[2][4];
static float pvx[2], pvy[2];
static bool g_out[2], g_gate[2][4];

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
    const float kv = 1.0f - expf(-(dt > 100 ? 100 : dt) / 90.0f);
    for (int i = 0; i < 2; i++) {
        const float ox = gx[i], oy = gy[i];
        gx[i] += (X[i] - gx[i]) * k;
        gy[i] += (Y[i] - gy[i]) * k;
        const float v = dt > 0.5f ? hypotf(gx[i] - ox, gy[i] - oy) * 1000.0f / dt : 0;
        g_vel[i] += (v - g_vel[i]) * kv;
        if (dt > 0.5f) {   // 6.5: a quick reversal throws a ripple; coming home from a throw sends a pulse
            const float vx = (gx[i] - ox) * 1000.0f / dt, vy = (gy[i] - oy) * 1000.0f / dt;
            const float sp = hypotf(vx, vy), psp = hypotf(pvx[i], pvy[i]);
            if (sp > 2.5f && psp > 2.5f && vx * pvx[i] + vy * pvy[i] < -0.3f * sp * psp) {
                int o = 0;
                for (int j = 1; j < NRIP; j++)
                    if (rip_t[i][j] < rip_t[i][o])
                        o = j;
                if (ms - rip_t[i][(o + NRIP - 1) % NRIP] > 120)
                    rip_x[i][o] = ox, rip_y[i][o] = oy, rip_t[i][o] = ms | 1;
            }
            pvx[i] += (vx - pvx[i]) * 0.5f, pvy[i] += (vy - pvy[i]) * 0.5f;
            const float d = hypotf(gx[i], gy[i]);
            if (d > 0.3f)
                g_out[i] = true;
            else if (d < 0.05f && g_out[i])
                g_out[i] = false, home_t[i] = ms | 1;
            const float e[4] = {gx[i], -gx[i], gy[i], -gy[i]};   // right, left, up, down
            for (int j = 0; j < 4; j++) {
                if (e[j] > 0.97f && !g_gate[i][j])
                    gate_t[i][j] = ms | 1;
                g_gate[i][j] = e[j] > 0.97f ? true : e[j] < 0.9f ? false : g_gate[i][j];
            }
        }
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
    g->lms = 0, g->spin = 0, g->tfill = NULL;
    if (stick == 0) {   // 6.5: the throttle fill, a light veil from the floor up to the throttle line
        g->tfill = lv_obj_create(parent);
        lv_obj_remove_style_all(g->tfill);
        lv_obj_clear_flag(g->tfill, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(g->tfill, st_->axis, 0);
        lv_obj_set_style_bg_opa(g->tfill, 26, 0);
        lv_obj_set_style_bg_grad_color(g->tfill, st_->axis, 0);
        lv_obj_set_pos(g->tfill, x, y + size), lv_obj_set_size(g->tfill, size, 1);
    }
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

static float age(uint32_t t0, float dur) {   // 0..1 through an effect, or -1 when it isn't running
    if (!t0)
        return -1;
    const float q = (float)(g_last - t0) / dur;
    return q >= 1 ? -1 : q;
}
static void dashring(f3cv_t *c, float cx, float cy, float r, float w, float rot, int n, lv_color_t col, float a) {
    const int x0 = (int)floorf(cx - r - w), x1 = (int)ceilf(cx + r + w), y0 = (int)floorf(cy - r - w), y1 = (int)ceilf(cy + r + w);
    for (int yy = y0; yy <= y1; yy++)
        for (int xx = x0; xx <= x1; xx++) {
            const float dx = xx + 0.5f - cx, dy = yy + 0.5f - cy, d = fabsf(hypotf(dx, dy) - r), cov = w * 0.5f + 0.5f - d;
            if (cov <= 0)
                continue;
            const float ph = fmodf((atan2f(dy, dx) + rot) * n / 6.2831853f + 64.0f, 1.0f);
            if (ph < 0.55f)
                px(c, xx, yy, col, a * (cov > 1 ? 1 : cov) * (ph < 0.08f ? ph / 0.08f : ph > 0.47f ? (0.55f - ph) / 0.08f : 1));
        }
}

void gimbal_draw(gimbal_t *g) {
    const int k0 = g->stick & 1;
    float en = g_vel[k0] / 6.0f;   // energy 0..1: a full-range flick in about a third of a second is 1
    en = en < 0.02f ? 0 : en > 1 ? 1 : en;
    // anything animating on its own? ripples, the home pulse, a gate hit, the idle breath
    bool live = age(home_t[k0], 340) >= 0;
    for (int j = 0; j < NRIP; j++)
        live |= age(rip_t[k0][j], 420) >= 0;
    for (int j = 0; j < 4; j++)
        live |= age(gate_t[k0][j], 260) >= 0;
    const float tsum = tx[k0][0] + ty[k0][0] + tx[k0][TRAIL / 2] + ty[k0][TRAIL / 2] + en * 0.5f;
    const bool still = g->bg_ok && fabsf(gx[k0] - g->lx) < 0.002f && fabsf(gy[k0] - g->ly) < 0.002f && fabsf(tsum - g->lt) < 0.002f;
    if (still && !live && g_last - g->lms < 66)
        return;   // nothing moving: breathe at 15 fps, otherwise no redraw (keeps the goggle's frame time down)
    const float dts = g->lms ? fminf((float)(g_last - g->lms), 100) / 1000.0f : 0;
    g->lms = g_last | 1;
    g->lx = gx[k0], g->ly = gy[k0], g->lt = tsum;
    if (!g->bg_ok)
        plate(g);
    f3cv_t *c = &g->c;
    const gimbal_style_t *S = &g->st;
    memcpy(c->b, g->bg, sizeof(lv_color_t) * c->w * c->h);
    const float W = (float)c->w, s = g->s, dr = fmaxf(W * 0.05f, 3.2f * s), m = dr + 4 * s, half = W / 2 - m;
    const int k = k0;
    float X = W / 2 + gx[k] * half, Y = W / 2 - gy[k] * half;
    if (S->round) {   // keep the dot inside the circle
        const float dx = X - W / 2, dy = Y - W / 2, d = hypotf(dx, dy);
        if (d > half)
            X = W / 2 + dx * half / d, Y = W / 2 + dy * half / d;
    }
    // throttle: the veil from the floor to the throttle line (an LVGL rect over the canvas, cheap)
    if (g->tfill) {
        const int y0 = lv_obj_get_y(g->cv), x0 = lv_obj_get_x(g->cv), ty0 = (int)lrintf(Y), h = c->h - ty0 - (int)(2 * s);
        lv_obj_set_pos(g->tfill, x0 + (int)(2 * s), y0 + ty0);
        lv_obj_set_size(g->tfill, c->w - (int)(4 * s), h > 1 ? h : 1);
        lv_obj_set_style_bg_opa(g->tfill, (lv_opa_t)(18 + 30 * en), 0);
    }
    // crosshair: bright at the puck, fading toward the edges (the throttle line a touch stronger)
    {
        const float fall = W * 0.22f, ah = k == 0 ? 0.62f : 0.5f;
        for (int xx = (int)(3 * s); xx < (int)(W - 3 * s); xx++) {
            const float a = 0.12f + ah * expf(-fabsf(xx + 0.5f - X) / fall);
            const int yi = (int)floorf(Y - 0.5f);
            const float f = Y - 0.5f - yi;
            px(c, xx, yi, S->axis, a * (1 - f)), px(c, xx, yi + 1, S->axis, a * f);
        }
        for (int yy = (int)(3 * s); yy < (int)(W - 3 * s); yy++) {
            const float a = 0.12f + 0.5f * expf(-fabsf(yy + 0.5f - Y) / fall);
            const int xi = (int)floorf(X - 0.5f);
            const float f = X - 0.5f - xi;
            px(c, xi, yy, S->axis, a * (1 - f)), px(c, xi + 1, yy, S->axis, a * f);
        }
        // rulers: little marks riding the edges at the stick's x and y
        const float e = 2.6f * s, rr = 1.7f * s;
        disc(c, X, e, rr, S->axis, 0.95f), disc(c, X, W - e, rr, S->axis, 0.95f);
        disc(c, e, Y, rr, S->axis, 0.95f), disc(c, W - e, Y, rr, S->axis, 0.95f);
    }
    // home pulse: a ring blooms out of the centre when the stick settles back
    {
        const float q = age(home_t[k], 340);
        if (q >= 0)
            ring(c, W / 2, W / 2, (3 + 14 * q) * s, 1.4f * s, S->dot, 0.6f * (1 - q) * (1 - q));
    }
    // trail: a comet, thin and dim at the tail, warming to the glow colour and thickening toward the puck
    float px0 = 0, py0 = 0;
    for (int i = 0; i < TRAIL; i++) {
        float x = W / 2 + tx[k][i] * half, y = W / 2 - ty[k][i] * half;
        if (S->round) {
            const float dx = x - W / 2, dy = y - W / 2, d = hypotf(dx, dy);
            if (d > half)
                x = W / 2 + dx * half / d, y = W / 2 + dy * half / d;
        }
        if (i) {
            const float t = (float)i / TRAIL;
            const lv_color_t col = t > 0.6f ? lv_color_mix(S->glow, S->trail, (uint8_t)(255 * (t - 0.6f) / 0.4f)) : S->trail;
            seg(c, px0, py0, x, y, (0.6f + 2.8f * t) * s, col, powf(t, 1.4f));
        }
        px0 = x, py0 = y;
    }
    // afterimages on a fast flick
    if (en > 0.25f)
        for (int i = TRAIL - 8; i > 0; i -= 8) {
            const float t = (float)i / TRAIL;
            disc(c, W / 2 + tx[k][i] * half, W / 2 - ty[k][i] * half, dr * (0.55f + 0.35f * t), S->dot, 0.22f * en * t);
        }
    // ripples where the stick snapped back
    for (int j = 0; j < NRIP; j++) {
        const float q = age(rip_t[k][j], 420);
        if (q >= 0)
            ring(c, W / 2 + rip_x[k][j] * half, W / 2 - rip_y[k][j] * half, dr * (1.2f + 3.8f * q), 1.3f * s, S->glow, 0.55f * (1 - q) * (1 - q));
    }
    // the stop: full deflection lights the edge where the stick meets the gate, brighter the moment it hits
    {
        const float ex = fabsf(gx[k]), ey = fabsf(gy[k]), L = W * 0.2f, e0 = 0.9f;
        if (ex > e0) {
            const int side = gx[k] > 0 ? 0 : 1;
            const float hit = age(gate_t[k][side], 260), a = (ex - e0) / (1 - e0) * (1 + (hit >= 0 ? 0.6f * (1 - hit) : 0));
            const float x = gx[k] > 0 ? W - 2.2f * s : 1.2f * s;
            for (int i = 0; i < 2; i++)
                vline(c, x + (gx[k] > 0 ? -i : i) * s, Y - L * (1 - 0.3f * i), Y + L * (1 - 0.3f * i), S->dot, fminf(1, a * (i ? 0.35f : 0.95f)));
            glow(c, gx[k] > 0 ? W : 0, Y, L * (0.9f + (hit >= 0 ? 0.5f * (1 - hit) : 0)), S->glow, 0.35f * fminf(a, 1.6f));
        }
        if (ey > e0 && (k == 1 || gy[k] > 0)) {
            const int side = gy[k] > 0 ? 2 : 3;
            const float hit = age(gate_t[k][side], 260), a = (ey - e0) / (1 - e0) * (1 + (hit >= 0 ? 0.6f * (1 - hit) : 0));
            const float y = gy[k] > 0 ? 1.2f * s : W - 2.2f * s;
            for (int i = 0; i < 2; i++)
                hline(c, y + (gy[k] > 0 ? i : -i) * s, X - L * (1 - 0.3f * i), X + L * (1 - 0.3f * i), S->dot, fminf(1, a * (i ? 0.35f : 0.95f)));
            glow(c, X, gy[k] > 0 ? 0 : W, L * (0.9f + (hit >= 0 ? 0.5f * (1 - hit) : 0)), S->glow, 0.35f * fminf(a, 1.6f));
        }
    }
    // the glow: carries the energy, and breathes slowly when the stick rests
    const float breath = 0.06f * sinf(g_last * (6.2831853f / 2400.0f)) * (1 - en);
    glow(c, X, Y, dr * (2.8f + 1.6f * en), S->glow, 0.40f + 0.42f * en + breath);
    // motion blur: the puck smears back along its path when it moves fast
    {
        const int j = TRAIL - 4;
        const float bx = W / 2 + tx[k][j] * half, by = W / 2 - ty[k][j] * half, L = hypotf(X - bx, Y - by);
        if (L > dr * 0.6f) {
            const float sc = fminf(1, dr * 3 / L);
            for (int i = 1; i <= 5; i++) {
                const float t = i / 6.0f;
                disc(c, X + (bx - X) * sc * t, Y + (by - Y) * sc * t, dr * (1 - 0.35f * t), S->dot, 0.32f * (1 - t));
            }
        }
    }
    // the puck: a spinning dashed ring (faster with energy), the body, a dark inner ring, a highlight
    g->spin += dts * (0.8f + 9 * en);
    if (g->spin > 6.2831853f)
        g->spin -= 6.2831853f;
    dashring(c, X, Y, dr * 1.75f, 1.2f * s, g->spin, 6, S->dot, 0.35f + 0.5f * en);
    disc(c, X, Y, dr, S->dot, 1);
    ring(c, X, Y, dr * 0.62f, 0.9f * s, S->bg, 0.35f);
    disc(c, X - dr * 0.3f, Y - dr * 0.3f, dr * 0.32f, lv_color_hex(0xFFFFFF), 0.7f);
    lv_obj_invalidate(g->cv);
}
