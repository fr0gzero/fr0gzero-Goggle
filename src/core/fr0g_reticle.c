// 6.8: the centre reticle - see fr0g_reticle.h.
//
// Why per-pixel: the screen is built without LV_COLOR_SCREEN_TRANSP, so when LVGL anti-aliases a shape over the
// transparent video area it mixes the edge with transparent black and writes it back opaque - a dark, jaggy rim
// around anything small. Here the sight is drawn in our own DRAW_MAIN handler that composites straight alpha
// ("over") into the draw buffer, so an edge pixel at 40% coverage is the sight's colour at 40% alpha and the video
// shows through it properly.
//
// The states, in priority order (each one eases into the next, 120-300 ms):
//   hidden        no telemetry yet
//   crash mode    an amber X, breathing
//   SAFE          a thin hollow ring, green, breathing slowly
//   armed         a 4 px white dot (it pops in with a little overshoot and a lock-on ping)
//   angle mode    + four short level ticks round the dot
//   link weak     + a broken ring sweeping round, like it's searching
//   high G        + a ring that opens out with the G, under 12 px
//   battery low   the dot turns amber and pulses softly
//   LAND NOW      the dot flashes red / white
//   LAND NOW sag  full size (12 px), red, beating in brightness, while the cell is under 3.4 V
// and one-shot pings: arm (white), disarm (grey), mode on (green), mode off (white), trick / PB (gold, double).
#include "fr0g_reticle.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "fr0g_hud_int.h"

#define RMAX 6.0f   // 12 px across at 720p, the most it ever covers (including the soft edge)

typedef struct {
    float r, g, b;
} rgb_t;

typedef struct {
    float s;     // layout scale (1.0 at 720p, 1.5 at 1080p)
    int box;     // object size in px
    // eased parameters, in 720p px
    float dot_r, dot_v;   // dot radius and its spring velocity
    float dot_a;
    rgb_t dot_c;
    float ring_r, ring_w, ring_a;
    rgb_t ring_c;
    float tick_a, seg_a, seg_rot, x_a, flare_a, flare_r;
    // ping (expanding ring), one-shot
    uint32_t ping_t0, ping2_t0;
    rgb_t ping_c;
    bool ping_on, ping2_on;
    float ping_now_r, ping_now_a, ping2_now_r, ping2_now_a;
    // bookkeeping
    uint32_t last_ms;
    int prev_armed, prev_pop;
    bool sag;
    uint32_t sig;   // what was drawn last, to skip redraws when nothing moved
} ret_t;

static const rgb_t C_WHITE = {1, 1, 1}, C_SAFE = {0.40f, 0.95f, 0.58f}, C_AMBER = {1, 0.72f, 0.16f},
                   C_RED = {1, 0.10f, 0.18f}, C_GREEN = {0.30f, 1, 0.55f}, C_GOLD = {1, 0.84f, 0.30f},
                   C_GREY = {0.70f, 0.72f, 0.76f}, C_CYAN = {0.72f, 0.94f, 1};

