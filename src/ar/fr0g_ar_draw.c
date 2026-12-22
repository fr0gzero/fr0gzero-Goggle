#include "fr0g_ar_draw.h"

#include <math.h>
#include <string.h>

typedef uint32_t u4 __attribute__((vector_size(16)));

ad_spot ad_place(const ar_lens *l, float ox, float oy, const ar_se3 *pose, const float X[3], const float up[3], float tall) {
    ad_spot a = {0};
    const float H[3] = {X[0] + up[0] * tall, X[1] + up[1] * tall, X[2] + up[2] * tall};
    if (!ar_project(l, pose, X, &a.fx, &a.fy) || !ar_project(l, pose, H, &a.hx, &a.hy)) return a;
    float d2 = 0;
    for (int i = 0; i < 3; i++) {
        const float c = pose->R[3 * i] * X[0] + pose->R[3 * i + 1] * X[1] + pose->R[3 * i + 2] * X[2] + pose->t[i];
        d2 += c * c;
    }
    a.fx += ox, a.hx += ox, a.fy += oy, a.hy += oy;
    a.dist = sqrtf(d2), a.size = hypotf(a.hx - a.fx, a.hy - a.fy);
    a.ok = a.size >= 5 && a.size < 3000;
    return a;
}
static const ad_art *pick(const ad_sprite *s, float size) {   /* smallest art that still has a pixel per 2.2 screen px */
    int i = 0;
    while (i < s->tiers - 1 && size > 2.2f * s->tier[i].n) i++;
    return &s->tier[i];
}
/* screen -> art, 16.16. A square, feet at the bottom middle, head at the top middle */
typedef struct { int32_t sx, tx, sy, ty; int64_t s0, t0; } map_t;
static map_t mapping(const ad_spot *a, int n) {
    const float ux = a->hx - a->fx, uy = a->hy - a->fy, k = (float)n / (a->size * a->size) * 65536.0f;   /* up on screen; right = (-uy, ux) */
    map_t m;
    m.sx = (int32_t)lrintf(-uy * k), m.sy = (int32_t)lrintf(ux * k);     /* art x per screen x, y */
    m.tx = (int32_t)lrintf(-ux * k), m.ty = (int32_t)lrintf(-uy * k);    /* art y (down) */
    m.s0 = (int64_t)((float)n * 32768.0f - (a->fx * (float)m.sx + a->fy * (float)m.sy));
    m.t0 = (int64_t)((float)n * 65536.0f - (a->fx * (float)m.tx + a->fy * (float)m.ty));
    return m;
}
ad_box ad_join(ad_box a, ad_box b) {
    if (a.x1 <= a.x0 || a.y1 <= a.y0) return b;
    if (b.x1 <= b.x0 || b.y1 <= b.y0) return a;
    return (ad_box){a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1};
}
void ad_wipe(const ad_plane *p, ad_box b) {
    if (b.x0 < p->clip.x0) b.x0 = p->clip.x0;
    if (b.y0 < p->clip.y0) b.y0 = p->clip.y0;
    if (b.x1 > p->clip.x1) b.x1 = p->clip.x1;
    if (b.y1 > p->clip.y1) b.y1 = p->clip.y1;
    if (b.x1 > b.x0)
        for (int y = b.y0; y < b.y1; y++) memset(p->px + y * p->stride + b.x0, 0, (size_t)(b.x1 - b.x0) * 4);
}
static void shade(const uint32_t *pal, int light, uint32_t *o) {   /* darker with distance, once per monster, not per pixel */
    for (int i = 0; i < 256; i++) {
        const uint32_t c = pal[i];
        uint32_t v = ((((c & 0xff00ff) * (uint32_t)light) >> 8) & 0xff00ff) | ((((c & 0x00ff00) * (uint32_t)light) >> 8) & 0x00ff00);
        /* the screen removes mid grey (0x7f7f7f) to show the video: keep monsters clear of it, or they get holes */
        if (((v >> 16) & 255) - 0x74u < 0x17u && ((v >> 8) & 255) - 0x74u < 0x17u && (v & 255) - 0x74u < 0x17u) v -= 0x181818u;
        o[i] = i ? 0xff000000u | v : 0;
    }
}
ad_box ad_draw(const ad_plane *p, const ad_sprite *s, const ad_spot *a, int light) {
    ad_box none = {0, 0, 0, 0};
    if (!a->ok) return none;
    const float ux = (a->hx - a->fx) * .5f, uy = (a->hy - a->fy) * .5f, rx = -uy, ry = ux;
    const float cx = a->fx + ux, cy = a->fy + uy, ex = fabsf(ux) + fabsf(rx), ey = fabsf(uy) + fabsf(ry);
    ad_box b = {(int)floorf(cx - ex), (int)floorf(cy - ey), (int)ceilf(cx + ex) + 1, (int)ceilf(cy + ey) + 1};
    if (b.x0 < p->clip.x0) b.x0 = p->clip.x0;
    if (b.y0 < p->clip.y0) b.y0 = p->clip.y0;
    if (b.x1 > p->clip.x1) b.x1 = p->clip.x1;
    if (b.y1 > p->clip.y1) b.y1 = p->clip.y1;
    if (b.x1 <= b.x0 || b.y1 <= b.y0) return none;
    const ad_art *art = pick(s, a->size);
    const int n = art->n;
    const map_t m = mapping(a, n);
    uint32_t pal[256];
    shade(s->pal, light < 0 ? 0 : light > 256 ? 256 : light, pal);
    const uint32_t lim = (uint32_t)n << 16;
    if (fabsf(ux) < .035f * a->size * .5f) {   /* within 2 degrees of upright: columns line up, rows repeat */
        uint16_t col[2048];
        int x0 = b.x1, x1 = b.x0;
        for (int x = b.x0; x < b.x1; x++) {
            const int64_t S = m.s0 + (int64_t)m.sx * x + (int64_t)m.sy * (int)cy;
            if (S >= 0 && S < lim) {
                if (x < x0) x0 = x;
                x1 = x + 1;
                col[x - b.x0] = (uint16_t)(S >> 16);
            }
        }
        int last = -1;
        static uint32_t row[2048] __attribute__((aligned(16)));
        int sp[AD_MAXN + 2][2], ns = 0;
        for (int y = b.y0; y < b.y1; y++) {
            const int64_t T = m.t0 + (int64_t)m.ty * y;
            if (T < 0 || T >= lim) continue;
            const int t = (int)(T >> 16);
            if (t != last) {   /* new art row: build it once with its solid spans, then copy it down */
                const uint8_t *r = art->px + t * n;
                last = t, ns = 0;
                bool in = false;
                for (int x = x0; x < x1; x++) {
                    const uint8_t c = r[col[x - b.x0]];
                    row[x - x0] = pal[c];
                    if (c && !in) sp[ns][0] = x, in = true;
                    if (!c && in) sp[ns++][1] = x, in = false;
                }
                if (in) sp[ns++][1] = x1;
            }
            uint32_t *d = p->px + y * p->stride;
            for (int i = 0; i < ns; i++) memcpy(d + sp[i][0], row + (sp[i][0] - x0), (size_t)(sp[i][1] - sp[i][0]) * 4);
        }
        return b;
    }
    /* Close up, one art pixel covers many screen pixels: sample every second one each way and paint 2 x 2. A quarter of the work,
     * and the art's own squares are still bigger than the steps. */
    if (a->size >= 2.2f * (float)n) {
        b.x0 &= ~1, b.y0 &= ~1;   /* the same grid for every monster and every frame, or edges shimmer */
        const int64_t dS = 2 * (int64_t)m.sx, dT = 2 * (int64_t)m.tx;
        for (int y = b.y0; y < b.y1; y += 2) {
            int64_t S = m.s0 + (int64_t)m.sy * y + (int64_t)m.sx * b.x0, T = m.t0 + (int64_t)m.ty * y + (int64_t)m.tx * b.x0;
            const int cnt = (b.x1 - b.x0 + 1) / 2;
            float lo = 0, hi = (float)cnt;
            const float q[2][2] = {{(float)S, (float)dS}, {(float)T, (float)dT}};
            for (int k = 0; k < 2; k++) {
                if (fabsf(q[k][1]) < 1) {
                    if (q[k][0] < 0 || q[k][0] >= (float)lim) hi = -1;
                    continue;
                }
                float u = -q[k][0] / q[k][1], w = ((float)lim - 1 - q[k][0]) / q[k][1];
                if (u > w) { const float s2 = u; u = w, w = s2; }
                if (u > lo) lo = u;
                if (w < hi) hi = w;
            }
            int i = (int)ceilf(lo), e = (int)floorf(hi) + 1;
            if (e > cnt) e = cnt;
            while (i < e && ((uint64_t)(S + dS * i) >= lim || (uint64_t)(T + dT * i) >= lim)) i++;
            while (i < e && ((uint64_t)(S + dS * (e - 1)) >= lim || (uint64_t)(T + dT * (e - 1)) >= lim)) e--;
            if (i >= e) continue;
            uint32_t su = (uint32_t)(S + dS * i), tu = (uint32_t)(T + dT * i);
            const uint32_t ds = (uint32_t)dS, dt = (uint32_t)dT;
            uint32_t *d = p->px + y * p->stride + b.x0 + 2 * i, *d2 = y + 1 < b.y1 ? d + p->stride : d;
            for (int c = e - i; c; c--, d += 2, d2 += 2, su += ds, tu += dt) {
                const uint8_t v = art->px[(tu >> 16) * (uint32_t)n + (su >> 16)];
                if (v) d[0] = d[1] = d2[0] = d2[1] = pal[v];
            }
        }
        if (b.x1 & 1) b.x1++;   /* the last pair may reach one further; the clip edge is even */
        return b;
    }
    for (int y = b.y0; y < b.y1; y++) {   /* leaning: work out where this row enters and leaves the square, then step */
        int64_t S = m.s0 + (int64_t)m.sy * y + (int64_t)m.sx * b.x0 , T = m.t0 + (int64_t)m.ty * y + (int64_t)m.tx * b.x0;
        float lo = 0, hi = (float)(b.x1 - b.x0);
        const float q[2][2] = {{(float)S, (float)m.sx}, {(float)T, (float)m.tx}};
        for (int k = 0; k < 2; k++) {
            if (fabsf(q[k][1]) < 1) {
                if (q[k][0] < 0 || q[k][0] >= (float)lim) hi = -1;
                continue;
            }
            float u = -q[k][0] / q[k][1], w = ((float)lim - 1 - q[k][0]) / q[k][1];
            if (u > w) { const float t = u; u = w, w = t; }
            if (u > lo) lo = u;
            if (w < hi) hi = w;
        }
        int i = (int)ceilf(lo), e = (int)floorf(hi) + 1;
        if (e > b.x1 - b.x0) e = b.x1 - b.x0;
        while (i < e && ((uint64_t)(S + (int64_t)m.sx * i) >= lim || (uint64_t)(T + (int64_t)m.tx * i) >= lim)) i++;
        while (i < e && ((uint64_t)(S + (int64_t)m.sx * (e - 1)) >= lim || (uint64_t)(T + (int64_t)m.tx * (e - 1)) >= lim)) e--;
        if (i >= e) continue;
        uint32_t su = (uint32_t)(S + (int64_t)m.sx * i), tu = (uint32_t)(T + (int64_t)m.tx * i);
        const uint32_t ds = (uint32_t)m.sx, dt = (uint32_t)m.tx;
        uint32_t *d = p->px + y * p->stride + b.x0 + i;
        for (int c = e - i; c; c--, d++, su += ds, tu += dt) {
            const uint8_t v = art->px[(tu >> 16) * (uint32_t)n + (su >> 16)];
            if (v) *d = pal[v];
        }
    }
    return b;
}
bool ad_hit(const ad_sprite *s, const ad_spot *a, float x, float y) {
    if (!a->ok) return false;
    const ad_art *art = pick(s, a->size);
    const map_t m = mapping(a, art->n);
    const int64_t S = m.s0 + (int64_t)((float)m.sx * x + (float)m.sy * y) , T = m.t0 + (int64_t)((float)m.tx * x + (float)m.ty * y), lim = (int64_t)art->n << 16;
    return S >= 0 && T >= 0 && S < lim && T < lim && art->px[(T >> 16) * art->n + (S >> 16)];
}
