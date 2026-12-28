#include "fr0g_ar_draw.h"

#include <math.h>
#include <string.h>

typedef uint32_t u4 __attribute__((vector_size(16)));

ad_spot ad_place(const ar_lens *l, float ox, float oy, const ar_se3 *pose, const float X[3], const float up[3], float tall) {
    ad_spot a = {0};
    const float H[3] = {X[0] + up[0] * tall, X[1] + up[1] * tall, X[2] + up[2] * tall};
    if (!ar_project(l, pose, H, &a.hx, &a.hy)) return a;
    if (!ar_project(l, pose, X, &a.fx, &a.fy)) {   /* right in front of something as tall as you: its feet are out of the lens. Go by the part above them */
        float t = .15f, Y[3];
        for (; t < .7f; t += .15f) {
            for (int k = 0; k < 3; k++) Y[k] = X[k] + up[k] * tall * t;
            if (ar_project(l, pose, Y, &a.fx, &a.fy)) break;
        }
        if (t >= .7f) return a;
        a.fx = a.hx + (a.fx - a.hx) / (1 - t), a.fy = a.hy + (a.fy - a.hy) / (1 - t);
    }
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
const ad_art *ad_pick(const ad_sprite *s, float size) {   /* smallest art that still has a pixel per 2.2 screen px */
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
    const ad_art *art = ad_pick(s, a->size);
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
    const ad_art *art = ad_pick(s, a->size);
    const map_t m = mapping(a, art->n);
    const int64_t S = m.s0 + (int64_t)((float)m.sx * x + (float)m.sy * y) , T = m.t0 + (int64_t)((float)m.tx * x + (float)m.ty * y), lim = (int64_t)art->n << 16;
    return S >= 0 && T >= 0 && S < lim && T < lim && art->px[(T >> 16) * art->n + (S >> 16)];
}

/* ---- flat against the wall ---- */
void ad_flat_map(const float m[9], float x, float y, float *u, float *v) {
    const float w = 1 / (m[6] * x + m[7] * y + m[8]);
    *u = (m[0] * x + m[1] * y + m[2]) * w, *v = (m[3] * x + m[4] * y + m[5]) * w;
}
/* From close by, the corners of something big are far out in the lens, where straight lines bend and which can't see behind it. So go by the part of the
 * picture that is in front of the camera, and draw the lines on from there. w: left, top, right, bottom of that part, 0..1. False: all of it is */
#define SEEN 1.0f   /* that far off the middle, for every metre away */
static bool in_front(const ar_se3 *p, const float X[3], const float r[3], const float u[3], float tall, float w[4]) {
    const float *R = p->R, n[3] = {r[1] * u[2] - r[2] * u[1], r[2] * u[0] - r[0] * u[2], r[0] * u[1] - r[1] * u[0]};
    float D[3], an = 0, dn = 0, s = 0, v = 0, z = p->t[2];
    for (int k = 0; k < 3; k++) D[k] = -(R[k] * p->t[0] + R[3 + k] * p->t[1] + R[6 + k] * p->t[2]) - X[k], an += R[6 + k] * n[k], dn += D[k] * n[k];
    if (an > -.2f || dn <= 0) return false;   /* seen edge on */
    for (int k = 0; k < 3; k++) D[k] -= R[6 + k] * dn / an, s += D[k] * r[k], v += D[k] * u[k];   /* what the camera points at */
    s = s / tall + .5f, v = 1 - v / tall;
    s = s < 0 ? 0 : s > 1 ? 1 : s, v = v < 0 ? 0 : v > 1 ? 1 : v;
    for (int k = 0; k < 3; k++) z += R[6 + k] * (X[k] + (r[k] * (s - .5f) + u[k] * (1 - v)) * tall);
    const float h = SEEN * z / tall;
    if (h >= 1 || h < .02f) return false;
    w[0] = fmaxf(0, s - h), w[1] = fmaxf(0, v - h), w[2] = fminf(1, s + h), w[3] = fminf(1, v + h);
    return w[0] > 0 || w[1] > 0 || w[2] < 1 || w[3] < 1;
}
ad_flat ad_place_flat(const ar_lens *l, float ox, float oy, const ar_se3 *pose, const float X[3], const float r[3], const float up[3], float tall) {
    ad_flat f = {0};
    static const float C[4][2] = {{-.5f, 1}, {.5f, 1}, {.5f, 0}, {-.5f, 0}};
    float e[4] = {0, 0, 1, 1};
    const bool part = in_front(pose, X, r, up, tall, e);
    for (int i = 0; i < 4; i++) {
        float P[3];
        const float c0 = part ? (i == 1 || i == 2 ? e[2] : e[0]) - .5f : C[i][0], c1 = part ? 1 - (i > 1 ? e[3] : e[1]) : C[i][1];
        for (int k = 0; k < 3; k++) P[k] = X[k] + (r[k] * c0 + up[k] * c1) * tall;
        if (!ar_project(l, pose, P, &f.q[i][0], &f.q[i][1])) return f;
        f.q[i][0] += ox, f.q[i][1] += oy;
    }
    const float (*q)[2] = (const float(*)[2])f.q;
    float area = 0;
    for (int i = 0; i < 4; i++) {   /* every corner must turn the same way, or it is seen from behind or folded over */
        const float *a = q[i], *b = q[(i + 1) & 3], *c = q[(i + 2) & 3];
        if ((b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]) <= 0) return f;
        area += a[0] * b[1] - a[1] * b[0];
    }
    /* the unit square onto these four corners, and its inverse */
    const float sx = q[0][0] - q[1][0] + q[2][0] - q[3][0], sy = q[0][1] - q[1][1] + q[2][1] - q[3][1];
    const float ax = q[1][0] - q[2][0], ay = q[1][1] - q[2][1], bx = q[3][0] - q[2][0], by = q[3][1] - q[2][1], d = ax * by - ay * bx;
    const float g = (sx * by - sy * bx) / d, h = (ax * sy - ay * sx) / d;
    float *m = f.from, *o = f.to;
    m[0] = q[1][0] - q[0][0] + g * q[1][0], m[1] = q[3][0] - q[0][0] + h * q[3][0], m[2] = q[0][0];
    m[3] = q[1][1] - q[0][1] + g * q[1][1], m[4] = q[3][1] - q[0][1] + h * q[3][1], m[5] = q[0][1];
    m[6] = g, m[7] = h, m[8] = 1;
    if (part) {   /* from that part to the whole picture */
        const float iu = 1 / (e[2] - e[0]), iv = 1 / (e[3] - e[1]);
        for (int k = 0; k < 9; k += 3) m[k + 2] -= m[k] * iu * e[0] + m[k + 1] * iv * e[1], m[k] *= iu, m[k + 1] *= iv;
        for (int i = 0; i < 4; i++) {
            const float a = C[i][0] + .5f, b = 1 - C[i][1];
            if (m[6] * a + m[7] * b + m[8] < .08f) return f;   /* so close that a corner is beside or behind you */
            ad_flat_map(m, a, b, &f.q[i][0], &f.q[i][1]);
        }
    }
    o[0] = m[4] * m[8] - m[5] * m[7], o[1] = m[2] * m[7] - m[1] * m[8], o[2] = m[1] * m[5] - m[2] * m[4];
    o[3] = m[5] * m[6] - m[3] * m[8], o[4] = m[0] * m[8] - m[2] * m[6], o[5] = m[2] * m[3] - m[0] * m[5];
    o[6] = m[3] * m[7] - m[4] * m[6], o[7] = m[1] * m[6] - m[0] * m[7], o[8] = m[0] * m[4] - m[1] * m[3];
    f.size = fmaxf(hypotf(q[0][0] - q[3][0], q[0][1] - q[3][1]), hypotf(q[1][0] - q[2][0], q[1][1] - q[2][1]));
    f.ok = area > 50 && f.size >= 5 && f.size < 3000;
    return f;
}
ad_flat ad_place_card(float x, float y, float size, float ux, float uy, bool mirror) {   /* x, y: its middle; ux, uy: which way is up on the screen, length 1 */
    ad_flat f = {0};
    const float h = size * .5f, rx = -uy, ry = ux, sgn = mirror ? -1.f : 1.f;
    static const float C[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}};
    for (int i = 0; i < 4; i++) f.q[i][0] = x + h * (rx * C[i][0] + ux * C[i][1]), f.q[i][1] = y + h * (ry * C[i][0] + uy * C[i][1]);
    float *m = f.from, *o = f.to;
    m[0] = sgn * size * rx, m[1] = -size * ux, m[2] = x - .5f * (m[0] + m[1]);
    m[3] = sgn * size * ry, m[4] = -size * uy, m[5] = y - .5f * (m[3] + m[4]);
    m[6] = m[7] = 0, m[8] = 1;
    o[0] = m[4], o[1] = -m[1], o[2] = m[1] * m[5] - m[2] * m[4];
    o[3] = -m[3], o[4] = m[0], o[5] = m[2] * m[3] - m[0] * m[5];
    o[6] = o[7] = 0, o[8] = m[0] * m[4] - m[1] * m[3];
    if (o[8] < 0) for (int i = 0; i < 9; i++) o[i] = -o[i];   /* mirrored: the same point, and always in front */
    f.size = size, f.ok = size >= 5 && size < 3000;
    return f;
}
/* the part of a picture that has anything in it, with a pixel to spare: the art sits in a much bigger empty square. Looked up once per picture */
struct ad_fresh ad_fresh[2];
const uint8_t *ad_filled(const ad_art *a) {
    static struct { const uint8_t *px; uint8_t b[4]; } seen[1024];   /* one caller, one thread */
    for (int k = 0; k < 2; k++)
        if (a->px == ad_fresh[k].px) return ad_fresh[k].box;
    unsigned h = (unsigned)((uintptr_t)a->px >> 6) * 2654435761u >> 22;
    for (int tries = 0; tries < 8 && seen[h].px && seen[h].px != a->px; tries++) h = (h + 1) & 1023;
    if (seen[h].px == a->px) return seen[h].b;
    const int n = a->n;
    int x0 = n, y0 = n, x1 = 0, y1 = 0;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (a->px[y * n + x]) x0 = x < x0 ? x : x0, x1 = x + 1 > x1 ? x + 1 : x1, y0 = y < y0 ? y : y0, y1 = y + 1;
    if (x1 <= x0) x0 = y0 = 0, x1 = y1 = 1;
    seen[h].px = a->px, seen[h].b[0] = (uint8_t)(x0 > 0 ? x0 - 1 : 0), seen[h].b[1] = (uint8_t)(y0 > 0 ? y0 - 1 : 0), seen[h].b[2] = (uint8_t)(x1 < n ? x1 + 1 : n), seen[h].b[3] = (uint8_t)(y1 < n ? y1 + 1 : n);
    return seen[h].b;
}
ad_box ad_draw_flat(const ad_plane *p, const ad_sprite *s, const ad_flat *f, int light, bool rough) {
    const ad_box none = {0, 0, 0, 0};
    if (!f->ok) return none;
    const ad_art *art = ad_pick(s, f->size);
    const int n = art->n;
    const uint8_t *in = ad_filled(art);
    const float U[4] = {in[0], in[2], in[2], in[0]}, V[4] = {in[1], in[1], in[3], in[3]};
    float q[4][2], lx = 1e9f, ly = 1e9f, hx = -1e9f, hy = -1e9f;   /* corners of the filled part, on screen */
    for (int i = 0; i < 4; i++) {
        ad_flat_map(f->from, U[i] / (float)n, V[i] / (float)n, &q[i][0], &q[i][1]);
        lx = fminf(lx, q[i][0]), hx = fmaxf(hx, q[i][0]), ly = fminf(ly, q[i][1]), hy = fmaxf(hy, q[i][1]);
    }
    const ad_box c = p->clip;
    if (hx <= (float)c.x0 || lx >= (float)c.x1 || hy <= (float)c.y0 || ly >= (float)c.y1) return none;
    const int st = (rough ? 2 : 1) * (f->size >= 4.4f * (float)n ? 4 : f->size >= 2.2f * (float)n ? 2 : 1);   /* screen pixels per look-up, each way */
    ad_box b = {(int)fmaxf(floorf(lx), (float)c.x0) & -st, (int)fmaxf(floorf(ly), (float)c.y0) & -st, (int)fminf(ceilf(hx) + 1, (float)c.x1), (int)fminf(ceilf(hy) + 1, (float)c.y1)};
    if (b.x0 < c.x0) b.x0 = c.x0;
    if (b.y0 < c.y0) b.y0 = c.y0;
    uint32_t pal[256];
    shade(s->pal, light < 0 ? 0 : light > 256 ? 256 : light, pal);
    const float *m = f->to, N = (float)n * 65536.0f;
    const uint32_t lim = (uint32_t)n << 16;
    static uint32_t line[2048];
    int16_t run[AD_MAXN][2];
    for (int y = b.y0; y < b.y1; y += st) {
        const float yc = (float)y + (float)(st - 1) * .5f;
        float lo = 1e9f, hi = -1e9f;   /* where this row crosses the four sides */
        for (int i = 0; i < 4; i++) {
            const float *A = q[i], *B = q[(i + 1) & 3];
            if ((A[1] <= yc) == (B[1] <= yc)) continue;
            const float x = A[0] + (B[0] - A[0]) * (yc - A[1]) / (B[1] - A[1]);
            lo = fminf(lo, x), hi = fmaxf(hi, x);
        }
        if (hi < lo || hi < (float)b.x0 || lo > (float)b.x1) continue;
        int x = b.x0 + (lo > (float)b.x0 ? (int)((lo - (float)b.x0) / (float)st) * st : 0);
        const int e = hi < (float)b.x1 ? (int)hi + 1 : b.x1, rows = y + st > b.y1 ? b.y1 - y : st;
        const float xc = (float)x + (float)(st - 1) * .5f, dw = m[6] * (float)st, ds = m[0] * (float)st, dt = m[3] * (float)st;
        float S = m[0] * xc + m[1] * yc + m[2], T = m[3] * xc + m[4] * yc + m[5], W = m[6] * xc + m[7] * yc + m[8];
        float k = N / W;
        int nr = 0;   /* solid stretches of this row: worked out once, then copied down */
        int32_t s0 = (int32_t)(S * k), t0 = (int32_t)(T * k);
        while (x < e) {   /* exact every eighth look-up, straight in between */
            S += ds * 8, T += dt * 8, W += dw * 8, k = N / W;
            const int32_t s1 = (int32_t)(S * k), t1 = (int32_t)(T * k), js = (s1 - s0) / 8, jt = (t1 - t0) / 8;
            for (int i = 0; i < 8 && x < e; i++, x += st, s0 += js, t0 += jt) {
                if ((uint32_t)s0 >= lim || (uint32_t)t0 >= lim) continue;
                const uint8_t v = art->px[(t0 >> 16) * n + (s0 >> 16)];
                if (!v) continue;
                const uint32_t col = pal[v];
                if (st == 1) { p->px[y * p->stride + x] = col; continue; }
                const int w = x + st > b.x1 ? b.x1 - x : st;
                if (nr && run[nr - 1][1] == x) run[nr - 1][1] = (int16_t)(x + w);
                else run[nr][0] = (int16_t)x, run[nr++][1] = (int16_t)(x + w);
                for (int u = 0; u < w; u++) line[x + u] = col;
            }
            s0 = s1, t0 = t1;
        }
        for (int j = 0; j < rows && nr; j++)
            for (int i = 0; i < nr; i++) memcpy(p->px + (y + j) * p->stride + run[i][0], line + run[i][0], (size_t)(run[i][1] - run[i][0]) * 4);
    }
    return b;
}
bool ad_hit_flat(const ad_sprite *s, const ad_flat *f, float x, float y) {
    if (!f->ok) return false;
    float u, v;
    ad_flat_map(f->to, x, y, &u, &v);
    const ad_art *art = ad_pick(s, f->size);
    return u >= 0 && v >= 0 && u < 1 && v < 1 && art->px[(int)(v * art->n) * art->n + (int)(u * art->n)];
}

