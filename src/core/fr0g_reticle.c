// 6.9d: the centre dot - see fr0g_reticle.h.
//
// Size: a 2.4 px core (3.6 at 1080) inside a soft dark halo. 6.9e: as the cell gets low it grows - noticeably
// from 3.40 V, more by 3.35 V, big (5.6 px core) under 3.30 V. On top of that, pulses: a sag kicks it out (fast attack,
// ~60 ms) by how deep the sag is, then it falls straight back (gone inside ~450 ms) - it never sits big.
// Colour, straight from the live cell (followed within ~60 ms, colour eased ~80 ms):
//   4.20-3.85 V white, 3.85-3.65 V white -> yellow, 3.65-3.45 V yellow -> orange, 3.45-3.30 V orange -> red,
//   under 3.30 V: warning - deep dark red, and a slow heartbeat pulse (one swell every 0.9 s, ~0.4 s long).
// Opacity never flashes. Disarmed: dimmer and a touch smaller. Arm: pops in.
// Why per pixel: the screen isn't built with LV_COLOR_SCREEN_TRANSP, so LVGL's own anti-aliasing over the
// transparent video blends edges with black and writes them opaque - a dark, jaggy rim. Here everything is
// composited with straight alpha into the draw buffer.
#include "fr0g_reticle.h"

#include <math.h>
#include <stdlib.h>

#define DOT_R 1.2f    // core radius at 720p, px
#define BIG_R 3.6f    // the most it ever gets (warning size plus a pulse)
#define KICK_R 0.8f   // how much a pulse adds
#define HALO_W 1.0f   // halo width past the core, px
#define HALO_A 0.55f

typedef struct {
    float r, g, b;
} rgb_t;

typedef struct {
    float s;
    rgb_t c;            // eased colour
    float a;            // eased opacity
    float rad, kick;    // radius; pulse envelope 0..1
    float morph;        // 6.9g: shape, 0 circle .. 3 triangle (eased)
    float live, rest;   // cell: fast follower, resting peak-follower
    float last_sag;
    bool have_v;
    uint32_t last_ms, beat_ms;
    int prev_armed;
    uint32_t sig;
} ret_t;

