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

/* ---- flat against the wall ---- */
void ad_flat_map(const float m[9], float x, float y, float *u, float *v) {
    const float w = 1 / (m[6] * x + m[7] * y + m[8]);
    *u = (m[0] * x + m[1] * y + m[2]) * w, *v = (m[3] * x + m[4] * y + m[5]) * w;
}
ad_flat ad_place_flat(const ar_lens *l, float ox, float oy, const ar_se3 *pose, const float X[3], const float r[3], const float up[3], float tall) {
    ad_flat f = {0};
    static const float C[4][2] = {{-.5f, 1}, {.5f, 1}, {.5f, 0}, {-.5f, 0}};
    for (int i = 0; i < 4; i++) {
        float P[3];
        for (int k = 0; k < 3; k++) P[k] = X[k] + (r[k] * C[i][0] + up[k] * C[i][1]) * tall;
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
    o[0] = m[4] * m[8] - m[5] * m[7], o[1] = m[2] * m[7] - m[1] * m[8], o[2] = m[1] * m[5] - m[2] * m[4];
    o[3] = m[5] * m[6] - m[3] * m[8], o[4] = m[0] * m[8] - m[2] * m[6], o[5] = m[2] * m[3] - m[0] * m[5];
    o[6] = m[3] * m[7] - m[4] * m[6], o[7] = m[1] * m[6] - m[0] * m[7], o[8] = m[0] * m[4] - m[1] * m[3];
    f.size = fmaxf(hypotf(q[0][0] - q[3][0], q[0][1] - q[3][1]), hypotf(q[1][0] - q[2][0], q[1][1] - q[2][1]));
    f.ok = area > 50 && f.size >= 5 && f.size < 3000;
    return f;
}
/* the part of a picture that has anything in it, with a pixel to spare: the art sits in a much bigger empty square. Looked up once per picture */
const uint8_t *ad_changing;
const uint8_t *ad_filled(const ad_art *a) {
    static struct { const uint8_t *px; uint8_t b[4]; } seen[128];   /* one caller, one thread */
    if (a->px == ad_changing) {
        static uint8_t all[4];
        all[2] = all[3] = a->n;
        return all;
    }
    unsigned h = (unsigned)((uintptr_t)a->px >> 6) * 2654435761u >> 25;
    for (int tries = 0; tries < 128 && seen[h].px && seen[h].px != a->px; tries++) h = (h + 1) & 127;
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
    const ad_art *art = pick(s, f->size);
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
    const ad_art *art = pick(s, f->size);
    return u >= 0 && v >= 0 && u < 1 && v < 1 && art->px[(int)(v * art->n) * art->n + (int)(u * art->n)];
}