/* ---- a body with depth ---- */
enum { SIDES = 16 };
void ad_make_body(const ad_art *a, const uint32_t *pal, float round, uint8_t *deep, uint8_t *lit) {
    enum { M = AD_MAXN };
    static float h[M * M], t[M * M];
    const int n = a->n;
    /* how far is it to the nearest empty pixel? down each column first, then across: exact, and quick */
    for (int x = 0; x < n; x++) {
        int d = 0;
        for (int y = 0; y < n; y++) d = a->px[y * n + x] ? d + 1 : 0, t[y * n + x] = (float)d;
        d = 0;
        for (int y = n - 1; y >= 0; y--) d = a->px[y * n + x] ? d + 1 : 0, t[y * n + x] = fminf(t[y * n + x], (float)d);
    }
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float b = 1e9f;
            if (a->px[y * n + x])
                for (int i = -1; i <= n; i++) {
                    const float q = i < 0 || i >= n ? 0 : t[y * n + i], e = (float)((x - i) * (x - i)) + q * q;
                    b = e < b ? e : b;
                }
            float r = b < 1e8f ? sqrtf(b) / round : 0;
            r = r > 1 ? 1 : r;
            const uint32_t c = pal[a->px[y * n + x]];   /* bright parts stand out a little: teeth, eyes, ridges */
            const float g = ((float)(c >> 16 & 255) * .3f + (float)(c >> 8 & 255) * .59f + (float)(c & 255) * .11f) / 255;
            h[y * n + x] = a->px[y * n + x] ? fminf(1, .82f * sqrtf(1 - (1 - r) * (1 - r)) + .3f * g * r) : 0;
        }
    for (int k = 0; k < 2; k++) {   /* smoother, without letting the emptiness outside pull the rim down */
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                float s = 0, w = 0;
                for (int j = y ? y - 1 : 0; j <= y + 1 && j < n; j++)
                    for (int i = x ? x - 1 : 0; i <= x + 1 && i < n; i++)
                        if (a->px[j * n + i]) s += h[j * n + i], w++;
                t[y * n + x] = a->px[y * n + x] ? s / w : 0;
            }
        memcpy(h, t, sizeof(float) * (size_t)(n * n));
    }
    const float k = (float)n * .11f;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const int i = y * n + x;
            const float nx = ((x ? h[i - 1] : 0) - (x < n - 1 ? h[i + 1] : 0)) * k, ny = ((y ? h[i - n] : 0) - (y < n - 1 ? h[i + n] : 0)) * k;
            const float s = .52f + .62f * (.66f - .42f * nx - .62f * ny) / sqrtf(nx * nx + ny * ny + 1);   /* the light comes from above, a little from the left */
            deep[i] = a->px[i] ? (uint8_t)(1 + 254 * h[i]) : 0;
            lit[i] = (uint8_t)lrintf(fmaxf(0, fminf(1, (s - .35f) / .87f)) * (SIDES - 1));
        }
}
/* the same as cubes: as many steps out as there are cubes across for that distance, and hardly two next to each other lit the same */
void ad_cubes(int n, int levels, uint8_t *deep, uint8_t *lit) {
    for (int i = 0; i < n * n; i++) {
        if (!deep[i]) continue;
        const int q = (deep[i] * levels + 127) / 255;
        deep[i] = (uint8_t)((q < 1 ? 1 : q) * 255 / levels);
        const int l = 5 + lit[i] * 9 / (SIDES - 1) + ((i % n + i / n) & 1);
        lit[i] = (uint8_t)(l > SIDES - 1 ? SIDES - 1 : l);
    }
}
void ad_half_body(const ad_art *big, const ad_art *small, const uint8_t *D, const uint8_t *L, uint8_t *deep, uint8_t *lit) {   /* the small pictures get the big one's shape, so it doesn't change as you come closer */
    const int n = small->n, z = big->n / n;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int d = 0, l = 0, w = 0;
            for (int j = 0; j < z; j++)
                for (int i = 0; i < z; i++) {
                    const int q = (y * z + j) * big->n + x * z + i;
                    if (D[q]) d += D[q], l += L[q], w++;
                }
            const int q = y * n + x;
            deep[q] = !small->px[q] ? 0 : (uint8_t)(w ? d / w : 1), lit[q] = (uint8_t)(w ? l / w : SIDES / 2);
        }
}
/* Straight through the body from near to far, on the picture: s, t and their steps in 16.16. Where does it meet the surface? -1 = it doesn't */
enum { FRONT, SIDE, TOP, UNDER };
static inline int meet(const ad_body *b, uint32_t lim, int32_t s, int32_t t, int32_t ds, int32_t dt, int steps, int fall, int *side, int32_t *hs, int32_t *ht, uint8_t *colour) {   /* side: which face of the cube; hs, ht: where on it */
    const int n = b->art->n;
    const uint8_t *px = b->art->px, *deep = b->deep;
    for (int k = steps, at = 255; k >= 0; k--, s += ds, t += dt, at -= fall) {
        if ((uint32_t)s >= lim || (uint32_t)t >= lim) continue;
        const int i = (t >> 16) * n + (s >> 16);
        if (!px[i] || (deep[i] < at && k)) continue;
        *colour = px[i];   /* on the wall itself anything in the picture counts: glows and sparks have no depth */
        *side = FRONT, *hs = s, *ht = t;
        if (deep[i] - at > fall && k < steps) {   /* came in below its top, so through a wall: the one between this cube and the one the ray was over before */
            const int32_t os = s - ds, ot = t - dt;
            if ((ot >> 16) != (t >> 16) && ((os >> 16) == (s >> 16) || (dt < 0 ? -dt : dt) > (ds < 0 ? -ds : ds))) *side = dt > 0 ? TOP : UNDER;
            else *side = SIDE;
        }
        return i;
    }
    return -1;
}
static int steps_for(const ad_solid *f, int n) {   /* a step per art pixel that near and far are apart, seen from here */
    float m = 0;
    for (int i = 0; i < 4; i++) {
        float u, v, a, b;
        ad_flat_map(f->near.to, f->far.q[i][0], f->far.q[i][1], &u, &v), ad_flat_map(f->far.to, f->far.q[i][0], f->far.q[i][1], &a, &b);
        m = fmaxf(m, fmaxf(fabsf(u - a), fabsf(v - b)));
    }
    const int k = (int)ceilf(m * (float)n);
    return k < 2 ? 2 : k > 16 ? 16 : k;
}
static inline int32_t near_int(float v) { return (int32_t)fmaxf(-2.6e8f, fminf(2.6e8f, v)); }   /* right at the edge of the wall's plane everything is infinitely far away */
ad_box ad_draw_solid(const ad_plane *p, const ad_body *s, const ad_solid *f, int light) {
    const ad_box none = {0, 0, 0, 0}, c = p->clip;
    const int n = s->art->n;
    const uint8_t *in = ad_filled(s->art);
    float q[2][4][2], lx = 1e9f, ly = 1e9f, hx = -1e9f, hy = -1e9f;
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < 4; i++) {   /* the filled part's corners, on both pictures */
            float *o = q[k][i];
            ad_flat_map(k ? f->far.from : f->near.from, (float)(i == 1 || i == 2 ? in[2] : in[0]) / (float)n, (float)(i > 1 ? in[3] : in[1]) / (float)n, &o[0], &o[1]);
            lx = fminf(lx, o[0]), hx = fmaxf(hx, o[0]), ly = fminf(ly, o[1]), hy = fmaxf(hy, o[1]);
        }
    if (hx <= (float)c.x0 || lx >= (float)c.x1 || hy <= (float)c.y0 || ly >= (float)c.y1) return none;
    const float size = f->near.size;
    const int st = size >= 7 * (float)n ? 4 : size >= 1.9f * (float)n ? 2 : 1;
    ad_box b = {(int)fmaxf(floorf(lx), (float)c.x0) & -st, (int)fmaxf(floorf(ly), (float)c.y0) & -st, (int)fminf(ceilf(hx) + 1, (float)c.x1), (int)fminf(ceilf(hy) + 1, (float)c.y1)};
    if (b.x0 < c.x0) b.x0 = c.x0;
    if (b.y0 < c.y0) b.y0 = c.y0;
    /* every colour in every light, kept for as long as neither changes */
    static uint32_t pals[3][SIDES][256];
    static struct { const uint32_t *from; int light; uint32_t sum, used; } had[3];
    static uint32_t clock;
    uint32_t sum = 0;   /* effects write new colours into the same place */
    for (int i = 0; i < 256; i++) sum = sum * 31 + s->pal[i];
    light = (light + 4) & ~7;
    int slot = 0;
    for (int k = 0; k < 3; k++)
        if (had[k].used && had[k].from == s->pal && had[k].light == light && had[k].sum == sum) { slot = k; goto known; }
        else if (had[k].used < had[slot].used) slot = k;
    had[slot].from = s->pal, had[slot].light = light, had[slot].sum = sum, had[slot].used = 0;