static float clampf_(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static rgb_t mixc(rgb_t a, rgb_t b, float t) { return (rgb_t){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

static const rgb_t C_WHITE = {0.96f, 0.97f, 1.0f}, C_YEL = {1.0f, 0.86f, 0.15f}, C_ORG = {1.0f, 0.50f, 0.10f},
                   C_RED = {1.0f, 0.12f, 0.16f}, C_DEEP = {0.62f, 0.0f, 0.04f};

static rgb_t volt_col(float v) {
    if (v >= 3.85f)
        return C_WHITE;
    if (v >= 3.65f)
        return mixc(C_YEL, C_WHITE, (v - 3.65f) / 0.20f);
    if (v >= 3.45f)
        return mixc(C_ORG, C_YEL, (v - 3.45f) / 0.20f);
    if (v >= 3.30f)
        return mixc(C_RED, C_ORG, (v - 3.30f) / 0.15f);
    return C_DEEP;
}

// 6.9g: shapes, as signed distances (px, negative inside) at "radius" r. The dot morphs through them as the cell
// drops: circle (healthy) -> diamond (yellow) -> four-point star (orange) -> warning triangle (red / deep red),
// and back the same way as it recovers. Blending two neighbouring distances gives a smooth in-between shape.
static float sd_circle(float x, float y, float r) { return sqrtf(x * x + y * y) - r; }
static float sd_diamond(float x, float y, float r) { return (fabsf(x) + fabsf(y) - r * 1.30f) * 0.70710678f; }
static float star_f(float x, float y, float r) {   // a p-norm "astroid": concave sides, sharp points
    const float q = 0.62f;
    return powf(powf(fabsf(x) + 1e-4f, q) + powf(fabsf(y) + 1e-4f, q), 1.0f / q) - r * 1.55f;
}
static float sd_star(float x, float y, float r) {   // the p-norm scaled by its gradient, so its edge is ~1 px soft
    const float h = 0.25f, f = star_f(x, y, r);
    const float gx = (star_f(x + h, y, r) - star_f(x - h, y, r)) / (2 * h), gy = (star_f(x, y + h, r) - star_f(x, y - h, r)) / (2 * h);
    return f / fmaxf(sqrtf(gx * gx + gy * gy), 0.3f);
}
static float sd_tri(float x, float y, float r) {   // equilateral, point up (screen y down)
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
static float sd_shape(float x, float y, float r, float m) {   // m: 0 circle, 1 diamond, 2 star, 3 triangle
    if (m <= 0.001f)
        return sd_circle(x, y, r);
    const int i = m >= 3 ? 2 : (int)m;
    const float t = m - i;
    float a, b;
    switch (i) {
    case 0: a = sd_circle(x, y, r), b = sd_diamond(x, y, r); break;
    case 1: a = sd_diamond(x, y, r), b = sd_star(x, y, r); break;
    default: a = sd_star(x, y, r), b = sd_tri(x, y, r); break;
    }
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
        return;   // 6.9f: never touch a pixel outside the buffer LVGL handed us
    const int bw = lv_area_get_width(dc->buf_area);
    lv_color_t *buf = dc->buf;
    const float cx = (a.x1 + a.x2 + 1) * 0.5f, cy = (a.y1 + a.y2 + 1) * 0.5f;
    const float rc = R->rad * R->s, rh = rc + HALO_W * R->s;
    for (int y = clip.y1; y <= clip.y2; y++)
        for (int x = clip.x1; x <= clip.x2; x++) {
            const float px = x + 0.5f - cx, py = y + 0.5f - cy;
            if (px * px + py * py > (rh + 2.5f * R->s) * (rh + 2.5f * R->s))
                continue;
            const float sd = sd_shape(px, py, rc, R->morph);
            float orr = 0, og = 0, ob = 0, oa = 0;
            over(&orr, &og, &ob, &oa, 0, 0, 0, R->a * HALO_A * clampf_(HALO_W * R->s + 0.5f - sd, 0, 1));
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
    R->s = s, R->c = C_WHITE, R->rad = DOT_R, R->prev_armed = -1;
    const int box = (int)ceilf(2 * (BIG_R * 1.6f + HALO_W + 1.2f) * s) + 2;   // room for the star's points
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
    const float kv = 1 - expf(-dt * 40.0f);   // ~25 ms: the live cell
    const float kc = 1 - expf(-dt * 22.0f);   // ~45 ms: colour
    const float ka = 1 - expf(-dt * 14.0f);   // opacity

    // cell: live, and resting (follows up at once, slips down slowly) - sag is the gap
    const float v = in->cell;
    if (v > 2.5f && v < 4.6f) {
        if (!R->have_v)
            R->live = R->rest = v, R->have_v = true;
        R->live += (v - R->live) * kv;
        R->rest = R->live > R->rest ? R->rest + (R->live - R->rest) * kv : fmaxf(R->live, R->rest - 0.03f * dt);
    } else
        R->have_v = false;
    const float sag = R->have_v && in->armed ? fmaxf(0, R->rest - R->live) : 0;
    const bool warn = R->have_v && in->armed && R->live < 3.30f;

    // pulses: a sag that deepens kicks the envelope up to its depth (0.05 V barely, 0.30 V full); it then falls
    // straight away, so big lasts well under half a second. In warning, a heartbeat kick every 0.9 s as well.
    const float deeper = sag - R->last_sag;
    R->last_sag = sag;
    if (deeper > 0.004f && sag > 0.05f)
        R->kick = fmaxf(R->kick, clampf_((sag - 0.05f) / 0.25f, 0.25f, 1));
    if (warn && ms - R->beat_ms >= 900)
        R->beat_ms = ms, R->kick = fmaxf(R->kick, 0.8f);
    R->kick *= expf(-dt * 7.0f);   // ~450 ms to all but nothing

    if (R->prev_armed >= 0 && in->armed && !R->prev_armed && in->show)
        R->rad = 0;   // arm: pops in
    R->prev_armed = in->armed;

    // 6.9e: the resting size grows as the cell gets low - noticeably at 3.40 V, more at 3.35 V, big under 3.30 V
    float base = DOT_R;
    if (R->have_v && in->armed) {
        const float lv = R->live;
        // 6.9g: a touch bigger through the diamond / star range (3.85 -> 3.45 V) so the shape reads
        base = lv >= 3.85f ? DOT_R
             : lv >= 3.45f ? DOT_R + 0.3f * (3.85f - lv) / 0.40f
             : lv >= 3.40f ? 1.5f + (1.9f - 1.5f) * (3.45f - lv) / 0.05f
             : lv >= 3.35f ? 1.9f + 0.5f * (3.40f - lv) / 0.05f
             : lv >= 3.30f ? 2.4f + 0.4f * (3.35f - lv) / 0.05f
                           : 2.8f;
    } else if (!in->armed)
        base = DOT_R * 0.85f;
    const float tr = fminf(base + KICK_R * R->kick, BIG_R);
    R->rad += (tr - R->rad) * (tr > R->rad ? 1 - expf(-dt * 45.0f) : 1 - expf(-dt * 18.0f));   // fast out, quick back
    R->c = mixc(R->c, R->have_v ? volt_col(R->live) : C_WHITE, kc);
    {   // 6.9g: the shape follows the voltage slowly (~350 ms), so it visibly morphs rather than snapping
        const float lv = R->live;
        const float tm = !R->have_v || !in->armed ? 0
                       : lv >= 3.85f ? 0
                       : lv >= 3.65f ? (3.85f - lv) / 0.20f
                       : lv >= 3.45f ? 1 + (3.65f - lv) / 0.20f
                       : lv >= 3.30f ? 2 + (3.45f - lv) / 0.15f
                                     : 3;
        R->morph += (tm - R->morph) * (1 - expf(-dt * 3.0f));
    }
    R->a += ((!in->show ? 0 : in->armed ? 0.95f : 0.55f) - R->a) * ka;

    const uint32_t sig = ((uint32_t)lrintf(R->c.r * 63) | (uint32_t)lrintf(R->c.g * 63) << 6 | (uint32_t)lrintf(R->c.b * 63) << 12 |
                          (uint32_t)lrintf(R->a * 63) << 18) ^ (uint32_t)lrintf(R->rad * 40) << 24 ^ (uint32_t)lrintf(R->morph * 50) << 8;
    if (sig != R->sig) {
        R->sig = sig;
        lv_obj_invalidate(o);
    }
}
