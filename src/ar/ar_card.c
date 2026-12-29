#include "ar_card.h"

#include <math.h>
#include <string.h>

void cd_rim(const uint8_t *ix, int w, int h, int deep, uint8_t *rim) {   /* everything within `deep` of nothing */
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            bool near = x < deep || y < deep || x >= w - deep || y >= h - deep;
            for (int j = y - deep; j <= y + deep && !near; j++)
                for (int i = x - deep; i <= x + deep && !near; i++) near = !ix[j * w + i];
            rim[y * w + x] = near ? ix[y * w + x] : 0;
        }
}
static void at(const float *m, float x, float y, float *u, float *v) {
    const float w = 1 / (m[6] * x + m[7] * y + m[8]);
    *u = (m[0] * x + m[1] * y + m[2]) * w, *v = (m[3] * x + m[4] * y + m[5]) * w;
}
/* the same map with its columns and rows as they lie on the screen: c = (0, 0) of that, dc and dr one column and one row on */
static void turned(const float *H, int w, int h, bool swap, bool fc, bool fr, float *o) {
    const float cx = swap ? 0 : fc ? -1 : 1, cy = swap ? fc ? -1 : 1 : 0, rx = swap ? fr ? -1 : 1 : 0, ry = swap ? 0 : fr ? -1 : 1;
    const float x0 = (swap ? fr : fc) ? (float)w : 0, y0 = (swap ? fc : fr) ? (float)h : 0;
    for (int k = 0; k < 9; k += 3) o[k] = H[k] * cx + H[k + 1] * cy, o[k + 1] = H[k] * rx + H[k + 1] * ry, o[k + 2] = H[k] * x0 + H[k + 1] * y0 + H[k + 2];
}
static inline int32_t fix(float v) { return (int32_t)fmaxf(-1.3e8f, fminf(1.3e8f, v * 4096)); }
static bool lines(cd_card *c, const float *H, int layer, int table) {
    const int n = c->n, m = c->m;
    for (int k = 0; k <= n; k++) {   /* the line between two columns, from the top of the picture to its foot */
        float xa, ya, xb, yb;
        const float w0 = H[6] * (float)k + H[8], w1 = w0 + H[7] * (float)m;
        if (w0 <= 1e-4f || w1 <= 1e-4f) return false;
        at(H, (float)k, 0, &xa, &ya), at(H, (float)k, (float)m, &xb, &yb);
        if (yb - ya < .5f) return false;
        const float s = (xb - xa) / (yb - ya), x = xa + (.5f - ya) * s;   /* a row is looked at in its middle */
        if (!(fabsf(x) < 30000) || !(fabsf(s) < 30)) return false;
        c->xs[layer][k] = fix(s), c->xa[layer][k] = fix(x);
    }
    for (int k = 0; k < n; k++) {
        const float K = (float)k + .5f, A = H[4], B = H[3] * K + H[5], C = H[7], D = H[6] * K + H[8];
        int16_t *t = c->top[table][k];
        for (int j = 0; j <= m; j++) {
            const float y = (A * (float)j + B) / (C * (float)j + D);
            t[j] = (int16_t)(y < -30000 ? -30000 : y > 30000 ? 30000 : (int)floorf(y + .5f));
        }
    }
    return true;
}
bool cd_place(cd_card *c, const cd_pic *p, const float front[9], const float back[9], const int clip[4], const uint32_t tone[3][256], int thin) {
    c->on = false, c->mesh = NULL;
    if (p->w < 1 || p->h < 1 || p->w > CD_W || p->h > CD_H || thin <= 0) return false;
    const float w = (float)p->w, h = (float)p->h;
    float q[2][4][2], H[9], x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, apart = 0;
    for (int b = 0; b < (back ? 2 : 1); b++)
        for (int i = 0; i < 4; i++) {
            const float *m = b ? back : front, X = i == 1 || i == 2 ? w : 0, Y = i > 1 ? h : 0;
            if (m[6] * X + m[7] * Y + m[8] <= 1e-4f) return false;
            at(m, X, Y, &q[b][i][0], &q[b][i][1]);
            x0 = fminf(x0, q[b][i][0]), x1 = fmaxf(x1, q[b][i][0]), y0 = fminf(y0, q[b][i][1]), y1 = fmaxf(y1, q[b][i][1]);
            if (b) apart = fmaxf(apart, hypotf(q[1][i][0] - q[0][i][0], q[1][i][1] - q[0][i][1]));
        }
    if (!(x1 > (float)clip[0]) || !(x0 < (float)clip[2]) || !(y1 > (float)clip[1]) || !(y0 < (float)clip[3])) return false;
    /* which way does it lie? Its columns are what crosses a row of the screen; hanging upside down or on its side they are the other way round, or its rows */
    const float *a = q[0][0], *b = q[0][1], *d = q[0][3], *e = q[0][2];
    const float ax = b[0] - a[0] + e[0] - d[0], ay = b[1] - a[1] + e[1] - d[1], dx = d[0] - a[0] + e[0] - b[0], dy = d[1] - a[1] + e[1] - b[1];
    const bool swap = fabsf(ax) * h < fabsf(dx) * w || (fabsf(ax) < 1 && fabsf(ay) > 1);
    const bool fc = (swap ? dx : ax) < 0, fr = (swap ? ay : dy) < 0;
    c->n = swap ? p->h : p->w, c->m = swap ? p->w : p->h;
    if (c->n > CD_W || c->m > CD_H) return false;
    c->sn = (swap ? p->w : 1) * (fc ? -1 : 1), c->sm = (swap ? 1 : p->w) * (fr ? -1 : 1);
    const int px = (swap ? fr : fc) ? p->w - 1 : 0, py = (swap ? fc : fr) ? p->h - 1 : 0;
    c->front = p->ix + py * p->w + px, c->rim = p->rim ? p->rim + py * p->w + px : NULL;
    turned(front, p->w, p->h, swap, fc, fr, H);
    if (!lines(c, H, 0, 0)) return false;
    const float cell = fminf(hypotf(ax, ay) * .5f / w, hypotf(dx, dy) * .5f / h);
    c->layers = !back || !c->rim || apart < 1.2f ? 0 : apart < 5 ? 1 : (int)ceilf(apart / fmaxf(5, cell * 1.3f));
    if (c->layers > CD_BACK) c->layers = CD_BACK;
    if (c->layers) {
        turned(back, p->w, p->h, swap, fc, fr, H);
        if (!lines(c, H, c->layers, 1)) c->layers = 0;
        for (int l = 1; l < c->layers; l++)   /* what lies between, evenly */
            for (int k = 0; k <= c->n; k++) {
                c->xa[l][k] = c->xa[0][k] + (int32_t)((int64_t)(c->xa[c->layers][k] - (int64_t)c->xa[0][k]) * l / c->layers);
                c->xs[l][k] = c->xs[0][k] + (int32_t)((int64_t)(c->xs[c->layers][k] - (int64_t)c->xs[0][k]) * l / c->layers);
            }
    }
    memcpy(c->tone, tone, sizeof c->tone);
    memset(c->now, 0, sizeof c->now), memset(c->lo, 0, sizeof c->lo), memset(c->hi, 0, sizeof c->hi);
    c->a0 = clip[0], c->a1 = clip[2];
    c->x0 = (int)fmaxf((float)clip[0], floorf(x0)), c->x1 = (int)fminf((float)clip[2], ceilf(x1) + 1);
    c->y0 = (int)fmaxf((float)clip[1], floorf(y0)), c->y1 = (int)fminf((float)clip[3], ceilf(y1) + 1);
    c->thin = thin > 16 ? 16 : thin, c->pairs = cell >= 3.4f;
    return c->on = c->y1 > c->y0 && c->x1 > c->x0;
}
bool cd_span(const cd_card *c, int Y, int *x0, int *x1) {
    if (!c->on || Y < c->y0 || Y >= c->y1) return false;
    if (c->mesh) return *x0 = c->from[Y >> 3], *x1 = c->to[Y >> 3], *x1 > *x0;
    int32_t lo = INT32_MAX, hi = INT32_MIN;
    for (int l = 0; l <= c->layers; l += c->layers ? c->layers : 1) {
        const int32_t a = c->xa[l][0] + c->xs[l][0] * Y, b = c->xa[l][c->n] + c->xs[l][c->n] * Y;
        lo = a < lo ? a : lo, hi = b > hi ? b : hi;
    }
    int a = (lo >> 12) - 1, b = (hi >> 12) + 2;
    a = a < c->a0 ? c->a0 : a, b = b > c->a1 ? c->a1 : b;
    *x0 = a, *x1 = b;
    return b > a;
}
/* the next pixel of this column that has anything to do with row Y */
static const uint8_t THIN[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
static void look_up(cd_card *c, int l, int k, int Y) {
    const int16_t *t = c->top[0][k], *u = c->top[1][k];
    const int f = l ? l * 256 / c->layers : 0, m = c->m;   /* how far back, of 256 */
#define TOP(J) (f ? t[J] + ((u[J] - t[J]) * f >> 8) : t[J])
    int j = c->now[l][k];
    while (j < m && TOP(j + 1) <= Y) j++;
    while (j > 0 && TOP(j) > Y) j--;
    c->now[l][k] = (uint8_t)(j < m ? j : m - 1);
    c->col[l][k] = 0;
    if (j >= m) { c->lo[l][k] = (int16_t)TOP(m), c->hi[l][k] = INT16_MAX; return; }
    const int from = TOP(j);
    if (from > Y) { c->lo[l][k] = INT16_MIN, c->hi[l][k] = (int16_t)from; return; }
    int to = j + 1;
    const uint8_t *p = (l ? c->rim : c->front) + k * c->sn;
    const uint8_t v = p[j * c->sm];
    if (!v) while (to < m && !p[to * c->sm]) to++;   /* all of the emptiness at once */
    c->lo[l][k] = (int16_t)from, c->hi[l][k] = (int16_t)TOP(to);
#undef TOP
    if (v && (c->thin >= 16 || THIN[(k & 3) | (j & 3) << 2] < c->thin)) c->col[l][k] = c->tone[!l ? 0 : l == c->layers && l > 1 ? 2 : 1][v];
}
static void bent_row(cd_card *c, int Y, uint32_t *line);
void cd_row(cd_card *c, int Y, uint32_t *line) {
    if (!c->on || Y < c->y0 || Y >= c->y1) return;
    if (c->mesh) { bent_row(c, Y, line); return; }
    const int n = c->n;
    int32_t x[CD_W + 1];
    for (int l = c->layers; l >= 0; l--) {   /* the back first */
        const int32_t *restrict xa = c->xa[l], *restrict xs = c->xs[l], a0 = c->a0, a1 = c->a1;
        for (int k = 0; k <= n; k++) {   /* where every column begins on this row: four at a time */
            const int32_t v = (xa[k] + xs[k] * Y) >> 12, w = v < a0 ? a0 : v;
            x[k] = w > a1 ? a1 : w;
        }
        const int16_t *lo = c->lo[l], *hi = c->hi[l];
        const uint32_t *cols = c->col[l];
        for (int k = 0; k < n; k++) {
            if (Y >= hi[k] || Y < lo[k]) look_up(c, l, k, Y);
            const uint32_t col = cols[k];
            const int e = x[k + 1];
            if (!col) continue;
            for (int i = x[k]; i < e; i++) line[i] = col;
        }
    }
}
/* ---- the bent kind ---- */
void cd_mesh_flat(cd_mesh *q, int w, int h, const float M[9]) {
    q->nx = w / CM_G, q->ny = h / CM_G;
    for (int j = 0; j <= q->ny; j++)
        for (int i = 0; i <= q->nx; i++) {
            const float X = (float)(i * CM_G), Y = (float)(j * CM_G), d = 1 / fmaxf(1e-4f, M[6] * X + M[7] * Y + M[8]);
            q->x[j][i] = (M[0] * X + M[1] * Y + M[2]) * d, q->y[j][i] = (M[3] * X + M[4] * Y + M[5]) * d;
        }
}
void cd_mesh_full(cd_mesh *q, int w, int h, const uint8_t *ix) {
    const int g = w / q->nx;
    memset(q->full, 0, sizeof q->full);
    for (int y = 0; y < h; y++, ix += w)
        for (int i = 0; i < q->nx; i++) {
            uint32_t v[2] = {0, 0};
            memcpy(v, ix + i * g, (size_t)g);
            if (v[0] | v[1]) q->full[i] |= 1ull << (y / g);
        }
}
/* the corner i lines across and j down, as they lie on the screen */
#define AX(I, J) ((&q->x[0][0])[c->step0 + (I) * c->stepi + (J) * c->stepj])
#define AY(I, J) ((&q->y[0][0])[c->step0 + (I) * c->stepi + (J) * c->stepj])
static inline int32_t row_of(float y) { return (int32_t)ceilf(fmaxf(-30000, fminf(30000, y)) - .5f); }   /* the first row whose middle is not above y */
static void next_cell(cd_card *c, int i, int Y) {   /* which cell does this line go through on row Y, and how? */
    const cd_mesh *q = c->mesh;
    cd_line *l = &c->ln[i];
    const float y = (float)Y + .5f;
    int j = Y < l->y0 ? 0 : l->j;   /* the first one that reaches below this row: where he is folded over himself there can be two */
    while (j < c->m - 1 && AY(i, j + 1) <= y) j++;
    l->j = j;
    const float y0 = AY(i, j), y1 = AY(i, j + 1), d = 1 / fmaxf(.5f, y1 - y0), x0 = AX(i, j), sx = (AX(i, j + 1) - x0) * d, sv = (float)(1 << c->g2) * d;
    l->y0 = j ? row_of(y0) : -30000, l->y1 = j < c->m - 1 ? row_of(y1) : 30000;
    if (l->y0 > Y) l->y0 = Y;
    if (l->y1 <= Y) l->y1 = Y + 1;
    const float s = fmaxf(-60, fminf(60, sx));
    l->xs = (int32_t)(s * 4096), l->xa = fix(x0 + (y - y0) * s) - l->xs * Y;
    l->vs = (int32_t)(sv * 65536), l->va = (int32_t)(fmaxf(-400, fminf(800, (float)(j << c->g2) + (y - y0) * sv)) * 65536) - l->vs * Y;
}
bool cd_bend(cd_card *c, const cd_mesh *q, const uint8_t *ix, bool half, const int clip[4], const uint32_t tone[256], int thin) {
    c->on = false, c->mesh = q, c->layers = 0;
    if (q->nx < 1 || q->ny < 1 || q->nx > CM_N || q->ny > CM_N || thin <= 0) return false;
    /* which way does it lie? As in cd_place. By its middle: far out in the lens the corners can be anywhere */
    enum { ROW = CM_N + 1 };
    const int i0 = q->nx / 4, i1 = (q->nx * 3 + 3) / 4, j0 = q->ny / 4, j1 = (q->ny * 3 + 3) / 4;
    const float ax = q->x[j0][i1] - q->x[j0][i0] + q->x[j1][i1] - q->x[j1][i0], ay = q->y[j0][i1] - q->y[j0][i0] + q->y[j1][i1] - q->y[j1][i0];
    const float dx = q->x[j1][i0] - q->x[j0][i0] + q->x[j1][i1] - q->x[j0][i1], dy = q->y[j1][i0] - q->y[j0][i0] + q->y[j1][i1] - q->y[j0][i1];
    const float nu = (float)(i1 - i0), nv = (float)(j1 - j0);
    const bool swap = fabsf(ax) * nv < fabsf(dx) * nu || (fabsf(ax) < 1 && fabsf(ay) > 1), fc = (swap ? dx : ax) < 0, fr = (swap ? ay : dy) < 0;
    const int g2 = half ? 2 : 3, w = q->nx << g2, h = q->ny << g2;
    c->g2 = g2, c->n = swap ? q->ny : q->nx, c->m = swap ? q->nx : q->ny;
    c->stepi = (swap ? ROW : 1) * (fc ? -1 : 1), c->stepj = (swap ? 1 : ROW) * (fr ? -1 : 1);
    c->step0 = ((swap ? fr : fc) ? q->nx : 0) + ((swap ? fc : fr) ? q->ny : 0) * ROW;
    c->sn = (swap ? w : 1) * (fc ? -1 : 1), c->sm = (swap ? 1 : w) * (fr ? -1 : 1);
    c->front = ix + ((swap ? fc : fr) ? h - 1 : 0) * w + ((swap ? fr : fc) ? w - 1 : 0);
    if (!swap && !fc && !fr) memcpy(c->full, q->full, sizeof(uint64_t) * (size_t)c->n);
    else {
        memset(c->full, 0, sizeof c->full);
        for (int i = 0; i < c->n; i++)
            for (int j = 0; j < c->m; j++) {
                const int a = fc ? c->n - 1 - i : i, b = fr ? c->m - 1 - j : j;
                if (q->full[swap ? b : a] >> (swap ? a : b) & 1) c->full[i] |= 1ull << j;
            }
    }
    enum { BINS = sizeof c->from / sizeof *c->from };
    int lo[BINS], hi[BINS], y0 = 1 << 20, y1 = -(1 << 20);
    for (int k = 0; k < BINS; k++) lo[k] = 1 << 20, hi[k] = -(1 << 20);
    for (int i = 0; i < c->n; i++)
        for (int j = 0; j < c->m; j++) {
            if (!(c->full[i] >> j & 1)) continue;
            float a = 1e9f, b = -1e9f, e = 1e9f, f = -1e9f;
            for (int k = 0; k < 4; k++) {
                const float X = AX(i + (k & 1), j + (k >> 1)), Y = AY(i + (k & 1), j + (k >> 1));
                a = fminf(a, X), b = fmaxf(b, X), e = fminf(e, Y), f = fmaxf(f, Y);
            }
            if (b < (float)clip[0] || a > (float)clip[2] || f < (float)clip[1] || e > (float)clip[3]) continue;
            const int X0 = (int)fmaxf(a, -30000) - 1, X1 = (int)fminf(b, 30000) + 2, r0 = (int)fmaxf(e, (float)clip[1]) - 1, r1 = (int)fminf(f, (float)clip[3]) + 1;
            y0 = r0 < y0 ? r0 : y0, y1 = r1 + 1 > y1 ? r1 + 1 : y1;
            for (int k = (r0 > 0 ? r0 : 0) >> 3; k <= r1 >> 3 && k < BINS; k++) lo[k] = X0 < lo[k] ? X0 : lo[k], hi[k] = X1 > hi[k] ? X1 : hi[k];
        }
    c->a0 = clip[0], c->a1 = clip[2], c->x0 = clip[2], c->x1 = clip[0];
    for (int k = 0; k < BINS; k++) {
        const int a = lo[k] < clip[0] ? clip[0] : lo[k] > clip[2] ? clip[2] : lo[k], b = hi[k] > clip[2] ? clip[2] : hi[k] < a ? a : hi[k];
        c->from[k] = (int16_t)a, c->to[k] = (int16_t)b;
        if (b > a) c->x0 = a < c->x0 ? a : c->x0, c->x1 = b > c->x1 ? b : c->x1;
    }
    c->y0 = y0 < clip[1] ? clip[1] : y0, c->y1 = y1 > clip[3] ? clip[3] : y1;
    memcpy(c->tone[0], tone, sizeof c->tone[0]);
    for (int i = 0; i <= c->n; i++) c->ln[i].j = 0, c->ln[i].y0 = 1 << 20, c->ln[i].y1 = 0;   /* nothing known yet */
    const float cell = fminf(hypotf(ax, ay) / nu, hypotf(dx, dy) / nv) * .5f / (float)(1 << g2);
    c->thin = thin > 16 ? 16 : thin, c->pairs = cell >= 2;   /* no taller than what everything else on the screen is drawn with */
    return c->on = c->y1 > c->y0 && c->x1 > c->x0;
}
static void bent_row(cd_card *c, int Y, uint32_t *line) {
    const int n = c->n, g2 = c->g2, g = 1 << g2, sn = c->sn, sm = c->sm, a0 = c->from[Y >> 3], a1 = c->to[Y >> 3], cells = 16 + g2;
    const uint32_t high = (uint32_t)c->m << cells;
    const uint32_t *restrict tone = c->tone[0];
    int32_t X = 0, V = 0;
    if (a1 <= a0) return;
    for (int i = 0; i <= n; i++) {
        cd_line *l = &c->ln[i];
        if (Y < l->y0 || Y >= l->y1) next_cell(c, i, Y);
        const int32_t xb = l->xa + l->xs * Y, vb = l->va + l->vs * Y, xa = X, va = V;
        X = xb, V = vb;
        if (!i || xb >> 12 <= a0 || xa >> 12 >= a1 || xb - xa < 64) continue;
        int ja = va >> cells, jb = vb >> cells;
        if (ja > jb) { const int t = ja; ja = jb, jb = t; }
        if (jb < 0 || ja >= c->m) continue;
        ja = ja < 0 ? 0 : ja, jb = jb >= c->m ? c->m - 1 : jb;
        if (!(c->full[i - 1] >> ja & ((2ull << (jb - ja)) - 1))) continue;
        const uint8_t *restrict p = c->front + (i - 1) * g * sn;
        const int32_t dx = (xb - xa) >> g2, dv = (vb - va) >> g2;
        int32_t x = xa, v = va + (dv >> 1);
        int from = x >> 12;
        if (va >> 16 == vb >> 16 && c->thin >= 16) {   /* level: all of it out of one row, which is what it is most of the time */
            if ((uint32_t)va >= high) continue;
            p += (va >> 16) * sm;
            for (int k = g; k--; p += sn) {
                x += dx;
                const int s = from, to = k ? x >> 12 : xb >> 12;
                const uint32_t q = *p;
                if (to <= s) continue;
                from = to;
                if (!q) continue;
                const uint32_t col = tone[q];
                if (s >= a0 && to <= a1) {
                    uint32_t *o = line + s, *const e = line + to;
                    do *o++ = col; while (o < e);
                } else for (int u = s < a0 ? a0 : s; u < (to < a1 ? to : a1); u++) line[u] = col;
            }
            continue;
        }
        for (int k = 0; k < g; k++, p += sn, v += dv) {
            x += dx;
            const int s = from, to = k == g - 1 ? xb >> 12 : x >> 12;
            if (to <= s) continue;
            from = to;
            if ((uint32_t)v >= high) continue;
            const uint32_t q = p[(v >> 16) * sm];
            if (!q) continue;
            if (c->thin < 16 && THIN[(k & 3) | (v >> 16 & 3) << 2] >= c->thin) continue;
            const uint32_t col = tone[q];
            const int e = to < a1 ? to : a1;
            for (int u = s < a0 ? a0 : s; u < e; u++) line[u] = col;
        }
    }
}
#undef AX
#undef AY
bool cd_mesh_at(const cd_mesh *q, float x, float y, float *u, float *v) {   /* the cell whose middle is nearest, and on from there, twice: enough, it is nearly even */
    float best = 1e30f;
    int a = -1, b = 0;
    for (int j = 0; j < q->ny; j++)
        for (int i = 0; i < q->nx; i++) {
            const float ex = (q->x[j][i] + q->x[j + 1][i + 1]) * .5f - x, ey = (q->y[j][i] + q->y[j + 1][i + 1]) * .5f - y, d = ex * ex + ey * ey;
            if (d < best) best = d, a = i, b = j;
        }
    if (a < 0) return false;
    const float ax = q->x[b][a], ay = q->y[b][a], bx = q->x[b][a + 1] - ax, by = q->y[b][a + 1] - ay, cx = q->x[b + 1][a] - ax, cy = q->y[b + 1][a] - ay, d = bx * cy - by * cx;
    if (fabsf(d) < 1e-6f) return false;
    *u = ((float)a + ((x - ax) * cy - (y - ay) * cx) / d) * CM_G, *v = ((float)b + (bx * (y - ay) - by * (x - ax)) / d) * CM_G;
    return true;
}
void cd_mesh_to(const cd_mesh *q, float u, float v, float *x, float *y) {
    u /= CM_G, v /= CM_G;
    const int i = u < 0 ? 0 : u >= (float)q->nx ? q->nx - 1 : (int)u, j = v < 0 ? 0 : v >= (float)q->ny ? q->ny - 1 : (int)v;
    const float a = u - (float)i, b = v - (float)j;
    *x = (q->x[j][i] * (1 - a) + q->x[j][i + 1] * a) * (1 - b) + (q->x[j + 1][i] * (1 - a) + q->x[j + 1][i + 1] * a) * b;
    *y = (q->y[j][i] * (1 - a) + q->y[j][i + 1] * a) * (1 - b) + (q->y[j + 1][i] * (1 - a) + q->y[j + 1][i + 1] * a) * b;
}