known:;
    uint32_t(*pal)[256] = pals[slot];
    const bool fresh = !had[slot].used;
    had[slot].used = ++clock;
    for (int k = 0; k < SIDES && fresh; k++) {
        const int l = (light < 0 ? 0 : light > 256 ? 256 : light) * (90 + k * 222 / (SIDES - 1)) >> 8;   /* .35 to 1.22 */
        for (int i = 1; i < 256; i++) {
            const uint32_t o = s->pal[i];
            int R = (int)(o >> 16 & 255) * l >> 8, G = (int)(o >> 8 & 255) * l >> 8, B = (int)(o & 255) * l >> 8;
            R = R > 255 ? 255 : R, G = G > 255 ? 255 : G, B = B > 255 ? 255 : B;
            if ((unsigned)(R - 0x74) < 0x17 && (unsigned)(G - 0x74) < 0x17 && (unsigned)(B - 0x74) < 0x17) R -= 0x18, G -= 0x18, B -= 0x18;   /* the see-through grey: see shade() */
            pal[k][i] = 0xff000000u | (uint32_t)R << 16 | (uint32_t)G << 8 | (uint32_t)B;
        }
    }
    const int steps = steps_for(f, n), fall = 254 / steps;
    const uint32_t lim = (uint32_t)n << 16;
    const float N = (float)n * 65536.0f, per = 1 / (float)steps;
    static uint32_t line[4][2048];   /* one for each row that shares a look into the body: the picture on a cube's face is finer than that */
    const float mid = (float)(st - 1) * .5f;
    const int32_t rim = !s->skin && size >= 4.5f * (float)n ? (int32_t)(1.15f * N / size) : 0;   /* a cube big enough to see gets a light edge on top and a dark one below and to the right, a pixel wide */
    int16_t run[1024][2];
    for (int y = b.y0; y < b.y1; y += st) {
        const float yc = (float)y + (float)(st - 1) * .5f;
        float lo = 1e9f, hi = -1e9f;   /* between the outermost sides of the two pictures and what joins them */
        for (int i = 0; i < 12; i++) {
            const float *A = i < 8 ? q[i >> 2][i & 3] : q[0][i & 3], *B = i < 8 ? q[i >> 2][(i + 1) & 3] : q[1][i & 3];
            if ((A[1] <= yc) == (B[1] <= yc)) continue;
            const float x = A[0] + (B[0] - A[0]) * (yc - A[1]) / (B[1] - A[1]);
            lo = fminf(lo, x), hi = fmaxf(hi, x);
        }
        if (hi < lo || hi < (float)b.x0 || lo > (float)b.x1) continue;
        int x = b.x0 + (lo > (float)b.x0 ? (int)((lo - (float)b.x0) / (float)st) * st : 0), nr = 0;
        const int e = hi < (float)b.x1 ? (int)hi + 1 : b.x1, rows = y + st > b.y1 ? b.y1 - y : st;
        const float xc = (float)x + (float)(st - 1) * .5f;
        float S[2], T[2], V[2], dS[2], dT[2], dV[2];
        int32_t g[4], j[4];   /* near s, t; far s, t */
        for (int k = 0; k < 2; k++) {
            const float *m = k ? f->far.to : f->near.to;
            S[k] = m[0] * xc + m[1] * yc + m[2], T[k] = m[3] * xc + m[4] * yc + m[5], V[k] = m[6] * xc + m[7] * yc + m[8];
            dS[k] = m[0] * (float)(8 * st), dT[k] = m[3] * (float)(8 * st), dV[k] = m[6] * (float)(8 * st);
            const float r = N / V[k];
            g[2 * k] = near_int(S[k] * r), g[2 * k + 1] = near_int(T[k] * r);
        }
        while (x < e) {   /* exact every eighth look-up, straight in between */
            int32_t z[4], along[4] = {0, 0, 0, 0};   /* on the near picture: how far one pixel to the right, and one down, is */
            if (st > 1 && (s->skin || s->under)) {
                const float *m = f->near.to, v = 1 / V[0], k = N * v * v;
                along[0] = near_int((m[0] * V[0] - S[0] * m[6]) * k), along[1] = near_int((m[3] * V[0] - T[0] * m[6]) * k);
                along[2] = near_int((m[1] * V[0] - S[0] * m[7]) * k), along[3] = near_int((m[4] * V[0] - T[0] * m[7]) * k);
            }
            for (int k = 0; k < 2; k++) {
                S[k] += dS[k], T[k] += dT[k], V[k] += dV[k];
                const float r = N / V[k];
                z[2 * k] = near_int(S[k] * r), z[2 * k + 1] = near_int(T[k] * r);
            }
            for (int k = 0; k < 4; k++) j[k] = (z[k] - g[k]) / 8;
            for (int i = 0; i < 8 && x < e; i++, x += st, g[0] += j[0], g[1] += j[1], g[2] += j[2], g[3] += j[3]) {
                int face;
                int32_t hs, ht;
                uint8_t v;
                const int at = meet(s, lim, g[0], g[1], (int32_t)((float)(g[2] - g[0]) * per), (int32_t)((float)(g[3] - g[1]) * per), steps, fall, &face, &hs, &ht, &v);
                if (at < 0) continue;
                static const int8_t TURN[4] = {0, -5, 3, -7};   /* the light comes from above */

                int l = v >= AD_GLOWS && v < AD_GORE ? 11 : s->lit[at] + TURN[face];   /* light and embers shine by themselves */
                l = l < 0 ? 0 : l > SIDES - 1 ? SIDES - 1 : l;
                const int w = x + st > b.x1 ? b.x1 - x : st;
                const uint32_t *lit = pal[l], col = lit[v];
                const uint8_t *fine = face != FRONT ? NULL : v < AD_GLOWS ? s->skin : v >= AD_GORE ? s->under : NULL;
                if (fine) {   /* the sprite's own fine picture on the face of the cube */
                    const bool gore = v >= AD_GORE;
                    const int z1 = gore ? s->under_z : s->skin_z, wide = n * z1;
                    int32_t rs = hs - (int32_t)((float)(along[0] + along[2]) * mid), rt = ht - (int32_t)((float)(along[1] + along[3]) * mid);
                    const uint32_t *up = pal[l + 3 > SIDES - 1 ? SIDES - 1 : l + 3], *down = pal[l < 4 ? 0 : l - 4];
                    for (int j1 = 0; j1 < rows; j1++, rs += along[2], rt += along[3]) {
                        int32_t ss = rs, tt = rt;
                        for (int u = 0; u < w; u++, ss += along[0], tt += along[1]) {
                            uint8_t c1 = 0;
                            if ((uint32_t)ss < lim && (uint32_t)tt < lim) c1 = fine[(tt * z1 >> 16) * wide + (ss * z1 >> 16)];
                            if (!c1 || (c1 < AD_GLOWS) == gore) c1 = v;
                            const uint32_t *in = lit;
                            if (rim) {
                                const int32_t fs = ss & 0xffff, ft = tt & 0xffff;
                                in = ft < rim ? up : ft > 0xffff - rim || fs > 0xffff - rim ? down : lit;
                            }
                            line[j1][x + u] = in[c1];
                        }
                    }
                } else
                    for (int j1 = 0; j1 < rows; j1++)
                        for (int u = 0; u < w; u++) line[j1][x + u] = col;
                if (nr && run[nr - 1][1] == x) run[nr - 1][1] = (int16_t)(x + w);
                else if (nr < 1024) run[nr][0] = (int16_t)x, run[nr++][1] = (int16_t)(x + w);
            }
            memcpy(g, z, sizeof g);
        }
        for (int r = 0; r < rows && nr; r++)
            for (int i = 0; i < nr; i++) memcpy(p->px + (y + r) * p->stride + run[i][0], line[r] + run[i][0], (size_t)(run[i][1] - run[i][0]) * 4);
    }
    return b;
}
bool ad_hit_solid(const ad_body *s, const ad_solid *f, float x, float y, float *u, float *v) {
    const int n = s->art->n, steps = steps_for(f, n);
    float a, b, c, d;
    ad_flat_map(f->near.to, x, y, &a, &b), ad_flat_map(f->far.to, x, y, &c, &d);
    if (fabsf(a) > 4 || fabsf(b) > 4 || fabsf(c) > 4 || fabsf(d) > 4) return false;
    const float N = (float)n * 65536.0f, per = 1 / (float)steps;
    int side;
    int32_t hs, ht;
    uint8_t cell;
    const int i = meet(s, (uint32_t)n << 16, (int32_t)(a * N), (int32_t)(b * N), (int32_t)((c - a) * per * N), (int32_t)((d - b) * per * N), steps, 254 / steps, &side, &hs, &ht, &cell);
    if (i < 0) return false;
    *u = ((float)(i % n) + .5f) / (float)n, *v = ((float)(i / n) + .5f) / (float)n;
    return true;
}
void ad_solid_at(const ad_body *s, const ad_solid *f, float u, float v, float *x, float *y) {
    const int n = s->art->n, i = u >= 0 && v >= 0 && u < 1 && v < 1 ? (int)(v * (float)n) * n + (int)(u * (float)n) : -1;
    const float h = i >= 0 ? (float)s->deep[i] / 255 : 0, a = h, b = (1 - h) * f->near.size / f->far.size;   /* nearer things weigh less: that is perspective */
    float nx, ny, fx, fy;
    ad_flat_map(f->near.from, u, v, &nx, &ny), ad_flat_map(f->far.from, u, v, &fx, &fy);
    *x = (nx * a + fx * b) / (a + b), *y = (ny * a + fy * b) / (a + b);
}

