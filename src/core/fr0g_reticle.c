// 6.8b: the centre reticle - see fr0g_reticle.h.
//
// A small Overwatch-style sight: a dot inside a hairline ring. Nothing blinks; everything eases (60-300 ms) so it
// reads as one fluid object. The ring is the pack:
//   - it's an arc from 12 o'clock, clockwise, as long as the cell is full (4.20 V full ring, 3.30 V empty)
//   - when the pack sags under throttle, the arc snaps back to the live voltage and the piece it lost stays
//     behind as a faint red "chunk" (the sag), which melts away as the cell recovers - like a damage chunk on a
//     health bar. Voltage and sag at a glance, without looking away.
//   - its colour drifts white -> amber (low) -> red (LAND NOW), never flashing
//   - under 3.4 V live, the dot swells to fill the ring and the ring opens out (max 12 px) with how far under it
//     is, and both settle back as soon as the voltage comes back
// Small touches:
//   - arm: the ring draws itself round to the pack level and the dot pops in; disarm: it redraws as the SAFE ring
//   - SAFE: dim green ring showing the pack level
//   - mode on / off: a tiny four-tick hit-marker flicks out from the dot and fades (green on, white off)
//   - tricks and PBs: the same marker, gold, twice
//   - angle mode: two short level bars either side of the ring
//   - high G: the ring blooms outward with the G, like spread
//   - weak link: the ring breaks into slowly turning dashes
//   - crash mode: a small amber X, steady
//
// Drawn per pixel with straight alpha (the screen isn't built with LV_COLOR_SCREEN_TRANSP, so LVGL's own
// anti-aliasing over the video leaves a dark, jaggy rim); never wider than 12 px (18 at 1080).
#include "fr0g_reticle.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "fr0g_hud_int.h"

#define RMAX 6.0f   // 12 px across at 720p, the most it ever covers (including the soft edge)
#define TAU 6.2831853f

typedef struct {
    float r, g, b;
} rgb_t;

typedef struct {
    float s;
    int box;
    float live, rest, show_rest;   // smoothed live cell, resting (pre-sag) level, eased chunk end (as a fraction)
    bool have_v;
    float dot_r, dot_v, dot_a;
    rgb_t dot_c, ring_c;
    float ring_a, ring_r, arc, ring_w;
    float chunk_a;
    float lvl_a, dash, dash_rot, x_a;
    uint32_t hm_t0, hm2_t0;
    bool hm_on, hm2_on;
    rgb_t hm_c;
    float hm_k, hm_a, hm2_k, hm2_a;
    float sweep;
    uint32_t last_ms;
    int prev_armed, prev_pop;
    uint32_t sig;
} ret_t;

static const rgb_t C_WHITE = {1, 1, 1}, C_SAFE = {0.45f, 0.95f, 0.62f}, C_AMBER = {1, 0.74f, 0.20f},
                   C_RED = {1, 0.16f, 0.22f}, C_GREEN = {0.35f, 1, 0.58f}, C_GOLD = {1, 0.84f, 0.32f},
                   C_CYAN = {0.72f, 0.94f, 1};

