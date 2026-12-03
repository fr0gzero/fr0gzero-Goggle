/*
 * fr0gOS 4.0 anti-aliased raster helpers for canvases: every shape is blended over what is already there by
 * its pixel coverage, so edges are soft at any size (the 3.x f3_* helpers draw hard-edged stamps).
 */
#include <math.h>

#include "fr0g_hud_int.h"

void aa_px(f3cv_t *c, int x, int y, lv_color_t col, float a) {
    if (x < 0 || y < 0 || x >= c->w || y >= c->h || a <= 0.004f)
        return;
    lv_color_t *p = &c->b[y * c->w + x];
    *p = a >= 0.996f ? col : lv_color_mix(col, *p, (lv_opa_t)(a * 255));
}
void aa_disc(f3cv_t *c, float x, float y, float r, lv_color_t col, float a) {
    const int x0 = (int)floorf(x - r - 1), x1 = (int)ceilf(x + r + 1), y0 = (int)floorf(y - r - 1), y1 = (int)ceilf(y + r + 1);
    for (int yy = y0; yy <= y1; yy++)
        for (int xx = x0; xx <= x1; xx++) {
            const float cov = r + 0.5f - hypotf(xx + 0.5f - x, yy + 0.5f - y);
            if (cov > 0)
                aa_px(c, xx, yy, col, a * (cov > 1 ? 1 : cov));
        }
}
void aa_ring(f3cv_t *c, float cx, float cy, float r, float w, lv_color_t col, float a) {
    const int x0 = (int)floorf(cx - r - w - 1), x1 = (int)ceilf(cx + r + w + 1), y0 = (int)floorf(cy - r - w - 1), y1 = (int)ceilf(cy + r + w + 1);
    for (int yy = y0; yy <= y1; yy++)
        for (int xx = x0; xx <= x1; xx++) {
            const float cov = w * 0.5f + 0.5f - fabsf(hypotf(xx + 0.5f - cx, yy + 0.5f - cy) - r);
            if (cov > 0)
                aa_px(c, xx, yy, col, a * (cov > 1 ? 1 : cov));
        }
}
void aa_glow(f3cv_t *c, float x, float y, float r, lv_color_t col, float a) {   // soft radial falloff
    const int x0 = (int)floorf(x - r), x1 = (int)ceilf(x + r), y0 = (int)floorf(y - r), y1 = (int)ceilf(y + r);
    for (int yy = y0; yy <= y1; yy++)
        for (int xx = x0; xx <= x1; xx++) {
            const float d = hypotf(xx + 0.5f - x, yy + 0.5f - y) / r;
            if (d < 1)
                aa_px(c, xx, yy, col, a * (1 - d) * (1 - d));
        }
}
// a line of width w with round caps: exact distance to the segment, so joints and ends stay clean
void aa_line(f3cv_t *c, float x0, float y0, float x1, float y1, float w, lv_color_t col, float a) {
    const float hw = w * 0.5f, dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    const int bx0 = (int)floorf(fminf(x0, x1) - hw - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + hw + 1);
    const int by0 = (int)floorf(fminf(y0, y1) - hw - 1), by1 = (int)ceilf(fmaxf(y0, y1) + hw + 1);
    for (int yy = by0; yy <= by1; yy++) {
        if (yy < 0 || yy >= c->h)
            continue;
        for (int xx = bx0; xx <= bx1; xx++) {
            if (xx < 0 || xx >= c->w)
                continue;
            const float px = xx + 0.5f - x0, py = yy + 0.5f - y0;
            float t = l2 > 0 ? (px * dx + py * dy) / l2 : 0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            const float cov = hw + 0.5f - hypotf(px - t * dx, py - t * dy);
            if (cov > 0)
                aa_px(c, xx, yy, col, a * (cov > 1 ? 1 : cov));
        }
    }
}
// polyline through n points, drawn as one shape (each pixel takes its best coverage, no doubled joints).
// The points must run left to right (graphs); each column only visits the rows its nearby segments reach.
void aa_poly(f3cv_t *c, const float *xs, const float *ys, int n, float w, lv_color_t col, float a) {
    if (n < 2)
        return;
    const float hw = w * 0.5f;
    int X0 = (int)floorf(xs[0] - hw - 1), X1 = (int)ceilf(xs[n - 1] + hw + 1);
    X0 = X0 < 0 ? 0 : X0, X1 = X1 >= c->w ? c->w - 1 : X1;
    int s0 = 0;
    for (int xx = X0; xx <= X1; xx++) {
        while (s0 < n - 2 && xs[s0 + 1] + hw + 1 < xx)
            s0++;
        int s1 = s0;
        while (s1 < n - 2 && xs[s1 + 1] - hw - 1 <= xx + 1)
            s1++;
        float y0 = 1e9f, y1 = -1e9f;
        for (int i = s0; i <= s1; i++)
            y0 = fminf(y0, fminf(ys[i], ys[i + 1])), y1 = fmaxf(y1, fmaxf(ys[i], ys[i + 1]));
        int Y0 = (int)floorf(y0 - hw - 1), Y1 = (int)ceilf(y1 + hw + 1);
        Y0 = Y0 < 0 ? 0 : Y0, Y1 = Y1 >= c->h ? c->h - 1 : Y1;
        for (int yy = Y0; yy <= Y1; yy++) {
            float best = 0;
            for (int i = s0; i <= s1; i++) {
                const float dx = xs[i + 1] - xs[i], dy = ys[i + 1] - ys[i], l2 = dx * dx + dy * dy;
                const float px = xx + 0.5f - xs[i], py = yy + 0.5f - ys[i];
                float t = l2 > 0 ? (px * dx + py * dy) / l2 : 0;
                t = t < 0 ? 0 : t > 1 ? 1 : t;
                const float cov = hw + 0.5f - hypotf(px - t * dx, py - t * dy);
                if (cov > best)
                    best = cov;
            }
            if (best > 0)
                aa_px(c, xx, yy, col, a * (best > 1 ? 1 : best));
        }
    }
}