static float clampf_(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease_to(float v, float t, float k) { return v + (t - v) * k; }
static rgb_t mixc(rgb_t a, rgb_t b, float t) { return (rgb_t){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
static float cov(float d) { return clampf_(0.5f - d, 0, 1); }   // signed distance (px) -> coverage, 1 px soft edge

// distance from p to segment a-b
static float seg_d(float px, float py, float ax, float ay, float bx, float by) {
    const float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
    const float t = clampf_((wx * vx + wy * vy) / (vx * vx + vy * vy + 1e-6f), 0, 1);
    const float dx = wx - vx * t, dy = wy - vy * t;
    return sqrtf(dx * dx + dy * dy);
}

// straight-alpha "over": layer (c, a) over the accumulated (o, oa)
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
    const float cx = (a.x1 + a.x2 + 1) * 0.5f, cy = (a.y1 + a.y2 + 1) * 0.5f;   // centre, in px
    const float rmax = RMAX * s;
    for (int y = clip.y1; y <= clip.y2; y++)
        for (int x = clip.x1; x <= clip.x2; x++) {
            const float px = x + 0.5f - cx, py = y + 0.5f - cy;
            const float len = sqrtf(px * px + py * py);
            if (len > rmax + 0.5f)
                continue;
            rgb_t o = {0, 0, 0};
            float oa = 0;
            // pings, underneath everything
            if (R->ping_now_a > 0.004f)
                over(&o, &oa, R->ping_c, R->ping_now_a * cov(fabsf(len - R->ping_now_r * s) - 0.5f * s));
            if (R->ping2_now_a > 0.004f)
                over(&o, &oa, R->ping_c, R->ping2_now_a * cov(fabsf(len - R->ping2_now_r * s) - 0.5f * s));
            // G flare ring
            if (R->flare_a > 0.004f)
                over(&o, &oa, C_WHITE, R->flare_a * cov(fabsf(len - R->flare_r * s) - 0.45f * s));
            // main ring (SAFE)
            if (R->ring_a > 0.004f)
                over(&o, &oa, R->ring_c, R->ring_a * cov(fabsf(len - R->ring_r * s) - 0.5f * R->ring_w * s));
            // searching segments: four 50-degree arcs on r 4.6, sweeping
            if (R->seg_a > 0.004f) {
                const float dr = fabsf(len - 4.6f * s) - 0.5f * s;
                float ang = atan2f(py, px) * 57.29578f - R->seg_rot;
                ang = fmodf(ang, 90.0f);
                if (ang < 0)
                    ang += 90.0f;
                const float da = (fabsf(ang - 45.0f) - 25.0f) * 0.0174533f * len;   // arc edge, in px
                over(&o, &oa, C_WHITE, R->seg_a * cov(dr) * cov(da));
            }
            // level ticks: N/E/S/W, r 4 to 5.6, 1 px wide
            if (R->tick_a > 0.004f) {
                const float r0 = 4.0f * s, r1 = 5.6f * s, hw = 0.5f * s;
                float d = seg_d(px, py, 0, -r0, 0, -r1);
                d = fminf(d, seg_d(px, py, 0, r0, 0, r1));
                d = fminf(d, seg_d(px, py, -r0, 0, -r1, 0));
                d = fminf(d, seg_d(px, py, r0, 0, r1, 0));
                over(&o, &oa, C_CYAN, R->tick_a * cov(d - hw));
            }
            // crash X: two strokes, 9 px corner to corner
            if (R->x_a > 0.004f) {
                const float k = 3.2f * s;
                const float d = fminf(seg_d(px, py, -k, -k, k, k), seg_d(px, py, -k, k, k, -k));
                over(&o, &oa, C_AMBER, R->x_a * cov(d - 0.65f * s));
            }
            // the dot
            if (R->dot_a > 0.004f && R->dot_r > 0.05f)
                over(&o, &oa, R->dot_c, R->dot_a * cov(len - R->dot_r * s));
            if (oa <= 0.002f)
                continue;
            // composite onto what's already in the buffer (usually transparent video), straight alpha
            lv_color_t *d = &buf[(y - dc->buf_area->y1) * bw + (x - dc->buf_area->x1)];
            const float da = d->ch.alpha / 255.0f;
            rgb_t dcol = {d->ch.red / 255.0f, d->ch.green / 255.0f, d->ch.blue / 255.0f};
            float fa = da;
            over(&dcol, &fa, o, oa);
            d->ch.red = (uint8_t)lrintf(clampf_(dcol.r, 0, 1) * 255);
            d->ch.green = (uint8_t)lrintf(clampf_(dcol.g, 0, 1) * 255);
            d->ch.blue = (uint8_t)lrintf(clampf_(dcol.b, 0, 1) * 255);
            d->ch.alpha = (uint8_t)lrintf(clampf_(fa, 0, 1) * 255);
        }
}

static void free_cb(lv_event_t *e) {
    free(lv_obj_get_user_data(lv_event_get_target(e)));
}

lv_obj_t *ret_create(lv_obj_t *parent, int cx, int cy, float s) {
    ret_t *R = calloc(1, sizeof(*R));
    R->s = s;
    R->box = (int)ceilf(2 * RMAX * s) + 2;
    R->dot_c = R->ring_c = R->ping_c = C_WHITE;
    R->prev_armed = -1, R->prev_pop = -1;
    R->ring_r = 3.5f, R->ring_w = 1.1f;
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

static void ping(ret_t *R, uint32_t ms, rgb_t c, bool twice) {
    R->ping_t0 = ms, R->ping_on = true, R->ping_c = c;
    R->ping2_on = twice;
    R->ping2_t0 = ms + 140;
}

// expanding ring, 300 ms: r 2.5 -> 6 with an expo-out, fading as it goes
static void ping_eval(bool *on, uint32_t t0, uint32_t ms, float *r, float *a, float peak) {
    *r = 0, *a = 0;
    if (!*on || (int32_t)(ms - t0) < 0)
        return;
    const float e = (ms - t0) / 300.0f;
    if (e >= 1) {
        *on = false;
        return;
    }
    const float k = 1 - powf(2, -8 * e);   // expo-out
    *r = 2.5f + (RMAX - 0.7f - 2.5f) * k;
    *a = peak * (1 - e) * (1 - e);
}

void ret_tick(lv_obj_t *o, uint32_t ms, const ret_in_t *in) {
    ret_t *R = lv_obj_get_user_data(o);
    if (!R)
        return;
    const float dt = R->last_ms && ms - R->last_ms < 300 ? (ms - R->last_ms) / 1000.0f : 0.033f;
    R->last_ms = ms;
    const float k = 1 - expf(-dt * 16.0f);    // ~150 ms ease
    const float kf = 1 - expf(-dt * 28.0f);   // ~90 ms, for colour flashes
    const float t = ms / 1000.0f;

    // one-shot events
    const int armed = in->armed;
    if (R->prev_armed >= 0 && armed != R->prev_armed && in->show) {
        ping(R, ms, armed ? C_WHITE : C_GREY, false);
        if (armed)
            R->dot_r = 0, R->dot_v = 0;   // the dot pops in from nothing (spring below gives it a small overshoot)
    }
    R->prev_armed = armed;
    if (R->prev_pop >= 0 && in->pop_seq != R->prev_pop && in->show && armed) {
        if (in->pop_kind == F3_POP_ON)
            ping(R, ms, C_GREEN, false);
        else if (in->pop_kind == F3_POP_OFF)
            ping(R, ms, C_WHITE, false);
        else
            ping(R, ms, C_GOLD, true);
    }
    R->prev_pop = in->pop_seq;

    // targets
    float dot_r = 0, dot_a = 0, ring_a = 0, tick_a = 0, seg_a = 0, x_a = 0, flare_a = 0, flare_r = 3;
    rgb_t dot_c = C_WHITE;
    if (!in->show) {
        // all off
    } else if (in->crash) {
        x_a = 0.70f + 0.30f * sinf(t * 6.2832f * 1.2f);
    } else if (!armed) {
        ring_a = 0.62f + 0.20f * sinf(t * 6.2832f / 3.0f);   // slow breath, 3 s
    } else {
        dot_r = 2.0f, dot_a = 0.95f;
        if (in->angle)
            tick_a = 0.72f;
        if (in->link_weak)
            seg_a = 0.75f;
        if (in->g10 >= 15 && !in->link_weak) {   // opens out with the G: 1.5 G just shows, 4 G and up is full
            const float g = clampf_((in->g10 - 15) / 25.0f, 0, 1);
            flare_r = 3.2f + 2.2f * g, flare_a = 0.25f + 0.40f * g;
        }
        if (in->bat >= 2) {
            // LAND NOW: red / white, 2 Hz, eased edges rather than a hard switch
            const float ph = fmodf(t * 2.0f, 1.0f);
            const float red = clampf_((0.5f - fabsf(ph - 0.25f)) * 4.0f, 0, 1);   // red for the first half beat
            if (in->cell > 0 && in->cell < 3.37f)
                R->sag = true;
            else if (in->cell <= 0 || in->cell >= 3.40f)
                R->sag = false;
            if (R->sag) {   // full size while the cell is under 3.4 V: stays red and beats in brightness (a big white disc is too much)
                dot_c = C_RED;
                dot_a = 0.55f + 0.45f * red;
            } else
                dot_c = mixc(C_WHITE, C_RED, red);
            dot_r = R->sag ? RMAX - 0.5f : 2.0f;
            flare_a = 0, tick_a *= 0.5f;
        } else {
            R->sag = false;
            if (in->bat == 1) {
                dot_c = C_AMBER;
                dot_a = 0.78f + 0.20f * sinf(t * 6.2832f * 1.0f);
            }
        }
    }

    // ease toward the targets; the dot's size is a light spring so it lands with a small overshoot
    {
        const float stiff = 420.0f, damp = 26.0f;
        R->dot_v += (stiff * (dot_r - R->dot_r) - damp * R->dot_v) * dt;
        R->dot_r += R->dot_v * dt;
        R->dot_r = clampf_(R->dot_r, 0, RMAX - 0.5f);
    }
    R->dot_a = ease_to(R->dot_a, dot_a, k);
    R->dot_c = mixc(R->dot_c, dot_c, in->bat >= 2 ? kf : k);
    R->ring_a = ease_to(R->ring_a, ring_a, k);
    R->ring_c = C_SAFE;
    R->tick_a = ease_to(R->tick_a, tick_a, k);
    R->seg_a = ease_to(R->seg_a, seg_a, k);
    R->seg_rot = fmodf(R->seg_rot + dt * 180.0f, 360.0f);
    R->x_a = ease_to(R->x_a, x_a, k);
    R->flare_a = ease_to(R->flare_a, flare_a, k);
    R->flare_r = ease_to(R->flare_r, flare_r, k);
    ping_eval(&R->ping_on, R->ping_t0, ms, &R->ping_now_r, &R->ping_now_a, 0.85f);
    ping_eval(&R->ping2_on, R->ping2_t0, ms, &R->ping2_now_r, &R->ping2_now_a, 0.6f);

    // redraw only if something visible moved
    uint32_t sig = 2166136261u;
#define H(v) sig = (sig ^ (uint32_t)lrintf((v) * 64.0f)) * 16777619u
    H(R->dot_r), H(R->dot_a), H(R->dot_c.r), H(R->dot_c.g), H(R->dot_c.b), H(R->ring_a), H(R->tick_a), H(R->seg_a);
    H(R->seg_a > 0.004f ? R->seg_rot : 0), H(R->x_a), H(R->flare_a), H(R->flare_r), H(R->ping_now_r), H(R->ping_now_a);
    H(R->ping2_now_r), H(R->ping2_now_a);
#undef H
    if (sig != R->sig) {
        R->sig = sig;
        lv_obj_invalidate(o);
    }
}
