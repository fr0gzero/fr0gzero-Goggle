// 6.9h: the centre dot - see fr0g_reticle.h.
//
// Steps (live cell, with 0.02 V of hysteresis on the way back up so a step doesn't chatter at its edge):
//   0  > 3.50 V   white dot       r 1.2
//   1  3.50-3.40  yellow diamond  r 2.0
//   2  3.40-3.30  orange triangle r 2.6
//   3  3.30-3.20  red triangle    r 3.6   (big and obvious)
//   4  < 3.20 V   red skull       r 6.5   with a slow red glow breathing round it
// Shapes are signed distances; moving between steps blends the two shapes over 320 ms (cubic ease-in-out) while
// the shape spins one full turn and the size springs in with a small overshoot (6.9i).
// The halo is a soft dark ring hugging the shape (on the skull: a dark rim plus the red glow), composited with
// straight alpha - LVGL's own anti-aliasing over the video (no LV_COLOR_SCREEN_TRANSP) leaves a dark jaggy rim.
#include "fr0g_reticle.h"

#include <math.h>
#include <stdlib.h>

#define HALO_W 1.0f
#define HALO_A 0.55f
#define SKULL_R 6.5f
#define GLOW_W 3.0f

typedef struct {
    float r, g, b;
} rgb_t;

typedef struct {
    float s;
    rgb_t c;
    float a, rad, morph, glow;
    float rad_v;                      // 6.9i: radius spring velocity
    float m_from, m_to, spin;         // 6.9i: the morph in flight, and the spin that rides it (radians)
    uint32_t m_t0;
    float live;
    bool have_v;
    int step;
    uint32_t down_t;   // 6.9j: when the cell first dipped under the next step
    float cs, sn;                     // cos / sin of the spin, for the draw
    uint32_t last_ms;
    uint32_t sig;
} ret_t;

static const rgb_t C_WHITE = {0.96f, 0.97f, 1.0f}, C_SKULL = {1.0f, 0.16f, 0.14f};
static const rgb_t STEP_C[5] = {{0.96f, 0.97f, 1.0f}, {1.0f, 0.86f, 0.12f}, {1.0f, 0.48f, 0.06f}, {1.0f, 0.10f, 0.12f}, {1.0f, 0.16f, 0.14f}};
static const float STEP_R[5] = {1.2f, 2.0f, 2.6f, 3.6f, SKULL_R};
static const float STEP_V[4] = {3.50f, 3.40f, 3.30f, 3.20f};   // a step starts under these