static float clampf_(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease_to(float v, float t, float k) { return v + (t - v) * k; }
static rgb_t mixc(rgb_t a, rgb_t b, float t) { return (rgb_t){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
static float cov(float d) { return clampf_(0.5f - d, 0, 1); }

static float seg_d(float px, float py, float ax, float ay, float bx, float by) {
    const float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
    const float t = clampf_((wx * vx + wy * vy) / (vx * vx + vy * vy + 1e-6f), 0, 1);
    const float dx = wx - vx * t, dy = wy - vy * t;
    return sqrtf(dx * dx + dy * dy);
}

static void over(rgb_t *o, float *oa, rgb_t c, float a) {
    if (a <= 0)
        return;
    const float na = a + *oa * (1 - a);
    if (na <= 0)
        return;
    const float kb = *oa * (1 - a) / na, ka = a / na;
    o->r = c.r * ka + o->r * kb, o->g = c.g * ka + o->g * kb, o->b = c.b * ka + o->b * kb;
    *oa = na;
}

// coverage of the circle between angle fractions f0..f1 (0 = 12 o'clock, clockwise), soft ends
static float arc_mask(float px, float py, float len, float f0, float f1) {
    if (f1 <= f0)
        return 0;
    if (f1 - f0 >= 0.999f)
        return 1;
    float a = atan2f(px, -py) / TAU;
    if (a < 0)
        a += 1;
    const float e0 = (a - f0) * TAU * len, e1 = (f1 - a) * TAU * len;
    return clampf_(e0 + 0.5f, 0, 1) * clampf_(e1 + 0.5f, 0, 1);
}

static void draw_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    ret_t *R = lv_obj_get_user_data(obj);
    lv_draw_ctx_t *dc = lv_event_get_draw_ctx(e);
    if (!R || !dc || !dc->buf)
        return;
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    lv_area_t clip;
    if (!_lv_area_intersect(&clip, &a, dc->clip_area))
        return;
    const int bw = lv_area_get_width(dc->buf_area);
    lv_color_t *buf = dc->buf;
    const float s = R->s;
    const float cx = (a.x1 + a.x2 + 1) * 0.5f, cy = (a.y1 + a.y2 + 1) * 0.5f;
    const float rmax = RMAX * s;
    const float rr = R->ring_r * s, rw = 0.5f * R->ring_w * s;
    const float live_f = R->arc;
    const float chunk_f = fmaxf(live_f, R->show_rest * R->sweep);
    for (int y = clip.y1; y <= clip.y2; y++)
        for (int x = clip.x1; x <= clip.x2; x++) {
            const float px = x + 0.5f - cx, py = y + 0.5f - cy;
            const float len = sqrtf(px * px + py * py);
            if (len > rmax + 0.5f)
                continue;
            rgb_t o = {0, 0, 0};
            float oa = 0;
            if (R->ring_a > 0.004f) {   // faint full track, the bright pack arc, the sag chunk after it
                float ringc = cov(fabsf(len - rr) - rw);
                if (R->dash > 0.004f) {
                    float ang = atan2f(py, px) * 57.29578f - R->dash_rot;
                    ang = fmodf(ang, 45.0f);
                    if (ang < 0)
                        ang += 45.0f;
                    const float gap = clampf_((fabsf(ang - 22.5f) - 14.0f) * 0.0174533f * len + 0.5f, 0, 1);
                    ringc *= 1 - R->dash * gap;
                }
                if (ringc > 0) {
                    over(&o, &oa, R->ring_c, R->ring_a * 0.18f * ringc);
                    over(&o, &oa, R->ring_c, R->ring_a * ringc * arc_mask(px, py, len, 0, live_f));
                    if (R->chunk_a > 0.004f)
                        over(&o, &oa, C_RED, R->chunk_a * ringc * arc_mask(px, py, len, live_f, chunk_f));
                }
            }
            if (R->lvl_a > 0.004f) {   // angle: level bars at 3 and 9 o'clock
                const float r0 = rr + 1.4f * s, r1 = r0 + 1.4f * s;
                const float d = fminf(seg_d(px, py, r0, 0, r1, 0), seg_d(px, py, -r0, 0, -r1, 0));
                over(&o, &oa, C_CYAN, R->lvl_a * cov(d - 0.45f * s));
            }
            for (int m = 0; m < 2; m++) {   // hit-markers
                const float ha = m ? R->hm2_a : R->hm_a, hk = m ? R->hm2_k : R->hm_k;
                if (ha <= 0.004f)
                    continue;
                const float r0 = (2.2f + 1.6f * hk) * s, r1 = r0 + 1.6f * s, q = 0.70710678f;
                float d = 1e9f;
                for (int i = 0; i < 4; i++) {
                    const float sx = (i & 1) ? q : -q, sy = (i & 2) ? q : -q;
                    d = fminf(d, seg_d(px, py, sx * r0, sy * r0, sx * r1, sy * r1));
                }
                over(&o, &oa, R->hm_c, ha * cov(d - 0.45f * s));
            }
            if (R->x_a > 0.004f) {   // crash X
                const float k = 3.0f * s;
                const float d = fminf(seg_d(px, py, -k, -k, k, k), seg_d(px, py, -k, k, k, -k));
                over(&o, &oa, C_AMBER, R->x_a * cov(d - 0.6f * s));
            }
            if (R->dot_a > 0.004f && R->dot_r > 0.05f)
                over(&o, &oa, R->dot_c, R->dot_a * cov(len - R->dot_r * s));
            if (oa <= 0.002f)
                continue;
            lv_color_t *d = &buf[(y - dc->buf_area->y1) * bw + (x - dc->buf_area->x1)];
            rgb_t dcol = {d->ch.red / 255.0f, d->ch.green / 255.0f, d->ch.blue / 255.0f};
            float fa = d->ch.alpha / 255.0f;
            over(&dcol, &fa, o, oa);
            d->ch.red = (uint8_t)lrintf(clampf_(dcol.r, 0, 1) * 255);
            d->ch.green = (uint8_t)lrintf(clampf_(dcol.g, 0, 1) * 255);
            d->ch.blue = (uint8_t)lrintf(clampf_(dcol.b, 0, 1) * 255);
            d->ch.alpha = (uint8_t)lrintf(clampf_(fa, 0, 1) * 255);
        }
}

static void free_cb(lv_event_t *e) { free(lv_obj_get_user_data(lv_event_get_target(e))); }

lv_obj_t *ret_create(lv_obj_t *parent, int cx, int cy, float s) {
    ret_t *R = calloc(1, sizeof(*R));
    R->s = s;
    R->box = (int)ceilf(2 * RMAX * s) + 2;
    R->dot_c = R->ring_c = R->hm_c = C_WHITE;
    R->prev_armed = -1, R->prev_pop = -1;
    R->ring_r = 4.2f, R->ring_w = 0.9f, R->sweep = 1;
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(o, R->box, R->box);
    lv_obj_set_pos(o, cx - R->box / 2, cy - R->box / 2);
    lv_obj_set_user_data(o, R);
    lv_obj_add_event_cb(o, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(o, free_cb, LV_EVENT_DELETE, NULL);
    return o;
}

static void hitmark(ret_t *R, uint32_t ms, rgb_t c, bool twice) {
    R->hm_t0 = ms, R->hm_on = true, R->hm_c = c;
    R->hm2_on = twice, R->hm2_t0 = ms + 130;
}

static void hm_eval(bool *on, uint32_t t0, uint32_t ms, float *k, float *a) {   // 220 ms flick out and fade
    *k = 0, *a = 0;
    if (!*on || (int32_t)(ms - t0) < 0)
        return;
    const float e = (ms - t0) / 220.0f;
    if (e >= 1) {
        *on = false;
        return;
    }
    *k = 1 - powf(2, -9 * e);
    *a = 0.95f * (1 - e * e);
}

static float frac_of(float v) { return clampf_((v - 3.30f) / 0.90f, 0, 1); }

void ret_tick(lv_obj_t *o, uint32_t ms, const ret_in_t *in) {
    ret_t *R = lv_obj_get_user_data(o);
    if (!R)
        return;
    const float dt = R->last_ms && ms - R->last_ms < 300 ? (ms - R->last_ms) / 1000.0f : 0.033f;
    R->last_ms = ms;
    const float kq = 1 - expf(-dt * 30.0f);   // ~70 ms
    const float k = 1 - expf(-dt * 16.0f);    // ~140 ms
    const float ks = 1 - expf(-dt * 7.0f);    // ~300 ms

    // the pack: live (fast), resting (a peak-follower that only slips back slowly), the sag between them
    const float v = in->cell;
    if (v > 2.5f && v < 4.6f) {
        if (!R->have_v)
            R->live = R->rest = v, R->show_rest = frac_of(v), R->have_v = true;
        R->live = ease_to(R->live, v, kq);
        if (R->live > R->rest)
            R->rest = ease_to(R->rest, R->live, kq);
        else
            R->rest = fmaxf(R->live, R->rest - 0.03f * dt);   // drain is slow; a punch is quick
    } else
        R->have_v = false;
    const float sag = R->have_v ? fmaxf(0, R->rest - R->live) : 0;
    R->show_rest = ease_to(R->show_rest, R->have_v ? frac_of(sag > 0.02f ? R->rest : R->live) : 0, sag > 0.02f ? kq : ks);

    const int armed = in->armed;
    if (R->prev_armed >= 0 && armed != R->prev_armed && in->show) {
        R->sweep = 0;
        if (armed)
            R->dot_r = 0, R->dot_v = 0;
    }
    R->prev_armed = armed;
    if (R->prev_pop >= 0 && in->pop_seq != R->prev_pop && in->show && armed) {
        if (in->pop_kind == F3_POP_ON)
            hitmark(R, ms, C_GREEN, false);
        else if (in->pop_kind == F3_POP_OFF)
            hitmark(R, ms, C_WHITE, false);
        else
            hitmark(R, ms, C_GOLD, true);
    }
    R->prev_pop = in->pop_seq;
    R->sweep = ease_to(R->sweep, 1, 1 - expf(-dt * 11.0f));

    float dot_r = 0, dot_a = 0, ring_a = 0, ring_r = 4.2f, lvl_a = 0, dash = 0, x_a = 0, chunk_a = 0;
    rgb_t dot_c = C_WHITE, ring_c = C_WHITE;
    const float live_f = R->have_v ? frac_of(R->live) : 1;
    if (!in->show) {
    } else if (in->crash) {
        x_a = 0.85f;
    } else if (!armed) {
        ring_a = 0.55f, ring_c = C_SAFE;
    } else {
        dot_r = 1.6f, dot_a = 0.92f;
        ring_a = 0.58f;
        if (in->angle)
            lvl_a = 0.65f;
        if (in->link_weak)
            dash = 1;
        if (in->g10 > 12)
            ring_r += 1.2f * clampf_((in->g10 - 12) / 28.0f, 0, 1);
        ring_r += clampf_(sag / 0.35f, 0, 1) * 0.5f;
        chunk_a = clampf_((sag - 0.04f) / 0.10f, 0, 1) * 0.75f;   // under 0.04 V is just noise
        if (in->bat >= 2) {
            ring_c = C_RED, dot_c = C_RED;
            if (R->have_v && R->live < 3.40f) {   // 3.40 -> 3.15 V: the dot swells to fill the ring, the ring opens to 12 px
                const float u = clampf_((3.40f - R->live) / 0.25f, 0, 1);
                dot_r = 1.6f + 1.8f * u, ring_r += 1.2f * u;
            }
        } else {
            if (in->bat == 1)
                ring_c = C_AMBER, dot_c = mixc(C_WHITE, C_AMBER, 0.65f);
            if (R->have_v && R->live < 3.40f)   // sagging under 3.4 before the pack is called critical: a hint
                dot_r = 1.6f + 1.2f * clampf_((3.40f - R->live) / 0.25f, 0, 1), dot_c = mixc(dot_c, C_RED, 0.6f);
        }
        ring_r = fminf(ring_r, RMAX - 0.6f);
    }

    {
        const float stiff = 520.0f, damp = 30.0f;
        R->dot_v += (stiff * (dot_r - R->dot_r) - damp * R->dot_v) * dt;
        R->dot_r = clampf_(R->dot_r + R->dot_v * dt, 0, RMAX - 0.5f);
    }
    R->dot_a = ease_to(R->dot_a, dot_a, k);
    R->dot_c = mixc(R->dot_c, dot_c, k);
    R->ring_a = ease_to(R->ring_a, ring_a, k);
    R->ring_c = mixc(R->ring_c, ring_c, k);
    R->ring_r = ease_to(R->ring_r, ring_r, kq);
    R->arc = ease_to(R->arc, live_f * R->sweep, kq);
    R->chunk_a = ease_to(R->chunk_a, chunk_a, chunk_a > R->chunk_a ? kq : ks);
    R->lvl_a = ease_to(R->lvl_a, lvl_a, k);
    R->dash = ease_to(R->dash, dash, k);
    R->dash_rot = fmodf(R->dash_rot + dt * 40.0f, 360.0f);
    R->x_a = ease_to(R->x_a, x_a, k);
    hm_eval(&R->hm_on, R->hm_t0, ms, &R->hm_k, &R->hm_a);
    hm_eval(&R->hm2_on, R->hm2_t0, ms, &R->hm2_k, &R->hm2_a);

    uint32_t sig = 2166136261u;
#define H(v) sig = (sig ^ (uint32_t)lrintf((v) * 128.0f)) * 16777619u
    H(R->dot_r), H(R->dot_a), H(R->dot_c.g), H(R->dot_c.b), H(R->ring_a), H(R->ring_c.g), H(R->ring_c.b), H(R->ring_r);
    H(R->arc), H(R->show_rest), H(R->chunk_a), H(R->lvl_a), H(R->dash), H(R->dash > 0.004f ? R->dash_rot : 0), H(R->x_a);
    H(R->hm_k), H(R->hm_a), H(R->hm2_k), H(R->hm2_a), H(R->sweep);
#undef H
    if (sig != R->sig) {
        R->sig = sig;
        lv_obj_invalidate(o);
    }
}
