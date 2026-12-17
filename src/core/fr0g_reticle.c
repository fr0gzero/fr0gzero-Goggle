// 6.8c: the centre dot - see fr0g_reticle.h.
//
// 3 px across at 720p (4.5 at 1080), the CELL readout's colour, eased over ~150 ms when it changes, never
// flashing. Why per pixel: the screen isn't built with LV_COLOR_SCREEN_TRANSP, so when LVGL anti-aliases a
// small shape over the transparent video it mixes the edge with transparent black and writes it opaque - a dark,
// jaggy rim. Here the dot composites straight alpha into the draw buffer, so its edge fades into the picture.
#include "fr0g_reticle.h"

#include <math.h>
#include <stdlib.h>

#define DOT_R 1.5f   // radius at 720p, px

typedef struct {
    float s;
    float r, g, b, a;   // eased colour and opacity
    uint32_t last_ms;
    uint32_t sig;
} ret_t;

static float clampf_(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static void draw_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    ret_t *R = lv_obj_get_user_data(obj);
    lv_draw_ctx_t *dc = lv_event_get_draw_ctx(e);
    if (!R || !dc || !dc->buf || R->a <= 0.004f)
        return;
    lv_area_t a, clip;
    lv_obj_get_coords(obj, &a);
    if (!_lv_area_intersect(&clip, &a, dc->clip_area))
        return;
    const int bw = lv_area_get_width(dc->buf_area);
    lv_color_t *buf = dc->buf;
    const float cx = (a.x1 + a.x2 + 1) * 0.5f, cy = (a.y1 + a.y2 + 1) * 0.5f, rad = DOT_R * R->s;
    for (int y = clip.y1; y <= clip.y2; y++)
        for (int x = clip.x1; x <= clip.x2; x++) {
            const float px = x + 0.5f - cx, py = y + 0.5f - cy;
            const float sa = R->a * clampf_(0.5f - (sqrtf(px * px + py * py) - rad), 0, 1);   // 1 px soft edge
            if (sa <= 0.002f)
                continue;
            lv_color_t *d = &buf[(y - dc->buf_area->y1) * bw + (x - dc->buf_area->x1)];
            const float da = d->ch.alpha / 255.0f, na = sa + da * (1 - sa);   // straight-alpha "over"
            const float ka = sa / na, kb = da * (1 - sa) / na;
            d->ch.red = (uint8_t)lrintf(clampf_(R->r * ka + d->ch.red / 255.0f * kb, 0, 1) * 255);
            d->ch.green = (uint8_t)lrintf(clampf_(R->g * ka + d->ch.green / 255.0f * kb, 0, 1) * 255);
            d->ch.blue = (uint8_t)lrintf(clampf_(R->b * ka + d->ch.blue / 255.0f * kb, 0, 1) * 255);
            d->ch.alpha = (uint8_t)lrintf(clampf_(na, 0, 1) * 255);
        }
}

static void free_cb(lv_event_t *e) { free(lv_obj_get_user_data(lv_event_get_target(e))); }

lv_obj_t *ret_create(lv_obj_t *parent, int cx, int cy, float s) {
    ret_t *R = calloc(1, sizeof(*R));
    R->s = s, R->r = R->g = R->b = 1;
    const int box = (int)ceilf(2 * DOT_R * s) + 4;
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
    const float k = 1 - expf(-dt * 14.0f);   // ~150 ms
    R->r += (in->col.ch.red / 255.0f - R->r) * k;
    R->g += (in->col.ch.green / 255.0f - R->g) * k;
    R->b += (in->col.ch.blue / 255.0f - R->b) * k;
    R->a += ((in->show ? 0.9f : 0) - R->a) * k;
    const uint32_t sig = (uint32_t)lrintf(R->r * 255) | (uint32_t)lrintf(R->g * 255) << 8 | (uint32_t)lrintf(R->b * 255) << 16 |
                         (uint32_t)lrintf(R->a * 255) << 24;
    if (sig != R->sig) {
        R->sig = sig;
        lv_obj_invalidate(o);
    }
}
