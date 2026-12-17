// 6.9b: the centre dot - see fr0g_reticle.h.
//
// Core: 3 px across at 720p (4.5 at 1080) in the CELL colour. Halo: a soft dark ring hugging it (about 1 px, 55%)
// so it shows on sky, snow and grass alike. Motion, all eased, nothing blinking:
//   - arm: pops in from nothing with a small spring overshoot; disarm: eases to 55% and a touch smaller
//   - sag: the live cell drops under throttle against its resting level - the dot swells with it, up to 5 px at
//     0.30 V of sag, and settles back as the cell recovers (~150 ms)
//   - colour step (white -> yellow -> orange -> red): one soft pulse, 1 px out and back in 250 ms
// Why per pixel: the screen isn't built with LV_COLOR_SCREEN_TRANSP, so LVGL's own anti-aliasing over the
// transparent video blends the edge with black and writes it opaque - a dark, jaggy rim. Here everything is
// composited with straight alpha into the draw buffer.
#include "fr0g_reticle.h"

#include <math.h>
#include <stdlib.h>

#define DOT_R 1.5f    // core radius at 720p, px
#define HALO_W 1.1f   // halo width past the core, px
#define HALO_A 0.55f
#define MAX_R 3.6f    // core never past this (so core + halo stays inside 10 px)

typedef struct {
    float s;
    float r, g, b, a;   // eased colour and opacity
    float rad, vel;     // core radius (spring)
    float live, rest;   // cell: fast follower, resting peak-follower
    bool have_v;
    uint32_t last_ms, pulse_t0;
    bool pulse_on;
    int prev_armed;
    uint32_t prev_col;
    uint32_t sig;
} ret_t;

static float clampf_(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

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
    if (!_lv_area_intersect(&clip, &a, dc->clip_area))
        return;
    const int bw = lv_area_get_width(dc->buf_area);
    lv_color_t *buf = dc->buf;
    const float cx = (a.x1 + a.x2 + 1) * 0.5f, cy = (a.y1 + a.y2 + 1) * 0.5f;
    const float rc = R->rad * R->s, rh = rc + HALO_W * R->s;
    for (int y = clip.y1; y <= clip.y2; y++)
        for (int x = clip.x1; x <= clip.x2; x++) {
            const float px = x + 0.5f - cx, py = y + 0.5f - cy, len = sqrtf(px * px + py * py);
            if (len > rh + 1.0f)
                continue;
            float orr = 0, og = 0, ob = 0, oa = 0;
            // halo: full inside, soft over its last px
            over(&orr, &og, &ob, &oa, 0, 0, 0, R->a * HALO_A * clampf_(rh + 0.5f - len, 0, 1));
            over(&orr, &og, &ob, &oa, R->r, R->g, R->b, R->a * clampf_(rc + 0.5f - len, 0, 1));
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
    R->s = s, R->r = R->g = R->b = 1, R->rad = DOT_R, R->prev_armed = -1;
    const int box = (int)ceilf(2 * (MAX_R + HALO_W + 1.2f) * s) + 2;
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
    const float k = 1 - expf(-dt * 14.0f), kq = 1 - expf(-dt * 30.0f);

    // cell: live (fast) and resting (follows up at once, slips down slowly), sag between them
    const float v = in->cell;
    if (v > 2.5f && v < 4.6f) {
        if (!R->have_v)
            R->live = R->rest = v, R->have_v = true;
        R->live += (v - R->live) * kq;
        R->rest = R->live > R->rest ? R->rest + (R->live - R->rest) * kq : fmaxf(R->live, R->rest - 0.03f * dt);
    } else
        R->have_v = false;
    const float sag = R->have_v && in->armed ? fmaxf(0, R->rest - R->live - 0.03f) : 0;   // under 0.03 V is noise

    // events
    if (R->prev_armed >= 0 && in->armed && !R->prev_armed && in->show)
        R->rad = 0, R->vel = 0;   // pop in
    R->prev_armed = in->armed;
    const uint32_t cc = in->col.full & 0xFFFFFF;
    if (R->prev_col && cc != R->prev_col && in->show)
        R->pulse_t0 = ms, R->pulse_on = true;
    R->prev_col = cc;
    float pulse = 0;
    if (R->pulse_on) {
        const float e = (ms - R->pulse_t0) / 250.0f;
        if (e >= 1)
            R->pulse_on = false;
        else
            pulse = sinf(e * 3.14159f);   // out and back
    }

    // targets
    float tr = in->armed ? DOT_R + clampf_(sag / 0.30f, 0, 1) * (2.5f - DOT_R) : DOT_R * 0.85f;
    tr = fminf(tr + pulse * 1.0f, MAX_R);
    const float ta = !in->show ? 0 : in->armed ? 0.95f : 0.55f;
    {   // spring: quick, a small overshoot
        const float stiff = 600.0f, damp = 34.0f;
        R->vel += (stiff * (tr - R->rad) - damp * R->vel) * dt;
        R->rad = clampf_(R->rad + R->vel * dt, 0, MAX_R);
    }
    R->a += (ta - R->a) * k;
    R->r += (in->col.ch.red / 255.0f - R->r) * k;
    R->g += (in->col.ch.green / 255.0f - R->g) * k;
    R->b += (in->col.ch.blue / 255.0f - R->b) * k;

    const uint32_t sig = ((uint32_t)lrintf(R->r * 63) | (uint32_t)lrintf(R->g * 63) << 6 | (uint32_t)lrintf(R->b * 63) << 12 |
                          (uint32_t)lrintf(R->a * 63) << 18) ^ (uint32_t)lrintf(R->rad * 40) << 24;
    if (sig != R->sig) {
        R->sig = sig;
        lv_obj_invalidate(o);
    }
}