ad_box ad_draw_shade(const ad_plane *p, const ad_body *s, const ad_flat *f) {
    const ad_box none = {0, 0, 0, 0}, c = p->clip;
    if (!f->ok) return none;
    const int n = s->art->n;
    const uint8_t *in = ad_filled(s->art), *px = s->art->px;
    float q[4][2], lx = 1e9f, ly = 1e9f, hx = -1e9f, hy = -1e9f;
    for (int i = 0; i < 4; i++) {
        ad_flat_map(f->from, (float)(i == 1 || i == 2 ? in[2] : in[0]) / (float)n, (float)(i > 1 ? in[3] : in[1]) / (float)n, &q[i][0], &q[i][1]);
        lx = fminf(lx, q[i][0]), hx = fmaxf(hx, q[i][0]), ly = fminf(ly, q[i][1]), hy = fmaxf(hy, q[i][1]);
    }
    if (hx <= (float)c.x0 || lx >= (float)c.x1 || hy <= (float)c.y0 || ly >= (float)c.y1) return none;
    const ad_box b = {(int)fmaxf(floorf(lx), (float)c.x0), (int)fmaxf(floorf(ly), (float)c.y0), (int)fminf(ceilf(hx) + 1, (float)c.x1), (int)fminf(ceilf(hy) + 1, (float)c.y1)};
    const float *m = f->to, N = (float)n * 65536.0f;
    const uint32_t lim = (uint32_t)n << 16;
    const int st = f->size > 1.7f * (float)n ? 2 : 1;   /* pixels per look, each way */
    for (int y = b.y0; y < b.y1; y += st) {
        float S = m[0] * (float)b.x0 + m[1] * (float)y + m[2], T = m[3] * (float)b.x0 + m[4] * (float)y + m[5], W = m[6] * (float)b.x0 + m[7] * (float)y + m[8], k = N / W;
        int32_t s0 = near_int(S * k), t0 = near_int(T * k);
        uint32_t *to = p->px + y * p->stride;
        for (int x = b.x0; x < b.x1;) {
            S += m[0] * (float)(8 * st), T += m[3] * (float)(8 * st), W += m[6] * (float)(8 * st), k = N / W;
            const int32_t s1 = near_int(S * k), t1 = near_int(T * k), js = (s1 - s0) / 8, jt = (t1 - t0) / 8;
            for (int i = 0; i < 8 && x < b.x1; i++, x += st, s0 += js, t0 += jt)
                if ((uint32_t)s0 < lim && (uint32_t)t0 < lim && px[(t0 >> 16) * n + (s0 >> 16)])
                    for (int v = 0; v < st && y + v < b.y1; v++)
                        for (int u = x; u < x + st && u < b.x1; u++)
                            if (!to[v * p->stride + u]) to[v * p->stride + u] = AD_SHADE;
            s0 = s1, t0 = t1;
        }
    }
    return b;
}
static uint32_t clear_of_key(uint32_t c) {   /* the see-through grey: see shade() */
    return ((c >> 16 & 255) - 0x74u < 0x17u && (c >> 8 & 255) - 0x74u < 0x17u && (c & 255) - 0x74u < 0x17u) ? c - 0x181818u : c;
}
/* one loose cube: a face, a lighter top and a darker side. x, y: its middle; size in pixels */
ad_box ad_cube(const ad_plane *p, float x, float y, float size, uint32_t c) {
    const int z = size < 1.5f ? 1 : (int)lrintf(size), x0 = (int)lrintf(x - (float)z * .5f), y0 = (int)lrintf(y - (float)z * .5f), t = z >= 3 ? (z + 2) / 5 : 0;
    ad_box b = {x0 < p->clip.x0 ? p->clip.x0 : x0, y0 < p->clip.y0 ? p->clip.y0 : y0, x0 + z > p->clip.x1 ? p->clip.x1 : x0 + z, y0 + z > p->clip.y1 ? p->clip.y1 : y0 + z};
    if (b.x1 <= b.x0 || b.y1 <= b.y0) return (ad_box){0, 0, 0, 0};
    const uint32_t up = clear_of_key(0xff000000u | ((c >> 1 & 0x7f7f7f) + 0x606060)), side = clear_of_key(0xff000000u | (c >> 1 & 0x7f7f7f));
    c = clear_of_key(c);
    for (int v = b.y0; v < b.y1; v++)
        for (int u = b.x0; u < b.x1; u++) p->px[v * p->stride + u] = v < y0 + t ? up : u >= x0 + z - t ? side : c;
    return b;
}
/* A monster cut out of its sprite: the picture itself, sharp, at whatever fineness the plane has, and a few times again behind it, dark, for how thick it is */
ad_solid ad_finer(const ad_solid *f) {   /* the same place on a plane with twice the pixels each way */
    ad_solid o = *f;
    for (int k = 0; k < 2; k++) {
        ad_flat *a = k ? &o.far : &o.near;
        for (int i = 0; i < 4; i++) a->q[i][0] = a->q[i][0] * 2 + .5f, a->q[i][1] = a->q[i][1] * 2 + .5f;
        for (int i = 0; i < 9; i += 3) a->to[i + 2] -= .25f * (a->to[i] + a->to[i + 1]), a->to[i] *= .5f, a->to[i + 1] *= .5f;
        for (int i = 0; i < 3; i++) a->from[i] = a->from[i] * 2 + .5f * a->from[6 + i], a->from[3 + i] = a->from[3 + i] * 2 + .5f * a->from[6 + i];
        a->size *= 2;
    }
    return o;
}
ad_box ad_draw_cut(const ad_plane *p, const uint8_t *px, const uint8_t *close, const ad_art *small, const uint32_t *pal, const ad_solid *f, int light, float here) {
    enum { n = AD_FINE, CELL = AD_FINE / 48 };
    const ad_box c = p->clip, none = {0, 0, 0, 0};
    if (!f->near.ok || !f->far.ok || here <= 0) return none;
    const uint8_t *in = ad_filled(small);
    float lx = 1e9f, ly = 1e9f, hx = -1e9f, hy = -1e9f, thick = 0, was[4][2];
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < 4; i++) {
            float x, y;
            ad_flat_map(k ? f->far.from : f->near.from, (float)(i == 1 || i == 2 ? in[2] : in[0]) / (float)small->n, (float)(i > 1 ? in[3] : in[1]) / (float)small->n, &x, &y);
            lx = fminf(lx, x), hx = fmaxf(hx, x), ly = fminf(ly, y), hy = fmaxf(hy, y);
            if (k) thick = fmaxf(thick, hypotf(x - was[i][0], y - was[i][1]));
            else was[i][0] = x, was[i][1] = y;
        }
    if (hx <= (float)c.x0 || lx >= (float)c.x1 || hy <= (float)c.y0 || ly >= (float)c.y1) return none;
    const int st = f->near.size > 1.5f * (float)n ? 2 : 1,   /* by then one of Doom's pixels is six of the screen's: every other one is plenty, and a quarter of the work */
              deep = thick < 1.5f ? 0 : thick > 16 ? 6 : 1 + (int)(thick / 3.2f);
    ad_box b = {(int)fmaxf(floorf(lx), (float)c.x0) & -st, (int)fmaxf(floorf(ly), (float)c.y0) & -st, (int)fminf(ceilf(hx) + 1, (float)c.x1), (int)fminf(ceilf(hy) + 1, (float)c.y1)};
    b.x0 = b.x0 < c.x0 ? c.x0 : b.x0, b.y0 = b.y0 < c.y0 ? c.y0 : b.y0;
    uint32_t tone[2][256];
    for (int k = 0; k < 2; k++) {
        const int l = (light < 0 ? 0 : light > 256 ? 256 : light) * (k ? 96 : 256) >> 8;
        for (int i = 0; i < 256; i++) {
            const uint32_t o = pal[i];
            int R = (int)(o >> 16 & 255) * l >> 8, G = (int)(o >> 8 & 255) * l >> 8, B = (int)(o & 255) * l >> 8;
            if ((unsigned)(R - 0x74) < 0x17 && (unsigned)(G - 0x74) < 0x17 && (unsigned)(B - 0x74) < 0x17) R -= 0x18, G -= 0x18, B -= 0x18;   /* the see-through grey */
            tone[k][i] = 0xff000000u | (uint32_t)R << 16 | (uint32_t)G << 8 | (uint32_t)B;
        }
    }
    static const uint8_t THIN[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    const int thin = here >= 1 ? 16 : (int)(here * 16);
    const uint32_t lim = (uint32_t)n << 16;
    const float N = (float)n * 65536.0f;
    for (int y = b.y0; y < b.y1; y += st) {
        const float yc = (float)y + (float)(st - 1) * .5f;
        float S[2], T[2], V[2], dS[2], dT[2], dV[2];
        int32_t g[4], j[4], z[4];
        int x = b.x0;
        for (int k = 0; k < 2; k++) {
            const float *m = k ? f->far.to : f->near.to, xc = (float)x + (float)(st - 1) * .5f;
            S[k] = m[0] * xc + m[1] * yc + m[2], T[k] = m[3] * xc + m[4] * yc + m[5], V[k] = m[6] * xc + m[7] * yc + m[8];
            dS[k] = m[0] * (float)(16 * st), dT[k] = m[3] * (float)(16 * st), dV[k] = m[6] * (float)(16 * st);
            const float r = N / V[k];
            g[2 * k] = near_int(S[k] * r), g[2 * k + 1] = near_int(T[k] * r);
        }
        uint32_t *row = p->px + y * p->stride, *under = st > 1 && y + 1 < b.y1 ? row + p->stride : NULL;
        while (x < b.x1) {   /* exact every sixteenth look-up, straight in between */
            for (int k = 0; k < 2; k++) {
                S[k] += dS[k], T[k] += dT[k], V[k] += dV[k];
                const float r = N / V[k];
                z[2 * k] = near_int(S[k] * r), z[2 * k + 1] = near_int(T[k] * r);
            }
            for (int k = 0; k < 4; k++) j[k] = (z[k] - g[k]) / 16;
            for (int i = 0; i < 16 && x < b.x1; i++, x += st, g[0] += j[0], g[1] += j[1], g[2] += j[2], g[3] += j[3]) {
                int32_t s = g[0], t = g[1];
                uint32_t v = 0;
                bool edge = true;   /* near enough to him for one of the pictures behind to show */
                if ((uint32_t)s < lim && (uint32_t)t < lim) {
                    v = px[(t >> 16) * n + (s >> 16)];
                    if (!v) edge = close[(t >> 16) / CELL * 48 + (s >> 16) / CELL];
                }
                int k = 0;
                if (!v && edge && deep) {
                    const int32_t ds = (g[2] - s) / deep, dt = (g[3] - t) / deep;
                    for (k = 1; k <= deep && !v; k++) {
                        s += ds, t += dt;
                        if ((uint32_t)s < lim && (uint32_t)t < lim) v = px[(t >> 16) * n + (s >> 16)];
                    }
                    k = 1;
                }
                if (!v || (thin < 16 && THIN[(s >> 18 & 3) | (t >> 18 & 3) << 2] >= thin)) continue;
                const uint32_t col = tone[k][v];
                row[x] = col;
                if (st > 1) {
                    if (x + 1 < b.x1) row[x + 1] = col;
                    if (under) { under[x] = col; if (x + 1 < b.x1) under[x + 1] = col; }
                }
            }
            memcpy(g, z, sizeof g);
        }
    }
    return b;
}