static float clampf_(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static rgb_t mixc(rgb_t a, rgb_t b, float t) { return (rgb_t){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

// ---- shapes (signed distance, px; negative inside; screen y points down) ----
static float sd_circle(float x, float y, float r) { return sqrtf(x * x + y * y) - r; }
static float sd_diamond(float x, float y, float r) { return (fabsf(x) + fabsf(y) - r * 1.30f) * 0.70710678f; }
static float sd_tri(float x, float y, float r) {   // equilateral, point up
    const float k = 1.7320508f;
    r *= 1.25f;
    float px = fabsf(x) - r, py = -y + r / k;
    if (px + k * py > 0) {
        const float nx = (px - k * py) * 0.5f, ny = (-k * px - py) * 0.5f;
        px = nx, py = ny;
    }
    px -= clampf_(px, -2 * r, 0);
    const float l = sqrtf(px * px + py * py);
    return py < 0 ? l : -l;
}
static float sd_rbox(float x, float y, float hx, float hy, float rr) {
    const float qx = fabsf(x) - hx + rr, qy = fabsf(y) - hy + rr;
    const float ox = fmaxf(qx, 0), oy = fmaxf(qy, 0);
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - rr;
}
static float sd_skull(float x, float y, float u) {   // u: size, about the skull's half-height
    const float cran = sd_circle(x, y + 0.18f * u, 0.78f * u);
    const float jaw = sd_rbox(x, y - 0.42f * u, 0.46f * u, 0.30f * u, 0.14f * u);
    float d = fminf(cran, jaw);
    const float eye = fminf(sd_circle(x + 0.33f * u, y + 0.12f * u, 0.23f * u), sd_circle(x - 0.33f * u, y + 0.12f * u, 0.23f * u));
    const float nose = sd_tri(x, -(y - 0.20f * u), 0.09f * u);   // a small upside-down triangle
    const float teeth = fminf(sd_rbox(x - 0.17f * u, y - 0.56f * u, 0.035f * u, 0.16f * u, 0),
                              sd_rbox(x + 0.17f * u, y - 0.56f * u, 0.035f * u, 0.16f * u, 0));
    d = fmaxf(d, -eye);
    d = fmaxf(d, -nose);
    d = fmaxf(d, -teeth);
    return d;
}
static float sd_step(int k, float x, float y, float r) {
    switch (k) {
    case 0: return sd_circle(x, y, r);
    case 1: return sd_diamond(x, y, r);
    case 2:
    case 3: return sd_tri(x, y, r);
    default: return sd_skull(x, y, r);
    }
}
static float sd_shape(float x, float y, float r, float m) {
    const int i = m >= 4 ? 3 : (int)m;
    const float t = m - i;
    if (t < 0.001f)
        return sd_step(i, x, y, r);
    const float a = sd_step(i, x, y, r), b = sd_step(i + 1, x, y, r);
    return a + (b - a) * t;
}

static void over(float *r, float *g, float *b, float *a, float cr, float cg, float cb, float ca) {
    if (ca <= 0)
        return;
    const float na = ca + *a * (1 - ca);
    const float ka = ca / na, kb = *a * (1 - ca) / na;
    *r = cr * ka + *r * kb, *g = cg * ka + *g * kb, *b = cb * ka + *b * kb, *a = na;
}

static void draw_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    ret_t *R = lv_obj_get_user_data(obj);
    lv_draw_ctx_t *dc = lv_event_get_draw_ctx(e);
    if (!R || !dc || !dc->buf || R->a <= 0.004f || R->rad <= 0.05f)
        return;
    lv_area_t a, clip;
    lv_obj_get_coords(obj, &a);
    if (!_lv_area_intersect(&clip, &a, dc->clip_area) || !_lv_area_intersect(&clip, &clip, dc->buf_area))
        return;   // never touch a pixel outside the buffer LVGL handed us
    const int bw = lv_area_get_width(dc->buf_area);
    lv_color_t *buf = dc->buf;
    const float s = R->s, cx = (a.x1 + a.x2 + 1) * 0.5f, cy = (a.y1 + a.y2 + 1) * 0.5f;
    const float rc = R->rad * s, reach = rc * 1.4f + (HALO_W + GLOW_W + 1) * s;
    const float glow = R->glow;
    for (int y = clip.y1; y <= clip.y2; y++)
        for (int x = clip.x1; x <= clip.x2; x++) {
            const float px = x + 0.5f - cx, py = y + 0.5f - cy;
            if (px * px + py * py > reach * reach)
                continue;
            const float rx = px * R->cs + py * R->sn, ry = -px * R->sn + py * R->cs;   // 6.9i: the spin
            const float sd = sd_shape(rx, ry, rc, R->morph);
            float orr = 0, og = 0, ob = 0, oa = 0;
            if (glow > 0.004f && sd > 0)   // the skull's glow, outside the shape
                over(&orr, &og, &ob, &oa, C_SKULL.r, C_SKULL.g * 0.6f, C_SKULL.b * 0.6f, glow * expf(-sd / (1.3f * s)));
            over(&orr, &og, &ob, &oa, 0, 0, 0, R->a * HALO_A * clampf_(HALO_W * s + 0.5f - sd, 0, 1));
            over(&orr, &og, &ob, &oa, R->c.r, R->c.g, R->c.b, R->a * clampf_(0.5f - sd, 0, 1));
            if (oa <= 0.002f)
                continue;
            lv_color_t *d = &buf[(y - dc->buf_area->y1) * bw + (x - dc->buf_area->x1)];
            float dr = d->ch.red / 255.0f, dg = d->ch.green / 255.0f, db = d->ch.blue / 255.0f, da = d->ch.alpha / 255.0f;
            over(&dr, &dg, &db, &da, orr, og, ob, oa);
            d->ch.red = (uint8_t)lrintf(clampf_(dr, 0, 1) * 255);
            d->ch.green = (uint8_t)lrintf(clampf_(dg, 0, 1) * 255);
            d->ch.blue = (uint8_t)lrintf(clampf_(db, 0, 1) * 255);
            d->ch.alpha = (uint8_t)lrintf(clampf_(da, 0, 1) * 255);
        }
}

static void free_cb(lv_event_t *e) { free(lv_obj_get_user_data(lv_event_get_target(e))); }

lv_obj_t *ret_create(lv_obj_t *parent, int cx, int cy, float s) {
    ret_t *R = calloc(1, sizeof(*R));
    R->s = s, R->c = C_WHITE, R->rad = STEP_R[0], R->cs = 1;
    const int box = (int)ceilf(2 * (SKULL_R * 1.1f + HALO_W + GLOW_W + 1.5f) * s) + 2;
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(o, box, box);
    lv_obj_set_pos(o, cx - box / 2, cy - box / 2);
    lv_obj_set_user_data(o, R);
    lv_obj_add_event_cb(o, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(o, free_cb, LV_EVENT_DELETE, NULL);
    return o;
}

void ret_tick(lv_obj_t *o, uint32_t ms, const ret_in_t *in) {
    ret_t *R = lv_obj_get_user_data(o);
    if (!R)
        return;
    const float dt = R->last_ms && ms - R->last_ms < 300 ? (ms - R->last_ms) / 1000.0f : 0.033f;
    R->last_ms = ms;
    const float kv = 1 - expf(-dt * 40.0f);   // live cell, ~25 ms
    const float km = 1 - expf(-dt * 20.0f);   // step changes, ~120 ms
    const float ka = 1 - expf(-dt * 14.0f);

    const float v = in->cell;
    if (v > 2.5f && v < 4.6f) {
        if (!R->have_v)
            R->live = v, R->have_v = true;
        R->live += (v - R->live) * kv;
    } else
        R->have_v = false;

    // the step: straight down as the cell falls through an edge, back up once it's 0.02 V clear of it
    int step = 0;
    if (R->have_v && in->armed) {
        int down = 0;
        while (down < 4 && R->live < STEP_V[down])
            down++;
        step = R->step;
        // 6.9j: only step down once the cell has stayed under the line for 300 ms - a punch's split-second sag
        // flashed the big red step before
        if (down > step) {
            if (!R->down_t)
                R->down_t = ms | 1;
            else if (ms - R->down_t >= 300)
                step = down, R->down_t = 0;
        } else
            R->down_t = 0;
        while (step > 0 && R->live >= STEP_V[step - 1] + 0.02f)
            step--;
    }
    // 6.9i: a step change is a timed move, not an exponential snap: 320 ms, ease-in-out, the shape spinning one
    // full turn as it morphs (so it always lands upright) while the size rides a spring with a little overshoot.
    // Every frame of it is drawn.
    if (step != R->step) {
        R->m_from = R->morph, R->m_to = (float)step, R->m_t0 = ms;
        R->step = step;
    }
    {
        const float u = clampf_((ms - R->m_t0) / 320.0f, 0, 1);
        const float e = u < 0.5f ? 4 * u * u * u : 1 - powf(-2 * u + 2, 3) / 2;   // cubic in-out
        R->morph = R->m_from + (R->m_to - R->m_from) * e;
        R->spin = u < 1 ? e * 6.2831853f * (R->m_to > R->m_from ? 1 : -1) : 0;   // clockwise going down, back going up
        R->cs = cosf(R->spin), R->sn = sinf(R->spin);
    }
    {
        const float tr = in->armed ? STEP_R[step] : STEP_R[0] * 0.85f, stiff = 260.0f, damp = 22.0f;   // ~10% overshoot
        R->rad_v += (stiff * (tr - R->rad) - damp * R->rad_v) * dt;
        R->rad = clampf_(R->rad + R->rad_v * dt, 0, SKULL_R * 1.1f);
    }
    R->c = mixc(R->c, in->armed ? STEP_C[step] : C_WHITE, km);
    R->a += ((!in->show ? 0 : in->armed ? 0.95f : 0.55f) - R->a) * ka;
    const float gl = step == 4 ? 0.45f + 0.25f * sinf(ms / 1000.0f * 6.2832f * 0.8f) : 0;   // slow breathing glow
    R->glow += (gl - R->glow) * km;

    const uint32_t sig = ((uint32_t)lrintf(R->c.r * 31) | (uint32_t)lrintf(R->c.g * 31) << 5 | (uint32_t)lrintf(R->c.b * 31) << 10) ^
                         (uint32_t)lrintf(R->a * 31) << 15 ^ (uint32_t)lrintf(R->rad * 60) << 20 ^ (uint32_t)lrintf(R->morph * 200) << 9 ^ (uint32_t)lrintf(R->spin * 300) << 3 ^
                         (uint32_t)lrintf(R->glow * 60) << 26;
    if (sig != R->sig) {
        R->sig = sig;
        lv_obj_invalidate(o);
    }
}
